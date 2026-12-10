# Firmware build (PlatformIO)

## One-time setup

1. Install **PlatformIO** (CLI or VS Code extension):
   ```bash
   python3 -m pip install platformio     # or: https://platformio.org/install
   ```
2. Plug the ESP32-S3 DevKitC-1 over USB. Most boards expose the built-in
   USB-CDC/JTAG; if yours has two USB ports, use the one labeled **USB**.

## Build / flash / monitor

```bash
cd firmware
pio run                    # build only
pio run -t upload          # build + flash
pio device monitor         # serial console (115200)
```

First build downloads the toolchain + libraries (~1 GB, a few minutes).
Expected result on a clean checkout:

```
RAM:   [===       ]  32.9% (used 107940 bytes from 327680 bytes)
Flash: [===       ]  29.5% (used 929261 bytes from 3145728 bytes)
```

On boot the device prints:

```
=== NavCompanion S3 1.0.0 (proto 1) ===
ready; advertising as "NavCompanion S3"
```

## Version pins (do not bump blindly)

| Dependency | Pinned | Why |
| --- | --- | --- |
| `platform = espressif32@6.5.0` | Arduino core 2.0.14 | stable pairing for the libs below |
| `lvgl@8.3.11` (exact) | LVGL 8.3 line | the UI is written against the 8.3 widget/canvas API; 9.x renamed many symbols |
| `TFT_eSPI@^2.5.43` | | needs ≥ 2.4 for `tft_setup.h` project configs |
| `NimBLE-Arduino@1.4.3` (exact) | | 1.4.x callback API (`ble_gap_conn_desc*`, `NIMBLE_PROPERTY::`) differs from 2.x |
| `board_build.partitions = huge_app.csv` | | app needs ~0.93 MB; default app partition is 1.25 MB — huge_app (3 MB) leaves headroom |

## Configuration files

| File | What it configures |
| --- | --- |
| `include/tft_setup.h` | panel driver, **pin map**, SPI clocks. TFT_eSPI finds it automatically via `__has_include` — no build flags needed. |
| `include/lv_conf.h` | LVGL: RGB565, system heap (`LV_MEM_CUSTOM`), Arduino millis tick, enabled Montserrat sizes (14/16/20/28/36/48), dark default theme. |
| `platformio.ini` | board, flags, library pins, partitions. |

## Rebuilding the arrow table (only if you change arrow shapes)

```bash
cd ..
python3 tools/arrow_preview.py      # refresh docs/images/turn_arrows.png
python3 tools/gen_arrows_table.py   # regenerate firmware/src/arrows_geo.c
cd firmware && pio run
```

## Running the conformance test

The test compiles `nav_packets.c` + `arrows_geo.c` on your host with gcc and
runs 158 checks (golden vectors, cross-implementation enum/UUID equality):

```bash
python3 tools/protocol_test.py
```

## Common build errors

| Error | Fix |
| --- | --- |
| `TFT_WIDTH was not declared` | your `tft_setup.h` is not picked up: it must be named exactly that and live in `firmware/include/` |
| `lv_conf.h not found` | build flag `-DLV_CONF_INCLUDE_SIMPLE` missing (platformio.ini) |
| region `dram0_0_seg' overflowed by …` | you enabled big fonts + PSRAM-off board; reduce `LV_FONT_MONTSERRAT_*` or enable PSRAM |
| upload fails / `A fatal error occurred: Failed to connect` | hold BOOT while it says "Connecting…"; check the cable is a data cable |
| `esp32s3: No such file or directory` | old pio; `pio platform update espressif32` |

## Flashing without PlatformIO

`pio run -t upload` produces `.pio/build/esp32-s3-devkitc1/firmware.bin`;
any esptool setup works:

```bash
esptool.py --chip esp32s3 --port /dev/ttyACM0 --baud 921600 \
  write_flash 0x0 bootloader.bin 0x8000 partitions.bin 0x10000 firmware.bin
```
