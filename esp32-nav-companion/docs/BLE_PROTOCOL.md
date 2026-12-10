# BLE GATT Protocol — ESP32 Nav Companion

**Document status:** Normative (source of truth) · **Protocol version:** 1 (0x01) · **Firmware:** 1.0.x

This document defines the Bluetooth Low Energy interface between the **companion app**
(phone, GATT Central) and the **ESP32-S3 device** (GATT Peripheral). Every implementation
in this repository must match it byte-for-byte:

| Implementation | File |
| --- | --- |
| Firmware C codec | `firmware/src/nav_packets.h` / `nav_packets.c` |
| Flutter/Dart codec | `app/lib/core/protocol.dart` |
| Python conformance test + golden vectors | `tools/protocol_test.py` |

> The conformance test (`python tools/protocol_test.py`) cross-checks enum values and
> UUIDs between the C header, the Dart codec and this document, and runs golden byte
> vectors through the compiled firmware codec. Run it after any protocol change.

---

## 1. Overview

The phone is always the GATT **Central**; the ESP32-S3 is the **Peripheral** and GATT
**Server**. All application data flows through six characteristics of one custom
service:

```
┌──────────── Phone (Central) ────────────┐        ┌───────── ESP32-S3 (Peripheral/Server) ─────────┐
│  flutter_blue_plus                       │        │  NimBLE-Arduino                                  │
│                                         │  write │  NavData      (0xC002) ──► nav packet parser  │
│  Nav sources: sniffer / Mapbox / Google  │───────►│  CallData     (0xC003) ──►                     │
│  / simulator                            │        │  MediaInfo    (0xC004) ──►                      │
│                                         │        │  DeviceCmd    (0xC007) ──►                      │
│  MediaSession bridge (Kotlin)           │◄───────│  MediaCommand (0xC005) ◄── button/call events │
│                                         │ notify │  DeviceStatus (0xC006) ◄── status block       │
└─────────────────────────────────────────┘        └──────────────────────────────────────────────────┘
```

Design rules:

1. **One GATT write = one complete packet.** Packets are never split across writes.
   The app requests an ATT MTU of 185 before sending so even the largest packet
   (≤ 80 bytes) always fits in a single write (see §2.4).
2. Every phone→device and device→phone message uses the same **framing layer** (§3),
   including a CRC-16, so corrupted payloads are dropped instead of rendered.
3. Characteristic values carry semantic meaning; the framing layer carries integrity.
   The only exception is **DeviceStatus**, a fixed-layout snapshot that is read (and
   notified) directly without framing (§7).
4. Strings are UTF-8 with an explicit 1-byte length prefix, never NUL-terminated.
5. All multi-byte integers are **little-endian**.

---

## 2. GATT profile

### 2.1 Service

| Name | UUID |
| --- | --- |
| Companion Navigation Service | `8e7c2dae-c001-4b0d-b516-f5256031a111` |

All characteristic UUIDs share the base `8e7c2dae-XXXX-4b0d-b516-f5256031a111`
(only the third group differs), so a scan filter can match any of them with a
128-bit-prefix search.

### 2.2 Characteristics

| # | Name | UUID | Properties | Direction | Carries |
| --- | --- | --- | --- | --- | --- |
| 1 | NavData | `8e7c2dae-c002-4b0d-b516-f5256031a111` | Write, Write Without Response | phone → device | `NAV_TURN`, `NAV_STATUS`, `NAV_ROUTE` packets |
| 2 | CallData | `8e7c2dae-c003-4b0d-b516-f5256031a111` | Write, Write Without Response | phone → device | `CALL_EVENT` packets |
| 3 | MediaInfo | `8e7c2dae-c004-4b0d-b516-f5256031a111` | Write, Write Without Response | phone → device | `MEDIA_INFO`, `MEDIA_POS` packets |
| 4 | MediaCommand | `8e7c2dae-c005-4b0d-b516-f5256031a111` | Read, Notify | device → phone | `CMD_FROM_DEVICE` packets (media buttons, answer/decline) |
| 5 | DeviceStatus | `8e7c2dae-c006-4b0d-b516-f5256031a111` | Read, Notify | device → phone | fixed 12-byte status block (§7) |
| 6 | DeviceCmd | `8e7c2dae-c007-4b0d-b516-f5256031a111` | Write, Write Without Response | phone → device | `CMD_TO_DEVICE` packets (ping, brightness, time, …) |

Notes:

- The phone **must subscribe to notifications** (CCCD 0x2902) on MediaCommand and
  DeviceStatus right after service discovery.
