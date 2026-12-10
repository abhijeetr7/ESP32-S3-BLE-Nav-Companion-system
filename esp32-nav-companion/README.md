# ESP32 Nav Companion

Turn-by-turn navigation, caller ID and music control on an **ESP32-S3 +
320×240 SPI TFT**, driven over **Bluetooth Low Energy** by a **Flutter**
companion app.

The phone calculates the route (Google Maps / Waze notifications, Mapbox
Directions, Google Directions, or the built-in simulator) and sends small
packets to the device — `NextTurn: left, 250 m, ETA 14:20` — which the ESP32
renders as **crisp vector arrows** with [LVGL](https://lvgl.io/) 8.3.

![all turn arrows](docs/images/turn_arrows.png)

*The 18 vector arrows rendered from the shipped geometry table
(`tools/arrow_geometry.py`).*

## What you get

| Area | Details |
| --- | --- |
| **Firmware** | ESP32-S3, PlatformIO + Arduino framework, LVGL 8.3, TFT_eSPI, NimBLE. Screens: boot / status clock / **navigation** / **call** / **music**, swipe to switch, call preempts everything. |
| **BLE protocol** | Documented GATT profile with framed, CRC-checked packets ([docs/BLE_PROTOCOL.md](docs/BLE_PROTOCOL.md)). 6 characteristics, 12-byte status block, phone→device nav/call/media streams, device→phone media buttons + answer/decline. |
| **Companion app** | Flutter 3, `flutter_blue_plus` central, four navigation sources, live turn mirror, **packet lab** for bench testing, settings (units / brightness / 24 h clock / API keys). |
| **Android bridge** | `NotificationListenerService` sniffs Google Maps + Waze turn notifications (zero API cost); `MediaSessionManager` mirrors music metadata and dispatches the device's media buttons; telephony bridge for caller ID and answer/decline buttons. |
| **Tooling** | `tools/protocol_test.py` — 158-check conformance test that compiles the **real firmware codec** on your host and cross-checks spec ↔ C ↔ Dart ↔ GATT UUIDs. `tools/arrow_geometry.py` + generator: edit arrow shapes in Python, regenerate the C table. |

## Hardware (default build)

| Part | Example | Notes |
| --- | --- | --- |
| MCU board | ESP32-S3 DevKitC-1 (N8) | 4 MB+ flash; any S3 dev board works |
| Display | 2.4"/2.8" ILI9341 SPI TFT 320×240 | with **XPT2046** resistive touch, 3.3 V logic |
| Misc | ~10 jumpers, USB cable | backlight pin needs a PWM-capable GPIO |

Full wiring table and alternatives: [docs/WIRING.md](docs/WIRING.md).
Other panels (ST7789 etc.) need a matching `tft_setup.h`.

## Quickstart (bench demo, ~10 minutes)

**No GPS, no API keys, no phone mount needed.**

1. **Flash the firmware** — [docs/FIRMWARE_BUILD.md](docs/FIRMWARE_BUILD.md):
   ```bash
   cd firmware
   pio run -t upload          # + monitor with: pio device monitor
   ```
   The device shows the boot logo, then an idle clock.

2. **Build the app** — [docs/APP_BUILD.md](docs/APP_BUILD.md):
   ```bash
   cd app
   flutter create . --platforms=android,ios   # one-time scaffolding
   flutter pub get
   flutter run
   ```

3. **Connect + simulate**: in the app tap **Connect** (BLE scan finds
   `NavCompanion S3`), pick the **Simulator** source, open the **turn
   mirror**. The device now counts down a full city route — right, straight,
   roundabout, left, slight left, merge, u-turn, arrive — and loops forever.

4. Explore the **packet lab** (hand-craft any `NAV_TURN` and send it), music
   buttons (needs any Android media app playing), and the four nav sources.

## Repository map

```
esp32-nav-companion/
├── docs/
│   ├── BLE_PROTOCOL.md      ← the GATT spec (source of truth)
│   ├── ARCHITECTURE.md      ← module + threading model, data flow
│   ├── WIRING.md            ← pin map, power, alternatives
│   ├── FIRMWARE_BUILD.md    ← toolchain, build, flash, config
│   ├── APP_BUILD.md         ← Android/iOS build, permissions, keys
│   └── TROUBLESHOOTING.md   ← BLE / display / touch / sniffer fixes
├── firmware/
│   ├── include/             ← lv_conf.h, tft_setup.h
│   └── src/                 ← main.cpp, ui_*.cpp, companion_ble.cpp,
│                              nav_packets.c/.h, arrows.c, arrows_geo.c
├── app/
│   ├── lib/core/            ← protocol.dart (codec), ble_companion.dart
│   ├── lib/sources/         ← simulator / sniffer / mapbox / google
│   ├── lib/state/           ← companion_controller.dart
│   ├── lib/ui/              ← home / nav mirror + packet lab / settings
│   ├── android/             ← manifest, Kotlin bridges, gradle
│   └── test/                ← golden-vector protocol tests (flutter test)
└── tools/
    ├── arrow_geometry.py    ← arrow shapes (single source of truth)
    ├── gen_arrows_table.py  ← emits firmware/src/arrows_geo.c
    ├── arrow_preview.py     ← renders docs/images/turn_arrows.png
    └── protocol_test.py     ← conformance: spec ↔ C ↔ Dart ↔ UUIDs
```

## How navigation data reaches the device

```mermaid
flowchart LR
    subgraph phone ["Phone (Flutter, BLE central)"]
        MAPS["Google Maps / Waze<br/>(notification sniffer)"]
        API["Mapbox / Google<br/>Directions REST + GPS"]
        SIM["Simulator"]
        APP["companion_controller<br/>throttle: 1 Hz / on change"]
    end
    subgraph device ["ESP32-S3 (GATT server, LVGL)"]
        BLE["companion_ble<br/>CRC framing"]
        UI["ui_nav / ui_call / ui_music<br/>(screen manager)"]
        LCD["320x240 ILI9341"]
    end
    MAPS --> APP
    API --> APP
    SIM --> APP
    APP -- "GATT write,<br/>≤ 80-byte packets" --> BLE
    BLE -- "FreeRTOS queue<br/>(LVGL thread)" --> UI
    UI --> LCD
    LCD -- "touch: media buttons,<br/>answer/decline" --> BLE
    BLE -- "notify" --> APP
```

The phone is the router: the device never talks to the internet and carries
no map data — packets are ~40 bytes/s.

## The four navigation sources

| Source | Cost | Platform | How it works |
| --- | --- | --- | --- |
| **Simulator** | free | any | canned 8-leg city route, loops, real countdowns |
| **Notification sniffer** | free | Android only | `NotificationListenerService` reads Google Maps / Waze turn notifications and parses distance + maneuver heuristically (English keyword table; extendable) |
| **Mapbox Directions** | free tier | Android + iOS | route fetched once from the Directions v5 API (steps=true), then GPS-follow advances the step pointer; destination geocoded via Geocoding v6 |
| **Google Directions** | billed per request | Android + iOS | same follower, Google Directions API |

## Status of what's verified

- ✅ `pio run` builds the firmware for `esp32-s3-devkitc-1` (33 % RAM, 30 % flash of the huge_app partition)
- ✅ `python tools/protocol_test.py` — 158 checks pass: golden byte vectors through the real C codec, malformed-packet rejection, enum/UUID equality across C ↔ Dart ↔ spec, arrow table integrity
- ✅ `flutter analyze` — no issues; `flutter test` — all 6 golden-vector tests pass
- ✅ Arrow geometry verified programmatically (exact tangents, symmetry, in-bounds, heads present in the rendered PNG)
- ⚠️ Untested on physical hardware in this repo's CI: touch calibration values are TFT_eSPI defaults — run the calibration sketch (see TROUBLESHOOTING)
- ⚠️ iOS: BLE + Mapbox/Google + simulator work; the sniffer and media/call bridges are Android-only (platform APIs)

## License

MIT — see [LICENSE](LICENSE). Mapbox/Google are their respective services;
check their terms and pricing before shipping an app that calls them.
