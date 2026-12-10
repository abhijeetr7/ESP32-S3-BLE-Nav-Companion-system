/*
 * ui.cpp — theme, event queue, screen manager, boot/status screens.
 *
 * Screen priority (docs/BLE_PROTOCOL.md §4.3):
 *   CALL (ringing/active)  >  NAV (navigating)  >  MUSIC (playing/paused)
 *   >  STATUS (idle clock).
 * Swiping on the device manually cycles STATUS -> NAV -> MUSIC -> ...;
 * the manual pick sticks until the next priority change (a call or a nav
 * session always reclaims the screen).
 */
#include "ui.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <time.h>

#include "companion_ble.h"
#include "display.h"

/* ------------------------- palette ------------------------- */

#define COL_BG      lv_color_hex(0x0B0F14)
#define COL_PANEL   lv_color_hex(0x131A22)
#define COL_ACCENT  lv_color_hex(0x57E3B4)
#define COL_TEXT    lv_color_hex(0xE8EEF4)
#define COL_MUTED   lv_color_hex(0x8CA0B4)
#define COL_WARN    lv_color_hex(0xF5A524)
#define COL_RED     lv_color_hex(0xEF4444)

lv_color_t navc_theme_arrow_color(void) { return COL_ACCENT; }
lv_color_t navc_theme_arrow_secondary_color(void) { return lv_color_hex(0x3D566E); }

/* ------------------------- state ------------------------- */

static QueueHandle_t s_evt_queue;

static lv_obj_t *s_scr_boot, *s_scr_status, *s_scr_nav, *s_scr_call, *s_scr_music;
static uint8_t s_cur_screen = NAVC_SCREEN_BOOT;

/* auto-priority state, updated from events */
static uint8_t s_nav_state   = NAVC_NAV_STOPPED;
static uint8_t s_call_state  = NAVC_CALL_IDLE;
static uint8_t s_media_state = NAVC_MEDIA_STOPPED;
static bool s_ble_connected  = false;
static bool s_manual         = false;   /* user swiped to a screen */
static uint32_t s_snooze_until_ms = 0;

/* settings applied by the app (§10.1); re-sent by the app on every connect */
static bool s_units_imperial = false;
static bool s_clock_24h     = true;
static uint32_t s_epoch      = 0;       /* local wall clock, set by SET_TIME */
static uint32_t s_epoch_ms   = 0;       /* millis() when s_epoch was set      */

/* status screen widgets */
static lv_obj_t *s_lbl_clock, *s_lbl_date, *s_lbl_ble, *s_lbl_debug;

/* per-screen builders (ui_nav.cpp / ui_call.cpp / ui_music.cpp) */
extern void navc_nav_screen_create(lv_obj_t *scr);
extern void navc_call_screen_create(lv_obj_t *scr);
extern void navc_music_screen_create(lv_obj_t *scr);
/* per-screen event appliers */
extern void navc_nav_on_turn(const navc_turn_t *t);
extern void navc_nav_on_status(const navc_status_t *s);
extern void navc_nav_on_route(const navc_route_t *r);
extern void navc_call_on_call(const navc_call_t *c);
extern void navc_music_on_media(const navc_media_t *m);
extern void navc_music_on_pos(const navc_media_pos_t *p);

/* ------------------------- helpers ------------------------- */