- Both write characteristics accept *Write With Response* and *Write Without
  Response*. The app prefers *Write Without Response* for the 1 Hz nav stream
  (lower latency, no round trip) and falls back automatically if the stack rejects it.
- No bonding/pairing/encryption is required. Nothing in this protocol is
  security-sensitive; enable LE Secure Connections only if you extend it.

### 2.3 Advertising

The peripheral advertises:

- Complete Local Name: `NavCompanion S3` (shortened if scanning legacy).
- 128-bit Service UUID of the Companion Navigation Service (scan response).
- Manufacturer Data (optional, 3 bytes): `9E 01 <proto_version>` — the last byte is
  the protocol version (0x01), so a future phone app can warn about mismatches
  before connecting.

Advertising interval: 100 ms when disconnected, 1500 ms while connected to a *second*
central (NimBLE keeps advertising off during a connection; the firmware restarts
advertising in the server `onDisconnect` callback).

### 2.4 MTU and packet size

- Largest legal packet: 8-byte framing + 72-byte payload = **80 bytes**.
- The phone requests `MTU 185` immediately after connect (Android, explicit). iOS
  negotiates ≥ 185 automatically during connection; requesting is harmless.
- The firmware answers ATT_MTU exchange up to 185 (`NimBLEDevice::setMTU(185)`).
- If the negotiated MTU is < 89 (80 + 3-byte ATT header + margin), the app
  **must not** send framed packets larger than `MTU − 3` and instead shows an error
  banner. In practice every Android/iOS phone supports ≥ 185.

### 2.5 Throttling (app → device)

The device is designed for, and the app enforces:

- `NAV_TURN`: send **on change** (maneuver changed) or every **1000 ms**, whichever
  comes first; duplicate content is suppressed. `final approach` (§5.1) packets are
  sent on every 10 m distance step-down.
- `MEDIA_POS`: every **1000 ms** while playing, and once on pause/stop.
- `DEVICE_STATUS` notify: on connect, on screen change, on any `CMD_TO_DEVICE`
  state change, at most every 2 s.

---

## 3. Framing layer

Every packet on NavData, CallData, MediaInfo, MediaCommand and DeviceCmd has
the same header and a 2-byte trailer. Payload length ≤ 72 bytes.

```
Byte:      0        1        2        3        4..5     6 … 6+LEN-1   6+LEN..7+LEN
        ┌────────┬─────────┬────────┬────────┬────────┬─────────────┬─────────────┐
        │ MAGIC  │ VERSION │ TYPE   │ LEN    │ SEQ    │ PAYLOAD     │ CRC16       │
        │ 0xA7   │ 0x01    │ u8     │ u8     │ u16 LE │ LEN bytes   │ u16 LE      │
        └────────┴─────────┴────────┴────────┴────────┴─────────────┴─────────────┘
```

| Offset | Size | Field | Meaning |
| --- | --- | --- | --- |
| 0 | 1 | Magic | Always `0xA7`. Lets a receiver resync if a stream ever carries concatenated packets. |
| 1 | 1 | Version | Protocol version, always `0x01`. Reject other values. |
| 2 | 1 | Type | Packet type, see §4. |
| 3 | 1 | LEN | Payload length, `0 … 72`. A write carrying `LEN + 8 ≠ total length` is invalid. |
| 4 | 2 | SEQ | Per-type rolling counter (u16 LE, wraps). Receiver treats it as debug info; GATT writes are already ordered per connection. |
| 6 | LEN | Payload | Type-specific, §5–§8. |
| 6+LEN | 2 | CRC16 | CRC-16/CCITT-FALSE over the contiguous bytes `2 … 6+LEN` (TYPE, LEN, SEQ, payload), see §3.1. Stored little-endian at the END of the packet so the covered range is one contiguous block. |

Validation order (receiver): magic → version → `8 + LEN == total` → CRC → type
dispatch. Any failure ⇒ drop the whole write silently, increment a
`dropped_packets` counter (exposed via DeviceStatus flags for debugging), and keep
the last valid state. The protocol has **no retransmission**: a lost nav packet is
simply superseded by the next one a second later.

### 3.1 CRC-16/CCITT-FALSE

```
polynomial : 0x1021     init : 0xFFFF
refin/refout: false      xorout: 0x0000
check("123456789") = 0x29B1
```

Reference implementations: `navc_crc16()` in `firmware/src/nav_packets.c`,
`crc16()` in `app/lib/core/protocol.dart`, and the vector generator in
`tools/protocol_test.py`. All three must reproduce the golden vectors in §9.

