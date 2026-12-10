<<<<<<< HEAD
# ESP32-S3-BLE-Nav-Companion-system
I built the complete ESP32-S3 BLE Nav Companion system, firmware, phone app, protocol spec, tooling, and full engineering docs, as a self-contained repo, verified end-to-end in the sandbox.

=======
>>>>>>> d79f5dc (ESP32-S3 BLE Nav Companion: firmware, Flutter app, protocol, docs)
# Deliverables — ESP32-S3 BLE Nav Companion

**Repo:** `esp32-nav-companion/` — also packed as `esp32-nav-companion.zip` (same content, no build artifacts).

A complete turn-by-turn navigation companion system:

- **ESP32-S3 + ILI9341 320×240 firmware** — LVGL 8.3, TFT_eSPI, NimBLE (PlatformIO/Arduino). Vector arrows, distance countdown, caller ID with answer/decline, music control, swipe navigation, PWM backlight.
- **Flutter companion app** (Android + iOS) — BLE central, four navigation sources (Google Maps/Waze notification sniffer, Mapbox Directions, Google Directions, simulator), live turn mirror, packet lab, settings.
- **Documented BLE GATT protocol** (`docs/BLE_PROTOCOL.md`) with framed, CRC-checked packets — the single source of truth mirrored in the C firmware codec, the Dart codec, and the test suites.
- **Tooling** — `tools/protocol_test.py` (158-check conformance test that compiles the real firmware codec on the host), arrow geometry editor + C-table generator + preview renderer.

## Verification status (run in this sandbox)

| Check | Result |
| --- | --- |
| `pio run` (esp32-s3-devkitc-1, Arduino core 2.0.14, LVGL 8.3.11, NimBLE 1.4.3) | ✅ exit 0 — 33 % RAM / 30 % flash |
| `python tools/protocol_test.py` | ✅ 158/158 checks pass |
| `flutter analyze` | ✅ no issues |
| `flutter test` (golden vectors) | ✅ 6/6 pass |
| Arrow geometry (tangents, symmetry, bounds, heads) | ✅ verified programmatically |

Not verifiable in the sandbox: real hardware behavior (touch calibration defaults), live BLE radio, and the Android notification sniffer against current Google Maps/Waze builds — see `docs/TROUBLESHOOTING.md` for the field-debug guide.

## Start here

1. `README.md` — overview + bench-demo quickstart
2. `docs/BLE_PROTOCOL.md` — the protocol (before writing any code against it)
3. `docs/FIRMWARE_BUILD.md` / `docs/APP_BUILD.md` — build instructions
