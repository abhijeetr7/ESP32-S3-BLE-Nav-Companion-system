# Troubleshooting

Grouped by symptom. Wire/serial basics first, then BLE, then the
sniffer-specific parts.

## Power / display

**Backlight on but white/black screen**
- Wrong driver: the shipped config assumes ILI9341 (`tft_setup.h`). Check
  the panel's label — ST7789/ST7735 need the corresponding driver macro.
- Colors inverted (white bg in dark UI): define `TFT_INVERSION_ON` in
  `tft_setup.h`.
- Red/blue swapped: define `TFT_RGB_ORDER TFT_BGR`.

**Image mirrored or upside-down**
- `tft.setRotation(1)` in `display.cpp` defines the frame: 0 = portrait,
  1 = landscape, 2/3 = the other two. Touch calibration is per-rotation —
  recalibrate after changing it.

**Random glitches / corrupted arrow redraws at high SPI clock**
- Drop `SPI_FREQUENCY` (40 MHz → 27 MHz) in `tft_setup.h`; shorten wires;
  add a 100 nF cap across VCC/GND at the panel.

**Touch is offset or mirrored**
- The shipped calibration (`s_cal_data` in `display.cpp`) is a sane default,
  not your panel's truth. Run the TFT_eSPI *Touch_calibrate* example once
  with `tft.setRotation(1)`, copy the printed 5 values into `s_cal_data`.
- If X/Y are swapped rather than skewed, your panel has the touch controller
  rotated 90° vs the glass — swap the calibration matrix accordingly.

## BLE

**Scan finds nothing**
- The device advertises as `NavCompanion S3` with its service UUID. The
  app filters **by service UUID** — if you changed the UUID in the spec,
  change `ProtoUuids` in `protocol.dart` and `companion_ble.cpp` together
  (the conformance test catches mismatches).
- Location services must be ON for BLE scanning on Android 8–11.
- Serial log on the device says `advertising as ...` — if it doesn't,
  BLE never started (check boot log for NimBLE errors).

**Connects, then drops every few seconds**
- BLE supervision timeout + interference; move the device off the
  dashboard-USB (USB3 ports radiate in the 2.4 GHz band — use a USB2
  extension or a short cable).
- The firmware restarts advertising in `onDisconnect`, so the app's Connect
  button recovers without restart.

**"ATT MTU too small" in the app log**
- Some older stacks cap MTU at 23. Packets need ≥ 89 total; the app shows
  an error banner and refuses to send framed packets below that. Update the
  phone's Bluetooth firmware or test with a modern device.

**Turns arrive but caller ID never does**
- Android 31+ hides the incoming number from third-party apps; the app
  supplements it with the dialer's notification (Google/Samsung dialers
  covered). Non-covered dialers show "Unknown caller" — extend the package
  list in `NotificationSnifferService.kt`.

**Media buttons on the device do nothing**
- Media control requires (a) notification access granted, (b) a media
  session actually active (play something first), (c) the app subscribed —
  it subscribes automatically on Connect.
- Volume buttons change **system** media volume (AudioManager), which
  always works; play/pause/next go through the active MediaSession.

## Notification sniffer

**Nothing shows up while navigating in Google Maps**
1. Settings → *Notification access* must be granted (the in-app Settings
   screen checks and links to it).
2. Google Maps must actually be in **active navigation** — the passive
   "route preview" doesn't post the turn notifications this reads.
3. Check the phone language: the parser's maneuver keywords are English
   ("turn left onto …"). For another language, add the phrases to
   `notification_source.dart` → `_turnAndStreet`.
4. Some Maps versions split title/text differently; enable the app's
   activity log — the raw `{pkg,title,text,bigText}` of every forwarded
   notification can be inspected by adding a debug print in `_onEvent`.

**Sniffer dies after hours**
- Vendor battery managers kill notification listeners. Exclude the app
  from battery optimization; on Samsung/Xiaomi also enable "unrestricted
  data" / autostart.

**Waze shows distance but wrong maneuvers**
- Waze localizes notifications aggressively; the same keyword table
  applies. Verify with the activity log what the notification text looks
  like and extend the patterns.

## Protocol / firmware

**Device shows nothing on the nav screen, app log says writes succeed**
- Run `python tools/protocol_test.py` — if it fails, firmware and app are
  out of sync (version drift). The firmware drops bad CRC/magic silently
  and increments DeviceStatus.droppedPackets — the home screen shows a
  "dropped N" chip when that happens.
- Firmware version must be ≥ the protocol version it advertises in
  DeviceStatus (proto 1 = this repo).

**Weird arrows for a specific turn type**
- Geometry lives in `tools/arrow_geometry.py`; regenerate the C table and
  the doc PNG (`tools/gen_arrows_table.py`, `tools/arrow_preview.py`),
  rebuild. The PNG is the reference — if the device matches the PNG, the
  renderer is fine and the shape is the thing to tweak.

**LVGL crashes (boot loop) after your edits**
- `LV_MEM_CUSTOM=1` uses the system heap: the big static buffers (arrow
  canvas 46 KB + mini 4.5 KB in .bss) are fine, but watch `LV_MEM` if you
  add screens. Lower `LV_DISP_DEF_REFR_PERIOD` noise by reducing
  `NAVC_LV_BUF_LINES` in display.cpp (default 40).

**Clock shows garbage time**
- The device has no RTC; time arrives via `CMD_SET_TIME` after the app
  connects and the device answers PING. No app = clock stays `--:--`.