### 3.2 Packet types

| Value | Name | Direction | Characteristic | Payload |
| --- | --- | --- | --- | --- |
| `0x01` | `NAV_TURN` | phone → device | NavData | §5.1 |
| `0x02` | `NAV_STATUS` | phone → device | NavData | §5.2 |
| `0x03` | `NAV_ROUTE` | phone → device | NavData | §5.3 |
| `0x10` | `CALL_EVENT` | phone → device | CallData | §6 |
| `0x20` | `MEDIA_INFO` | phone → device | MediaInfo | §8.1 |
| `0x21` | `MEDIA_POS` | phone → device | MediaInfo | §8.2 |
| `0x30` | `CMD_TO_DEVICE` | phone → device | DeviceCmd | §10.1 |
| `0x31` | `CMD_FROM_DEVICE` | device → phone | MediaCommand (notify) | §10.2 |
| `0x7E` | `DEBUG_MSG` | both | any writable / MediaCommand | free UTF-8, ≤ 56 bytes, display-only |
| `0x7F` | `ACK` | both | same char the packet arrived on | echo of `SEQ` (u16 LE), reserved for future batch modes |

Values not listed here are **reserved**. A receiver ignores unknown types (forward
compatibility: old firmware keeps working with a newer app).

---

## 4. Value types

### 4.1 Turn type (u8)

The maneuver enum maps 1:1 to the arrow artwork on the device (see
`firmware/src/arrows.c` and `tools/arrow_geometry.py`).

| Value | Name | Typical Mapbox maneuver |
| --- | --- | --- |
| `0x00` | `CONTINUE` | straight / continue |
| `0x01` | `SLIGHT_LEFT` | slight left |
| `0x02` | `LEFT` | left |
| `0x03` | `SHARP_LEFT` | sharp left |
| `0x04` | `SLIGHT_RIGHT` | slight right |
| `0x05` | `RIGHT` | right |
| `0x06` | `SHARP_RIGHT` | sharp right |
| `0x07` | `UTURN_LEFT` | uturn |
| `0x08` | `UTURN_RIGHT` | uturn |
| `0x10` | `FORK_LEFT` | fork left |
| `0x11` | `FORK_RIGHT` | fork right |
| `0x12` | `MERGE_LEFT` | merge left |
| `0x13` | `MERGE_RIGHT` | merge right |
| `0x14` | `RAMP_LEFT` | on ramp left |
| `0x15` | `RAMP_RIGHT` | on ramp right |
| `0x18` | `ROUNDABOUT` | roundabout (exit number in modifier) |
| `0x20` | `ARRIVE` | arrive / notification |
| `0x21` | `DEPART` | depart |
| `0xFF` | `UNKNOWN` | anything unrecognized |

`UTURN_LEFT` vs `UTURN_RIGHT` describes which way the u-turn loop opens; sources that
do not distinguish them send `UTURN_LEFT` by convention.

### 4.2 Turn modifier (u8)

- `0x00` — none.
- `1 … 15` — **roundabout exit count** (take the Nth exit). Only meaningful when
  turn type is `ROUNDABOUT`.
- `0x80 … 0xFF` — reserved.

### 4.3 Screens (u8)

| Value | Screen |
| --- | --- |
| `0x00` | Boot |
| `0x01` | Status / clock (idle) |
| `0x02` | Navigation |
| `0x03` | Call |
| `0x04` | Music |

---

## 5. Navigation packets

### 5.1 `NAV_TURN` (0x01) — the turn-by-turn stream

Sent ~1 Hz / on change while navigation is active. This is the packet that drives
the main screen of the device.

```
Offset  Size  Field             Type    Notes
0       1     turn_type         u8      §4.1
1       1     turn_modifier     u8      §4.2
2       1     flags             u8      bit0 has_next, bit1 has_street,
                                        bit2 final_approach, bit3 eta_dest_valid
3       1     turn_seq          u8      wraps 0-255, increments per new maneuver
4       4     distance_cm       u32 LE  distance to the maneuver point, cm
8       2     eta_to_turn_s     u16 LE  seconds until the maneuver point
10      2     eta_dest_min      u16 LE  minutes until destination
                                        (only if bit3, else 0xFFFF)
12      2     speed_kmh_x10     u16 LE  ground speed, km/h × 10
14      1     street_len        n       0 … 24, always present
15      n     street_name       UTF-8   street to turn onto ("onto Main St")
15+n    1     next_turn_type    u8      present iff bit0
16+n    1     next_turn_mod     u8      present iff bit0
```

