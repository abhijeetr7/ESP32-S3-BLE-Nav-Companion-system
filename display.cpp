/*
 * display.cpp — TFT_eSPI + LVGL glue for the Nav Companion panel.
 *
 * Flush:   LVGL hands us dirty areas in RGB565; we push them through
 *          TFT_eSPI's setAddrWindow/pushColors with byte-swap enabled
 *          (LV_COLOR_16_SWAP == 0 in lv_conf.h, swap happens here).
 * Touch:   XPT2046 via TFT_eSPI (TOUCH_CS defined in User_Setup.h),
 *          coordinates mapped into the rotated (landscape) frame.
 *
 * LVGL is driven from the Arduino loop (navc_ui_tick), never from ISR/task
 * context, so no locking is needed here.
 */
#include "display.h"

#include <Arduino.h>
#include <lvgl.h>
#include <TFT_eSPI.h>

static TFT_eSPI tft;

/* LVGL draw buffer: 40 lines of the 320-wide panel (25.6 KB) — enough for
 * flicker-free arrow redraws while keeping the heap comfortable. */
#define NAVC_LV_BUF_LINES 40
static lv_color_t s_draw_buf[NAVC_SCREEN_W * NAVC_LV_BUF_LINES];

static lv_disp_draw_buf_t s_disp_buf;
static lv_disp_drv_t s_disp_drv;
static lv_indev_drv_t s_indev_drv;

/* Default XPT2046 calibration (TFT_eSPI example values, rotation 1).
 * Panel-dependent: run the TFT_eSPI Touch_calibrate sketch to get your own
 * (see docs/TROUBLESHOOTING.md "Touch is offset/mirrored"). */
static uint16_t s_cal_data[5] = { 275, 3620, 264, 3532, 1 };

static uint8_t s_brightness = 60;   /* % */

/* ---------------- LVGL flush ---------------- */

static void flush_cb(lv_disp_drv_t *disp, const lv_area_t *area,
                     lv_color_t *color_p)
{
    uint32_t w = (uint32_t)(area->x2 - area->x1 + 1);
    uint32_t h = (uint32_t)(area->y2 - area->y1 + 1);
    if (w == 0 || h == 0) {
        lv_disp_flush_ready(disp);
        return;
    }
    tft.startWrite();
    tft.setAddrWindow((int32_t)area->x1, (int32_t)area->y1, w, h);
    tft.pushColors((uint16_t *)color_p, w * h, true);
    tft.endWrite();
    lv_disp_flush_ready(disp);
}

/* ---------------- LVGL touch input ---------------- */

static void touch_read_cb(lv_indev_drv_t *indev, lv_indev_data_t *data)
{
    uint16_t tx = 0, ty = 0;
    if (tft.getTouch(&tx, &ty)) {
        data->point.x = (lv_coord_t)tx;
        data->point.y = (lv_coord_t)ty;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

/* ---------------- backlight ---------------- */

void navc_display_set_brightness(uint8_t pct)
{
    if (pct > 100) {
        pct = 100;
    }
    s_brightness = pct;
    /* 8-bit LEDC resolution: 0..255 <-> 0..100 % */
    uint32_t duty = ((uint32_t)pct * 255u) / 100u;
    ledcWrite(NAVC_BACKLIGHT_LEDC_CH, duty);
}

uint8_t navc_display_get_brightness(void)
{
    return s_brightness;
}

/* ---------------- init ---------------- */

void navc_display_init(void)
{
    /* backlight PWM first so the panel never boots at full blast */
    ledcSetup(NAVC_BACKLIGHT_LEDC_CH, 5000, 8);
    ledcAttachPin(NAVC_BACKLIGHT_PIN, NAVC_BACKLIGHT_LEDC_CH);

    tft.init();
    tft.setRotation(1);          /* landscape 320x240 */
    tft.fillScreen(TFT_BLACK);
    tft.setTouch(s_cal_data);

    navc_display_set_brightness(s_brightness);

    lv_init();
    lv_disp_draw_buf_init(&s_disp_buf, s_draw_buf, NULL,
                          NAVC_SCREEN_W * NAVC_LV_BUF_LINES);
    lv_disp_drv_init(&s_disp_drv);
    s_disp_drv.hor_res = NAVC_SCREEN_W;
    s_disp_drv.ver_res = NAVC_SCREEN_H;
    s_disp_drv.flush_cb = flush_cb;
    s_disp_drv.draw_buf = &s_disp_buf;
    lv_disp_drv_register(&s_disp_drv);

    lv_indev_drv_init(&s_indev_drv);
    s_indev_drv.type = LV_INDEV_TYPE_POINTER;
    s_indev_drv.read_cb = touch_read_cb;
    lv_indev_drv_register(&s_indev_drv);
}
