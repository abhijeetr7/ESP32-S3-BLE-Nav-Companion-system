/*
 * ui.h — LVGL UI: theme, screen manager, BLE→UI event queue.
 *
 * Threading model
 * ---------------
 * BLE callbacks (NimBLE host task) NEVER touch LVGL. They parse with
 * nav_packets.c and push an navc_evt_t into a FreeRTOS queue
 * (navc_ui_push_event). The Arduino loop drains it (navc_ui_tick) and
 * applies events to widgets on the LVGL thread. See docs/ARCHITECTURE.md.
 */
#ifndef UI_H
#define UI_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"
#include "nav_packets.h"

/* Firmware version — reported in DeviceStatus (BLE_PROTOCOL.md §7). */
#define NAVC_FW_VERSION "1.0.0"
#define NAVC_FW_MAJOR 1
#define NAVC_FW_MINOR 0
#define NAVC_FW_PATCH 0

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------- palette (see also ui.cpp) --------------------- */

lv_color_t navc_theme_arrow_color(void);
lv_color_t navc_theme_arrow_secondary_color(void);

/* ------------------------- BLE -> UI events ------------------------------- */

typedef enum {
    NAVC_EVT_CONNECT = 1,     /* e.connected */
    NAVC_EVT_DISCONNECT,
    NAVC_EVT_TURN,            /* e.turn     */
    NAVC_EVT_STATUS,           /* e.status   */
    NAVC_EVT_ROUTE,            /* e.route    */
    NAVC_EVT_CALL,             /* e.call     */
    NAVC_EVT_MEDIA_INFO,       /* e.media    */
    NAVC_EVT_MEDIA_POS,        /* e.media_pos */
    NAVC_EVT_CMD,              /* e.cmd      */
    NAVC_EVT_DEBUG,            /* e.debug[]  */
} navc_evt_kind_t;

typedef struct {
    uint8_t kind;              /* navc_evt_kind_t */
    union {
        bool connected;
        navc_turn_t turn;
        navc_status_t status;
        navc_route_t route;
        navc_call_t call;
        navc_media_t media;
        navc_media_pos_t media_pos;
        navc_cmd_t cmd;
        struct {
            uint8_t len;
            char text[56];
        } debug;
    } e;
} navc_evt_t;

/* Thread-safe; drops the event when the queue is full (nav data is
 * superseded by the next packet anyway). Returns false when dropped. */
bool navc_ui_push_event(const navc_evt_t *evt);

/* ------------------------- lifecycle -------------------------------------- */

void navc_ui_init(void);   /* build theme + screens, show boot screen  */
void navc_ui_tick(void);   /* drain events, run LVGL timers            */

/* ------------------------- state (for DeviceStatus, §7) ------------------- */

uint8_t navc_ui_current_screen(void);   /* NAVC_SCREEN_*      */
bool navc_ui_nav_active(void);
bool navc_ui_call_active(void);
bool navc_ui_media_active(void);
bool navc_ui_snoozed(void);

/* ------------------------- commands from the app (§10.1) ------------------ */

void navc_ui_apply_units(uint8_t imperial);   /* 0 = metric           */
void navc_ui_apply_clock24(uint8_t on);
void navc_ui_apply_time(uint32_t epoch_s);    /* seconds since 1970   */
void navc_ui_show_screen(uint8_t screen);     /* manual override     */
void navc_ui_snooze(uint8_t minutes);         /* 0 = unsnooze        */

/* Shared formatting helpers (ui.cpp, used by the screens). */
void navc_fmt_distance(uint32_t distance_cm, char *buf, size_t cap);
void navc_fmt_duration(uint16_t seconds, char *buf, size_t cap);
void navc_fmt_clock(uint32_t epoch_s, bool h24, char *buf, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* UI_H */
