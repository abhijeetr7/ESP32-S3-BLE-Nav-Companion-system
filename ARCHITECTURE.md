# Architecture

**Read this before changing anything.** Layers, threading rules and the
packet lifecycle; the byte-level contract lives in
[BLE_PROTOCOL.md](BLE_PROTOCOL.md).

## System overview

```mermaid
flowchart TB
    subgraph P["Phone — GATT Central"]
        SRC["Nav sources<br/>(sniffer / mapbox / google / simulator)"]
        MEDIA_K["Kotlin: MediaSession + Telephony<br/>EventChannels"]
        CTRL["companion_controller.dart<br/>throttling + settings"]
        BLE_C["ble_companion.dart<br/>flutter_blue_plus"]
    end
    subgraph D["ESP32-S3 — GATT Peripheral / Server"]
        BLE_S["companion_ble.cpp<br/>NimBLE GATT + framing"]
        Q["FreeRTOS queue<br/>(navc_evt_t, depth 8)"]
        UI["ui*.cpp — LVGL 8.3<br/>screen manager"]
        DISP["display.cpp — TFT_eSPI<br/>flush / touch / backlight"]
    end
    SRC --> CTRL --> BLE_C <-->|"GATT"| BLE_S
    MEDIA_K --> CTRL
    BLE_S --> Q --> UI
    UI --> DISP
    UI -.->|"media buttons, answer/decline"| BLE_S
```

## Firmware modules

| Module | Responsibility | Depends on |
| --- | --- | --- |
| `main.cpp` | setup/loop wiring only | all |
| `display.cpp` | TFT_eSPI init, LVGL flush + touch indev, LEDC backlight | TFT_eSPI, LVGL |
| `ui.cpp` | theme, **event queue**, screen manager (priority + manual swipe), boot/status screens, formatting | nav_packets, companion_ble (via header) |
| `ui_nav.cpp` | nav screen: 152×152 arrow canvas, distance countdown (500 ms), "then" strip, metrics bar | arrows, ui |
| `ui_call.cpp` | call screen: pulsing banner, answer/decline buttons | companion_ble |
| `ui_music.cpp` | music screen: track info, progress bar, transport + volume buttons | companion_ble |
| `arrows.c` + `arrows_geo.c` | arrow renderer (LVGL canvas) + **generated** geometry table | arrow_geometry.py |
| `companion_ble.cpp` | NimBLE server, 6-characteristic profile, framing, status block | NimBLE, nav_packets, ui |
| `nav_packets.c/.h` | **pure C99 codec** — no platform includes; host-testable | — |

Design decisions worth knowing:

- **nav_packets.c is dependency-free C99.** It is compiled into the firmware
  AND by `tools/protocol_test.py` on the host (`gcc -shared` + ctypes), so
  the golden vectors in the spec always run against the exact code the
  device ships.
- **arrows_geo.c is generated** from `tools/arrow_geometry.py` (run
  `tools/gen_arrows_table.py`). Never hand-edit it; the geometry file is the
  single source of truth and also renders the doc PNG
  (`tools/arrow_preview.py`), so what you see in the docs is what the device
  draws — same proportions (8.5 % body, 17 % head, ±24° barbs).
- **Screen priority**: ringing/active call > navigation > music > status.
  Swiping sets a manual override that sticks until the next priority change
  (a call always reclaims; a fresh nav session reclaims).

## Threading model (important)

LVGL is **not thread-safe**. There are exactly two execution contexts:

1. **Arduino loop** (core 1): `navc_ui_tick()` → drain event queue → LVGL
   calls (`lv_timer_handler`), plus all touch/button callbacks.
2. **NimBLE host task** (core 0): GATT callbacks (`onWrite`, `onConnect`…)
   parse packets and only call `navc_ui_push_event()` (FreeRTOS queue send,
   thread-safe, non-blocking).

