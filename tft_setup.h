/*
 * tft_setup.h — TFT_eSPI configuration for the Nav Companion hardware.
 *
 * Board : ESP32-S3 DevKitC-1 (any S3 module, 4 MB+ flash)
 * Panel : ILI9341 320x240 SPI TFT with XPT2046 resistive touch
 *
 * TFT_eSPI (>= 2.4) picks this file up automatically: TFT_eSPI.h does
 * __has_include(<tft_setup.h>) on the project include path (firmware/include
 * is on it, both via the PlatformIO default and the explicit -I in
 * platformio.ini) and includes it INSTEAD of the library's stock
 * User_Setup.h. No build flags needed.
 *
 * Wiring table and alternatives: docs/WIRING.md
 * Pin changes here must also be mirrored in display.cpp (BACKLIGHT_PIN).
 */

// Driver for panels based on the ILI9341 controller (the most common
// 320x240 SPI TFT). If your colors are swapped, toggle TFT_RGB_ORDER.
#define ILI9341_DRIVER

// Native panel resolution, portrait. Rotation is set in display.cpp
// (rotation 1 = landscape 320x240).
#define TFT_WIDTH  240
#define TFT_HEIGHT 320

/* ---------------- ESP32-S3 pin map (VSPI on GPIO 10/11/12) --------------- */
#define TFT_MISO 12
#define TFT_MOSI 11
#define TFT_SCLK 10
#define TFT_CS    9
#define TFT_DC    8
// Panel reset; use -1 only if RST is hard-wired to the board EN/reset line.
#define TFT_RST  14

// XPT2046 shares the SPI bus with the panel. TFT_eSPI auto-selects the
// driver when TOUCH_CS is defined.
#define TOUCH_CS  7

/* ---------------- SPI clocks --------------- */
// 40 MHz is reliable on short jumper wires; 55-80 MHz works on PCBs.
#define SPI_FREQUENCY       40000000
// Read-back (e.g. reading panel ID) is slower; XPT2046 max ~2.5 MHz.
#define SPI_READ_FREQUENCY  6000000
#define SPI_TOUCH_FREQUENCY 2500000

/* ---------------- Rendering options --------------- */
#define SMOOTH_FONT
// If the display shows nothing but backligt works, try defining this and
// forcing a single-shot transaction (see docs/TROUBLESHOOTING.md):
// #define TFT_SPI_MODE SPI_MODE3

// Uncomment if RED and BLUE are swapped on your panel:
// #define TFT_RGB_ORDER TFT_BGR

// Uncomment if your panel needs inverted colors (white background on boot):
// #define TFT_INVERSION_ON
