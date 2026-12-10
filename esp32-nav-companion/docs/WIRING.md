# Wiring — ESP32-S3 + ILI9341 + XPT2046

Default pin map of this repo. **All pins are configurable** in
`firmware/include/tft_setup.h` (display bus + touch CS) and
`firmware/src/display.h` (backlight).

## Pin table

| TFT / touch pin | ESP32-S3 GPIO | Notes |
| --- | --- | --- |
| VCC | 3V3 | 3.3 V logic — **not 5 V** |
| GND | GND | |
| SCK (SCL) | GPIO 10 | SPI clock |
| SDI / MOSI | GPIO 11 | SPI data (MCU → panel) |
| SDO / MISO | GPIO 12 | SPI data in (panel/touch → MCU) |
| CS | GPIO 9 | panel chip select |
| DC / RS | GPIO 8 | data/command select |
| RST | GPIO 14 | tie to 3V3 and use `-1` in tft_setup.h if your panel lacks RST |
| BL / LED | GPIO 15 | backlight, PWM (LEDC ch 0, 5 kHz) |
| T_CLK / T_DIN / T_DO | shared SCK / MOSI / MISO | XPT2046 shares the panel bus |
| T_CS | GPIO 7 | touch chip select |
| T_IRQ | (not connected) | optional; TFT_eSPI polls |

Cross-reference: the same table lives in `firmware/include/tft_setup.h`.

## Power

- An ILI9341 + backlight draws **~80–150 mA** — power the display from the
  DevKit's **3V3** regulator (rated ~500 mA), not from a bench 3.3 V pin of
  an external programmer.
- Keep SPI wires < 15 cm for the default 40 MHz clock; drop
  `SPI_FREQUENCY` to 27 MHz in `tft_setup.h` for a breadboard build.
- USB supplies the board; a LiPo + charger (e.g. a small TP4054 module)
  works fine — the firmware has no battery gauge and reports `0xFF`
  ("no gauge") in DeviceStatus.

## Assembly notes

1. A DevKitC-1 has two 8-pin/6-pin headers; the pins used here (7–15) are
   on the inner rows — check your board's silk, labels vary between
   revisions.
2. The XPT2046 usually sits on the same flex as the panel; its SPI is
   tolerant of the panel's clock speed only up to ~2.5 MHz — TFT_eSPI
   automatically lowers the clock for touch reads (`SPI_TOUCH_FREQUENCY`).
3. **GPIO 0, 3, 45, 46 on the S3 are strapping pins** — this pin map
   deliberately avoids them.
4. Some cheap modules route BL through a transistor with inverted logic: if
   the screen is dark at 100 % brightness and bright at 0 %, invert the duty
   in `display.cpp::navc_display_set_brightness`.

## Other displays

| Panel | What changes |
| --- | --- |
| ST7789 240×240 (e.g. TTGO T-Display) | in `tft_setup.h`: `ST7789_DRIVER`, `TFT_WIDTH 240`, `TFT_HEIGHT 240`, adjust pins; in `ui_nav.cpp` reduce `ARROW_CANVAS` |
| ST7735 160×128 | as above; also `NAVC_SCREEN_W/H` in `display.h` and the nav-screen layout offsets in `ui_nav.cpp` |
| No touch (CS pin absent) | delete `TOUCH_CS` from `tft_setup.h`; music buttons become unusable — keep at least one input for testing |
| Parallel (RGB) panels | out of scope for TFT_eSPI SPI mode; use a different glue than display.cpp |

## ESP32 (original, not S3)?

Works, but: pin 11/12 are flash pins on the original ESP32 — use VSPI
(18/19/23/5) and adjust `tft_setup.h`; the rest of the firmware is
board-agnostic. The original ESP32 also needs `board = esp32dev` in
`platformio.ini`.