```
NimBLE task                 Arduino loop
────────────                ────────────
onWrite(ch)
  └─ navc_parse_packet()    navc_ui_tick()
  └─ build navc_evt_t  ──►   ├─ xQueueReceive → apply_evt()
  └─ return (fast!)          │    └─ LVGL widget updates
                             └─ lv_timer_handler()
```

The queue has depth 8; a full queue drops the event — fine by design, nav
packets are superseded by the next one. `navc_ble_notify_status()` and the
`notify_rcmd()` sends are invoked from the loop thread (button events), which
NimBLE permits.

## App modules

| Module | Responsibility |
| --- | --- |
| `core/protocol.dart` | byte-exact Dart mirror of nav_packets.h (encoder + parser + CRC + enums) |
| `core/ble_companion.dart` | scan/connect/MTU/discover, subscriptions, writes (write-without-response with fallback), per-type SEQ |
| `sources/nav_source.dart` | NavSource interface + NavUpdate/NavSession models + haversine |
| `sources/simulator_source.dart` | canned 8-leg route, countdowns, loops |
| `sources/api_route_sources.dart` | shared GPS "follower" engine + Mapbox/Google parsers |
| `sources/notification_source.dart` | EventChannel consumer; heuristic distance/maneuver/street parsing |
| `state/companion_controller.dart` | ChangeNotifier hub: throttling (§2.5), settings persistence, media/call forwarding, device commands |
| `ui/*` | home, turn mirror + packet lab, settings, arrow painter |

### Throttling (protocol §2.5, enforced in the controller)

A `NAV_TURN` is written when the maneuver changed, or distance moved > 20 m,
or the last write is ≥ 1 s old, or during final approach every 10 m.
`MEDIA_INFO` only on track/state change; `MEDIA_POS` at 1 Hz from the native
ticker. The packet lab bypasses throttling intentionally.

### Android bridges (Kotlin, `MainActivity.kt`)

- `NotificationSnifferService` — filters `com.google.android.apps.maps` +
  `com.waze`; forwards `{pkg, title, text, bigText}` on
  `navcompanion/notifications`. Also watches dialer packages for caller-ID
  text during ringing.
- `MediaBridge` — `MediaSessionManager.getActiveSessions()` (authorized by
  the enabled notification listener), active-controller tracking, metadata +
  1 Hz position ticker on `navcompanion/media`; `sendMediaButton()` maps the
  protocol button values to transport controls (volume → AudioManager).
- `CallMonitor` — `TelephonyCallback` (31+) / `PhoneStateListener` on
  `navcompanion/telephony`; `answer()`/`decline()` via TelecomManager with
  `ANSWER_PHONE_CALLS`.

**iOS**: no notification listener / media session APIs are available to
third-party apps; BLE, the API sources and the simulator work unchanged.

## Packet lifecycle (one turn)

```
sniffer/API/simulator
  → NavUpdate (turnType, distanceCm, speed, street, next…)
  → controller throttle
  → NavTurnPacket.encode()        (24-byte payload)
  → ProtoCodec.build()            (+6 header, +2 CRC trailer = 32 bytes)
  → GATT write w/o response → NavData char (0xC002)
  → NimBLE onWrite → navc_parse_packet (magic/version/len/CRC)
  → queue → ui_nav: arrow canvas + labels + countdown timer
  → screen redraw (~4 ms SPI flush for the changed area)
```

## Testing strategy

| Layer | Test | Where |
| --- | --- | --- |
| Spec ↔ code equality | enum/UUID cross-check vs nav_packets.h, protocol.dart, BLE_PROTOCOL.md, companion_ble.cpp | `tools/protocol_test.py` |
| Codec behavior | golden vectors §9 through the real C; malformed-packet rejection; encoder round-trips | `tools/protocol_test.py` |
| Dart codec | the same golden vectors + clamping + status block | `app/test/protocol_test.dart` (`flutter test`) |
| Geometry | tangents, mirror symmetry, bounds, head coverage | `tools/protocol_test.py` + `tools/arrow_preview.py` |
| Firmware build | `pio run` green for esp32-s3-devkitc-1 | docs/FIRMWARE_BUILD.md |