static void scr_common_style(lv_obj_t *scr)
{
    lv_obj_set_style_bg_color(scr, COL_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
}

static void switch_screen(uint8_t screen, bool force)
{
    if (screen == s_cur_screen) {
        return;
    }
    /* Manual picks are honored; force reclaims (call/nav priority). */
    if (s_manual && !force) {
        return;
    }
    lv_obj_t *scr = s_scr_boot;
    switch (screen) {
    case NAVC_SCREEN_STATUS: scr = s_scr_status; break;
    case NAVC_SCREEN_NAV:    scr = s_scr_nav;    break;
    case NAVC_SCREEN_CALL:   scr = s_scr_call;   break;
    case NAVC_SCREEN_MUSIC:  scr = s_scr_music;  break;
    default: break;
    }
    s_cur_screen = screen;
    lv_scr_load(scr);
    navc_ble_notify_status();
}

static void recompute_priority(bool force)
{
    uint8_t target;
    if (s_call_state == NAVC_CALL_RINGING || s_call_state == NAVC_CALL_ACTIVE) {
        target = NAVC_SCREEN_CALL;
        s_manual = false;
    } else if (s_nav_state == NAVC_NAV_ACTIVE) {
        target = NAVC_SCREEN_NAV;
        if (force) {
            s_manual = false;
        }
    } else if (s_media_state != NAVC_MEDIA_STOPPED) {
        target = NAVC_SCREEN_MUSIC;
    } else {
        target = NAVC_SCREEN_STATUS;
    }
    switch_screen(target, force);
}

/* swipe between STATUS / NAV / MUSIC (never the call screen) */
static void cycle_screens(int8_t dir)
{
    static const uint8_t order[3] = {
        NAVC_SCREEN_STATUS, NAVC_SCREEN_NAV, NAVC_SCREEN_MUSIC
    };
    int8_t i = 0;
    for (int8_t k = 0; k < 3; k++) {
        if (order[k] == s_cur_screen) {
            i = k;
        }
    }
    i = (int8_t)((i + dir + 3) % 3);
    s_manual = true;
    switch_screen(order[i], true);
}

static void gesture_cb(lv_event_t *e)
{
    (void)e;
    lv_indev_t *indev = lv_indev_get_act();
    if (indev == NULL) {
        return;
    }
    lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (s_call_state == NAVC_CALL_RINGING) {
        return;    /* don't walk away from a ringing call by accident */
    }
    if (dir == LV_DIR_LEFT) {
        cycle_screens(+1);
    } else if (dir == LV_DIR_RIGHT) {
        cycle_screens(-1);
    }
}

/* ------------------------- boot screen ------------------------- */

static void boot_timer_cb(lv_timer_t *t)
{
    lv_timer_del(t);
    if (s_cur_screen == NAVC_SCREEN_BOOT) {
        s_cur_screen = NAVC_SCREEN_STATUS;
        lv_scr_load(s_scr_status);
        navc_ble_notify_status();
    }
}

static void boot_screen_create(void)
{
    s_scr_boot = lv_obj_create(NULL);
    scr_common_style(s_scr_boot);
    lv_obj_set_flex_flow(s_scr_boot, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_scr_boot, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *title = lv_label_create(s_scr_boot);
    lv_label_set_text(title, "NAV");
    lv_obj_set_style_text_color(title, COL_ACCENT, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_48, 0);

    lv_obj_t *sub = lv_label_create(s_scr_boot);
    lv_label_set_text(sub, "COMPANION");
    lv_obj_set_style_text_color(sub, COL_MUTED, 0);
    lv_obj_set_style_text_font(sub, &lv_font_montserrat_20, 0);

    lv_obj_t *ver = lv_label_create(s_scr_boot);
    lv_label_set_text(ver, "fw " NAVC_FW_VERSION " - proto 1");
    lv_obj_set_style_text_color(ver, COL_MUTED, 0);

    lv_timer_create(boot_timer_cb, 1800, NULL);
}

/* ------------------------- status screen ------------------------- */

static void clock_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (s_lbl_clock == NULL) {
        return;
    }
    if (s_epoch == 0) {
        lv_label_set_text(s_lbl_clock, "--:--");
        lv_label_set_text(s_lbl_date, "waiting for app time");
        return;
    }
    uint32_t now = s_epoch + (millis() - s_epoch_ms) / 1000u;
    char buf[24];
    navc_fmt_clock(now, s_clock_24h, buf, sizeof(buf));
    lv_label_set_text(s_lbl_clock, buf);
    time_t tt = (time_t)now;
    struct tm tmv;
    gmtime_r(&tt, &tmv);
    static const char *const days[7] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };
    static const char *const months[12] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    snprintf(buf, sizeof(buf), "%s %d %s", days[tmv.tm_wday], tmv.tm_mday,
             months[tmv.tm_mon]);
    lv_label_set_text(s_lbl_date, buf);
}

