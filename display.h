/*
 * display.h — TFT_eSPI + LVGL glue for the Nav Companion panel.
 *
 * Owns: panel init, LVGL display driver (flush), touch input driver,
 *       PWM backlight brightness.
 */
#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Backlight LED, PWM via LEDC. Keep in sync with docs/WIRING.md. */
#define NAVC_BACKLIGHT_PIN 15
#define NAVC_BACKLIGHT_LEDC_CH 0

/* Screen geometry after rotation (320x240 landscape ILI9341). */
#define NAVC_SCREEN_W 320
#define NAVC_SCREEN_H 240

/*
 * Init TFT_eSPI (pins from include/User_Setup.h), rotate to landscape,
 * start LVGL (display + touch drivers) and turn on the backlight at the
 * default duty.
 */
void navc_display_init(void);

/* Brightness in %, 0-100 (0 = backlight off). Clamped, stored, PWM'd out. */
void navc_display_set_brightness(uint8_t pct);
uint8_t navc_display_get_brightness(void);

#ifdef __cplusplus
}
#endif

#endif /* DISPLAY_H */