- Maximum payload: 17 + 24 = **41 bytes**.
- `flags`:
  - `bit0 has_next` — the two trailing bytes describe the maneuver *after* this one
    (shown as the "then" strip on the device).
  - `bit1 has_street` — `street_len > 0` (redundant but keeps the parser branchless;
    senders must keep the two consistent).
  - `bit2 final_approach` — distance < 100 m; device may switch to a
    "prepare now" emphasis (accent border / bigger countdown).
  - `bit3 eta_dest_valid` — `eta_dest_min` carries a value.
- When the sender has no meaningful value for a numeric field it sends `0`
  (and clears the corresponding flag bit), never a sentinel like −1.
- `distance_cm` counts **down** as the user approaches. The device renders
  `250 m` / `1.2 km` / `350 ft` locally from cm, using the units set with
  `CMD_SET_UNITS` (§10.1), so units never round-trip over BLE.

### 5.2 `NAV_STATUS` (0x02) — session lifecycle

```
Offset  Size  Field   Type
0       1     state   u8
1       1     source  u8
2       1     rsv     u8  (0)
3       1     msg_len n   0 … 40
4       n     msg     UTF-8
```

`state` values: `0x00` stopped · `0x01` active · `0x02` rerouting ·
`0x03` arrived · `0x04` off_route.

`source` values: `0x00` unknown · `0x01` google_maps_sniff · `0x02` waze_sniff ·
`0x03` mapbox · `0x04` google_directions · `0x05` simulator.

On `stopped` the device clears the nav screen and falls back to the status
screen. `msg` is a human label ("Rerouting…", destination name); the device shows
it as-is.

### 5.3 `NAV_ROUTE` (0x03) — route summary (optional, once per route)

```
Offset  Size  Field               Type
0       4     total_distance_cm   u32 LE
4       2     total_time_min     u16 LE
6       1     dest_len           n, 0 … 40
7       n     destination        UTF-8
```

Sent once when a route starts. The device shows it on the nav screen header
("→ Home · 12 km · 14 min"). Both `NAV_ROUTE` and `NAV_STATUS(active)` arriving is
legal; the device keeps whichever arrived last for its header.

---

## 6. `CALL_EVENT` (0x10) — caller ID

```
Offset  Size  Field       Type
0       1     state       u8    0x00 idle, 0x01 ringing, 0x02 active
1       1     flags       u8    bit0 has_name
2       1     number_len  n     0 … 20
3       1     name_len    m     0 … 32
4       n     number      UTF-8 (digits, may carry "+")
4+n     m     name        UTF-8
```

Max payload: 4 + 20 + 32 = **56 bytes**.

- `ringing` **preempts** every screen (device switches to the call screen with a
  pulse animation). `idle` releases it back to the previous screen. `active`
  keeps the call screen in "ongoing" style.
- The phone must send `idle` when the call ends even if `ringing` was never seen
  (race with connection), so the device never hangs on a ghost call.

---

## 7. DeviceStatus characteristic (fixed 12 bytes, unframed)

Read after connect; notified on change. Plain fixed layout, **no** framing/CRC
(the value is not a message stream).

```
Offset  Size  Field           Type
0       1     proto_version   u8    0x01
1       1     fw_major        u8
2       1     fw_minor        u8
3       1     fw_patch        u8
4       1     battery_pct     u8    0 … 100, 0xFF = no battery gauge (USB)
5       1     current_screen  u8    §4.3
6       2     uptime_s        u16 LE
8       1     dropped_packets u8    framing/CRC failures since boot (wraps)
9       1     flags           u8    bit0 ble_connected, bit1 nav_active,
                                    bit2 call_active, bit3 media_active,
                                    bit4 snoozed
10      2     rsv             0x00 0x00
```

---

## 8. Media packets

### 8.1 `MEDIA_INFO` (0x20) — track metadata

```
Offset  Size  Field        Type
0       1     state        u8    0x00 stopped, 0x01 playing, 0x02 paused
1       1     rsv          u8    0
2       2     duration_s   u16 LE  track length
4       2     position_s   u16 LE  current position
6       1     title_len    n     0 … 30
7       1     artist_len   m     0 … 30
8       n     title        UTF-8
8+n     m     artist       UTF-8
```

Max payload: 8 + 60 = **68 bytes**. Sent when the track changes or on connect if
a session is playing.

### 8.2 `MEDIA_POS` (0x21) — position tick

```
Offset  Size  Field        Type
0       2     position_s   u16 LE
2       2     duration_s   u16 LE  (0 = unchanged)
```