static void status_screen_create(void)
{
    s_scr_status = lv_obj_create(NULL);
    scr_common_style(s_scr_status);
    lv_obj_set_flex_flow(s_scr_status, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_scr_status, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    s_lbl_clock = lv_label_create(s_scr_status);
    lv_label_set_text(s_lbl_clock, "--:--");
    lv_obj_set_style_text_color(s_lbl_clock, COL_TEXT, 0);
    lv_obj_set_style_text_font(s_lbl_clock, &lv_font_montserrat_48, 0);

    s_lbl_date = lv_label_create(s_scr_status);
    lv_label_set_text(s_lbl_date, "waiting for app time");
    lv_obj_set_style_text_color(s_lbl_date, COL_MUTED, 0);
    lv_obj_set_style_text_font(s_lbl_date, &lv_font_montserrat_16, 0);
    lv_obj_set_style_pad_top(s_lbl_date, 4, 0);

    s_lbl_ble = lv_label_create(s_scr_status);
    lv_label_set_text(s_lbl_ble, LV_SYMBOL_BLUETOOTH " disconnected");
    lv_obj_set_style_text_color(s_lbl_ble, COL_MUTED, 0);
    lv_obj_set_style_text_font(s_lbl_ble, &lv_font_montserrat_16, 0);
    lv_obj_set_style_pad_top(s_lbl_ble, 28, 0);

    s_lbl_debug = lv_label_create(s_scr_status);
    lv_label_set_text(s_lbl_debug, "");
    lv_obj_set_style_text_color(s_lbl_debug, COL_MUTED, 0);
    lv_obj_set_style_text_font(s_lbl_debug, &lv_font_montserrat_14, 0);
    lv_obj_set_width(s_lbl_debug, 290);
    lv_label_set_long_mode(s_lbl_debug, LV_LABEL_LONG_DOT);

    lv_timer_create(clock_timer_cb, 1000, NULL);
}

/* ------------------------- formatting helpers ------------------------- */

void navc_fmt_distance(uint32_t distance_cm, char *buf, size_t cap)
{
    if (s_units_imperial) {
        uint32_t feet = distance_cm / 30;           /* 1 ft = 30.48 cm */
        if (feet < 1320) {                          /* below 1/4 mile */
            snprintf(buf, cap, "%lu ft", (unsigned long)feet);
        } else {
            uint32_t miles_x10 = distance_cm / 160934u;   /* 0.1 mi steps */
            snprintf(buf, cap, "%lu.%lu mi",
                     (unsigned long)(miles_x10 / 10u),
                     (unsigned long)(miles_x10 % 10u));
        }
    } else {
        if (distance_cm < 100000u) {
            snprintf(buf, cap, "%lu m", (unsigned long)(distance_cm / 100u));
        } else {
            uint32_t km_x10 = distance_cm / 100000u;      /* 0.1 km steps */
            snprintf(buf, cap, "%lu.%lu km",
                     (unsigned long)(km_x10 / 10u),
                     (unsigned long)(km_x10 % 10u));
        }
    }
}

void navc_fmt_duration(uint16_t seconds, char *buf, size_t cap)
{
    if (seconds < 3600) {
        snprintf(buf, cap, "%d min", seconds / 60);
    } else {
        snprintf(buf, cap, "%dh%02d", seconds / 3600, (seconds % 3600) / 60);
    }
}

void navc_fmt_clock(uint32_t epoch_s, bool h24, char *buf, size_t cap)
{
    time_t tt = (time_t)epoch_s;
    struct tm tmv;
    gmtime_r(&tt, &tmv);
    if (h24) {
        snprintf(buf, cap, "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    } else {
        int h = tmv.tm_hour % 12;
        if (h == 0) {
            h = 12;
        }
        const char *ampm = tmv.tm_hour < 12 ? "am" : "pm";
        snprintf(buf, cap, "%d:%02d %s", h, tmv.tm_min, ampm);
    }
}

/* ------------------------- event application ------------------------- */

static void apply_evt(const navc_evt_t *ev)
{
    switch (ev->kind) {
    case NAVC_EVT_CONNECT:
        s_ble_connected = ev->e.connected;
        if (s_lbl_ble != NULL) {
            lv_label_set_text(s_lbl_ble, ev->e.connected
                ? LV_SYMBOL_BLUETOOTH " connected"
                : LV_SYMBOL_BLUETOOTH " disconnected");
            lv_obj_set_style_text_color(s_lbl_ble,
                ev->e.connected ? COL_ACCENT : COL_MUTED, 0);
        }
        break;

    case NAVC_EVT_TURN:
        navc_nav_on_turn(&ev->e.turn);
        break;

    case NAVC_EVT_STATUS:
        navc_nav_on_status(&ev->e.status);
        s_nav_state = ev->e.status.state;
        recompute_priority(true);
        break;

    case NAVC_EVT_ROUTE:
        navc_nav_on_route(&ev->e.route);
        break;

    case NAVC_EVT_CALL:
        navc_call_on_call(&ev->e.call);
        s_call_state = ev->e.call.state;
        recompute_priority(true);
        break;

    case NAVC_EVT_MEDIA_INFO:
        navc_music_on_media(&ev->e.media);
        s_media_state = ev->e.media.state;
        recompute_priority(false);
        break;

    case NAVC_EVT_MEDIA_POS:
        navc_music_on_pos(&ev->e.media_pos);
        break;

    case NAVC_EVT_CMD: {
        const navc_cmd_t *c = &ev->e.cmd;
        switch (c->cmd) {
        case NAVC_CMD_SET_BRIGHTNESS: navc_display_set_brightness(c->p0); break;
        case NAVC_CMD_SHOW_SCREEN:
            s_manual = true;
            switch_screen(c->p0, true);
            break;
        case NAVC_CMD_SET_UNITS:     navc_ui_apply_units(c->p0);     break;
        case NAVC_CMD_SET_CLOCK_24H: navc_ui_apply_clock24(c->p0);   break;
        case NAVC_CMD_SET_TIME:      navc_ui_apply_time(
            (uint32_t)c->p0 | ((uint32_t)c->p1 << 8) |
            ((uint32_t)c->p2 << 16) | ((uint32_t)c->p3 << 24));     break;
        case NAVC_CMD_SNOOZE_NAV:    navc_ui_snooze(c->p0);          break;
        default: break;    /* PING/REQUEST_STATUS answered in companion_ble */
        }
        break;
    }

    case NAVC_EVT_DEBUG:
        if (s_lbl_debug != NULL) {
            lv_label_set_text(s_lbl_debug, ev->e.debug.text);
        }
        break;

    default:
        break;
    }
}

/* ------------------------- public API ------------------------- */

bool navc_ui_push_event(const navc_evt_t *evt)
{
    if (s_evt_queue == NULL) {
        return false;
    }
    return xQueueSend(s_evt_queue, evt, 0) == pdTRUE;
}

void navc_ui_init(void)
{
    s_evt_queue = xQueueCreate(8, sizeof(navc_evt_t));

    /* dark base theme; screens add their own palette on top */
    lv_theme_t *th = lv_theme_default_init(lv_disp_get_default(),
                                           lv_palette_main(LV_PALETTE_BLUE),
                                           lv_palette_main(LV_PALETTE_CYAN),
                                           true, NULL);
    lv_disp_set_theme(lv_disp_get_default(), th);

    boot_screen_create();
    status_screen_create();

    s_scr_nav = lv_obj_create(NULL);
    scr_common_style(s_scr_nav);
    navc_nav_screen_create(s_scr_nav);

    s_scr_call = lv_obj_create(NULL);
    scr_common_style(s_scr_call);
    navc_call_screen_create(s_scr_call);

    s_scr_music = lv_obj_create(NULL);
    scr_common_style(s_scr_music);
    navc_music_screen_create(s_scr_music);

    lv_obj_add_event_cb(s_scr_status, gesture_cb, LV_EVENT_GESTURE, NULL);
    lv_obj_add_event_cb(s_scr_nav, gesture_cb, LV_EVENT_GESTURE, NULL);
    lv_obj_add_event_cb(s_scr_music, gesture_cb, LV_EVENT_GESTURE, NULL);
    lv_obj_add_event_cb(s_scr_call, gesture_cb, LV_EVENT_GESTURE, NULL);
    lv_obj_add_event_cb(s_scr_boot, gesture_cb, LV_EVENT_GESTURE, NULL);

    lv_scr_load(s_scr_boot);
}

void navc_ui_tick(void)
{
    navc_evt_t ev;
    while (xQueueReceive(s_evt_queue, &ev, 0) == pdTRUE) {
        apply_evt(&ev);
    }
    lv_timer_handler();
}

uint8_t navc_ui_current_screen(void) { return s_cur_screen; }
bool navc_ui_nav_active(void)   { return s_nav_state == NAVC_NAV_ACTIVE; }
bool navc_ui_call_active(void)  { return s_call_state != NAVC_CALL_IDLE; }
bool navc_ui_media_active(void){ return s_media_state != NAVC_MEDIA_STOPPED; }
bool navc_ui_snoozed(void)      { return millis() < s_snooze_until_ms; }

void navc_ui_apply_units(uint8_t imperial)
{
    s_units_imperial = imperial != 0;
    /* nav screen re-renders distance text on its next 500 ms tick */
}

void navc_ui_apply_clock24(uint8_t on)
{
    s_clock_24h = on != 0;
    clock_timer_cb(NULL);
}

void navc_ui_apply_time(uint32_t epoch_s)
{
    s_epoch = epoch_s;
    s_epoch_ms = millis();
    clock_timer_cb(NULL);
}

void navc_ui_show_screen(uint8_t screen)
{
    if (screen <= NAVC_SCREEN_MUSIC) {
        s_manual = true;
        switch_screen(screen, true);
    }
}

void navc_ui_snooze(uint8_t minutes)
{
    if (minutes == 0) {
        s_snooze_until_ms = 0;
    } else {
        s_snooze_until_ms = millis() + (uint32_t)minutes * 60000u;
    }
}