Payload is exactly **4 bytes**. Sent every second while playing; lets the device's
progress bar advance smoothly without re-sending metadata.

---

## 9. Golden vectors (framing layer)

All vectors use SEQ = 0 and the payload given in the hex column. CRC-16 covers
TYPE, LEN, SEQ and payload.

### 9.1 CRC-16 check values

| Input (ASCII) | CRC-16/CCITT-FALSE |
| --- | --- |
| `""` | `0xFFFF` |
| `"123456789"` | `0x29B1` |
| `"A7"` | `0x6546` |

### 9.2 `NAV_TURN` example

Payload (24 bytes):

```
05 00 03 00 60 EA 00 00 0E 00 FF FF 40 1F 07 4D 61 69 6E 20 53 74 05 00
```

Field-by-field: `turn_type=RIGHT (0x05)`, `modifier=0`, `flags=0x03`
(has_next 0x01 | has_street 0x02), `turn_seq=0`, `distance_cm=60000` (600 m),
`eta_to_turn_s=14`, `eta_dest_min=0xFFFF` (invalid), `speed_kmh_x10=0x1F40`
(80.0 km/h), `street_len=7` → "Main St", `next_turn_type=RIGHT`, `next_turn_mod=0`.

Full wire packet (32 bytes, CRC-16 = `0xAA92`, stored at the packet end):

```
A7 01 01 18 00 00 05 00 03 00 60 EA 00 00 0E 00 FF FF 40 1F 07 4D 61 69 6E 20 53 74 05 00 92 AA
```

`tools/protocol_test.py` verifies that the firmware C parser, the Python mirror
and this vector agree byte-for-byte.

### 9.3 `MEDIA_POS` example

Payload `2C 01 00 00` (position 300 s, duration unchanged), CRC-16 = `0x830F`:

```
A7 01 21 04 00 00 2C 01 00 00 0F 83
```

---

## 10. Command packets

### 10.1 `CMD_TO_DEVICE` (0x30) — phone → device

Payload: `cmd u8` + parameters.

| cmd | Name | Params | Effect |
| --- | --- | --- | --- |
| `0x01` | `PING` | — | device replies `PONG` (§10.2) |
| `0x02` | `SET_BRIGHTNESS` | `u8 0…100` | backlight PWM duty in % |
| `0x03` | `SHOW_SCREEN` | `u8 screen` (§4.3) | switch screen (does not change auto-priority) |
| `0x04` | `SET_UNITS` | `u8 0=metric, 1=imperial` | distance rendering |
| `0x05` | `SET_CLOCK_24H` | `u8 0/1` | clock rendering |
| `0x06` | `SET_TIME` | `u32 LE epoch (s)` | sets device clock; send the **local wall clock as if UTC** (UTC epoch + your UTC offset) — the device has no TZ database and formats naively |
| `0x07` | `SNOOZE_NAV` | `u8 minutes` | dim nav screen content (0 = unsnooze) |
| `0x08` | `REQUEST_STATUS` | — | force a DeviceStatus notify |

The app sends `PING` on connect (after MTU exchange) and `SET_TIME` right after a
successful `PONG`, then applies the stored unit/brightness settings. This makes the
device fully stateless across reboots.

### 10.2 `CMD_FROM_DEVICE` (0x31) — device → phone (via MediaCommand notify)

Payload: `cmd u8` + parameters.

| cmd | Name | Params | Phone action |
| --- | --- | --- | --- |
| `0x01` | `MEDIA_CMD` | `button u8` | dispatch to active MediaSession: `0x00` play/pause · `0x01` next · `0x02` previous · `0x03` volume up · `0x04` volume down · `0x05` stop |
| `0x02` | `PONG` | — | answer to PING |
| `0x03` | `CALL_CTRL` | `action u8` | `0x00` answer ringing call · `0x01` decline ringing call (TelecomManager, needs runtime permission) |
| `0x04` | `ACK` | `u16 LE echoed SEQ` | reserved |

Buttons only fire from touch events on the device's music screen; the phone maps
`volume up/down` to key events via the media session (or, if no session is active,
to system volume through the same bridge, Android only).

---

## 11. Versioning and compatibility

- Bumping a payload layout ⇒ bump framing `VERSION` and `proto_version`, and
  add a new section here. Receivers drop mismatched versions (they will not
  try to parse newer payloads).
- Adding a new packet type or a new `cmd` value ⇒ **no** version bump; unknown
  values are ignored per §3.
- The conformance test pins this document against the code; a build that
  disagrees with the spec fails `tools/protocol_test.py`.
