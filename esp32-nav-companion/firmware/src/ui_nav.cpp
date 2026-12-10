/*
 * ui_nav.cpp — navigation screen: big arrow canvas, distance countdown,
 * street to turn onto, "then" preview and a bottom metrics bar.
 *
 * Layout (320x240):
 *   ┌──────────────────────────────────────────────┐
 *   │ destination header (14, muted)               │ 28 px
 *   │ ┌──────────┐  250 m  (48, accent)             │
 *   │ │          │  onto Main Street (20)          │ canvas
 *   │ │  arrow   │  THEN ┌────┐  ← next arrow (48)  │ 176 px
 *   │ │ 160x160  │       └────┘                     │
 *   ├──────────────────────────────────────────────┤
 *   │ ETA dest · speed · arrival        (16/14)     │ 36 px
 *   └──────────────────────────────────────────────┘
 */
#include "ui.h"

#include <Arduino.h>
#include <stdio.h>

#include <lvgl.h>

#include "arrows.h"

/* short human label for a turn type (roundabout uses the exit number) */
static void turn_label(uint8_t type, uint8_t mod, char *buf, size_t cap)
{
    switch (type) {
    case NAVC_TURN_CONTINUE:      snprintf(buf, cap, "continue");     break;
    case NAVC_TURN_SLIGHT_LEFT:   snprintf(buf, cap, "slight left");   break;
    case NAVC_TURN_LEFT:          snprintf(buf, cap, "left");          break;
    case NAVC_TURN_SHARP_LEFT:    snprintf(buf, cap, "sharp left");     break;
    case NAVC_TURN_SLIGHT_RIGHT:  snprintf(buf, cap, "slight right");  break;
    case NAVC_TURN_RIGHT:         snprintf(buf, cap, "right");         break;
    case NAVC_TURN_SHARP_RIGHT:   snprintf(buf, cap, "sharp right");   break;
    case NAVC_TURN_UTURN_LEFT:
    case NAVC_TURN_UTURN_RIGHT:   snprintf(buf, cap, "u-turn");         break;
    case NAVC_TURN_FORK_LEFT:     snprintf(buf, cap, "fork left");     break;
    case NAVC_TURN_FORK_RIGHT:    snprintf(buf, cap, "fork right");    break;
    case NAVC_TURN_MERGE_LEFT:    snprintf(buf, cap, "merge left");    break;
    case NAVC_TURN_MERGE_RIGHT:   snprintf(buf, cap, "merge right");   break;
    case NAVC_TURN_RAMP_LEFT:     snprintf(buf, cap, "ramp left");     break;
    case NAVC_TURN_RAMP_RIGHT:    snprintf(buf, cap, "ramp right");    break;
    case NAVC_TURN_ROUNDABOUT:
        if (mod > 0) {
            snprintf(buf, cap, "exit %d", mod);
        } else {
            snprintf(buf, cap, "roundabout");
        }
        break;
    case NAVC_TURN_ARRIVE:        snprintf(buf, cap, "arrive");        break;
    case NAVC_TURN_DEPART:        snprintf(buf, cap, "depart");        break;
    default:                      snprintf(buf, cap, "continue");     break;
    }
}

/* palette (mirrors ui.cpp) */
#define COL_BG      lv_color_hex(0x0B0F14)
#define COL_PANEL   lv_color_hex(0x131A22)
#define COL_ACCENT  lv_color_hex(0x57E3B4)
#define COL_TEXT    lv_color_hex(0xE8EEF4)
#define COL_MUTED   lv_color_hex(0x8CA0B4)

#define ARROW_CANVAS 152
#define NEXT_CANVAS  48

/* canvas buffers: TRUE_COLOR RGB565 */
static lv_color_t s_arrow_buf[ARROW_CANVAS * ARROW_CANVAS];
static lv_color_t s_next_buf[NEXT_CANVAS * NEXT_CANVAS];

static lv_obj_t *s_canvas, *s_next_canvas;
static lv_obj_t *s_lbl_dist, *s_lbl_street, *s_lbl_next, *s_lbl_header;
static lv_obj_t *s_lbl_eta, *s_lbl_speed, *s_lbl_arrive;
static lv_obj_t *s_root;            /* screen object for the final border */

/* latest NAV_TURN data + local countdown state */
static navc_turn_t s_turn;
static bool s_have_turn = false;
static char s_last_route_header[48] = "";

/* route summary from NAV_ROUTE / NAV_STATUS */
static void set_header(const char *txt)
{
    snprintf(s_last_route_header, sizeof(s_last_route_header), "%s", txt);
    lv_label_set_text(s_lbl_header, txt);
}

static void redraw_arrow(lv_obj_t *canvas, lv_color_t *buf, lv_coord_t size,
                         uint8_t turn_type)
{
    lv_canvas_set_buffer(canvas, buf, size, size, LV_IMG_CF_TRUE_COLOR);
    lv_canvas_fill_bg(canvas, COL_BG, LV_OPA_COVER);
    navc_arrow_draw(canvas, turn_type, size);
}

/* every 500 ms: roll the distance/ETA countdown using the last speed so the
 * number visibly counts down between packets */
static void countdown_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (!s_have_turn) {
        return;
    }
    static uint32_t last_ms = 0;
    uint32_t now = millis();
    if (last_ms == 0) {
        last_ms = now;
        return;
    }
    uint32_t dt = now - last_ms;
    last_ms = now;

    /* cm/s = speed_kmh_x10 * 100000 / 3600 / 10 = speed_kmh_x10 / 0.36... */
    uint32_t cm_per_s = ((uint32_t)s_turn.speed_kmh_x10 * 100000u) / 36000u;
    if (s_turn.distance_cm > cm_per_s * dt / 1000u) {
        s_turn.distance_cm -= cm_per_s * dt / 1000u;
    } else {
        s_turn.distance_cm = 0;
    }
    if (s_turn.eta_to_turn_s > 0) {
        uint16_t dsec = (uint16_t)(dt / 1000u);
        s_turn.eta_to_turn_s = s_turn.eta_to_turn_s > dsec
            ? (uint16_t)(s_turn.eta_to_turn_s - dsec) : 0;
    }

    char buf[24];
    navc_fmt_distance(s_turn.distance_cm, buf, sizeof(buf));
    lv_label_set_text(s_lbl_dist, buf);

    bool dim = navc_ui_snoozed();
    lv_obj_set_style_text_opa(s_lbl_dist, dim ? LV_OPA_40 : LV_OPA_COVER, 0);
    lv_obj_set_style_img_opa(s_canvas, dim ? LV_OPA_40 : LV_OPA_COVER, 0);
}

void navc_nav_screen_create(lv_obj_t *scr)
{
    s_root = scr;

    /* header strip */
    s_lbl_header = lv_label_create(scr);
    lv_label_set_text(s_lbl_header, "no route");
    lv_obj_set_style_text_color(s_lbl_header, COL_MUTED, 0);
    lv_obj_set_style_text_font(s_lbl_header, &lv_font_montserrat_14, 0);
    lv_obj_set_width(s_lbl_header, 300);
    lv_label_set_long_mode(s_lbl_header, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(s_lbl_header, LV_ALIGN_TOP_LEFT, 10, 6);

    /* big arrow canvas, vertically centered in the main band */
    s_canvas = lv_canvas_create(scr);
    lv_obj_align(s_canvas, LV_ALIGN_TOP_LEFT, 6, 30);

    /* distance */
    s_lbl_dist = lv_label_create(scr);
    lv_label_set_text(s_lbl_dist, "—");
    lv_obj_set_style_text_color(s_lbl_dist, COL_ACCENT, 0);
    lv_obj_set_style_text_font(s_lbl_dist, &lv_font_montserrat_48, 0);
    lv_obj_align(s_lbl_dist, LV_ALIGN_TOP_RIGHT, -10, 26);

    /* street name */
    s_lbl_street = lv_label_create(scr);
    lv_label_set_text(s_lbl_street, "waiting for route…");
    lv_obj_set_style_text_color(s_lbl_street, COL_TEXT, 0);
    lv_obj_set_style_text_font(s_lbl_street, &lv_font_montserrat_20, 0);
    lv_obj_set_width(s_lbl_street, 150);
    lv_label_set_long_mode(s_lbl_street, LV_LABEL_LONG_WRAP);
    lv_obj_align(s_lbl_street, LV_ALIGN_TOP_RIGHT, -10, 84);

    /* "then" preview */
    s_lbl_next = lv_label_create(scr);
    lv_label_set_text(s_lbl_next, "");
    lv_obj_set_style_text_color(s_lbl_next, COL_MUTED, 0);
    lv_obj_set_style_text_font(s_lbl_next, &lv_font_montserrat_14, 0);
    lv_obj_align(s_lbl_next, LV_ALIGN_TOP_RIGHT, -10, 148);

    s_next_canvas = lv_canvas_create(scr);
    lv_obj_align(s_next_canvas, LV_ALIGN_TOP_RIGHT, -66, 148);
    redraw_arrow(s_next_canvas, s_next_buf, NEXT_CANVAS, NAVC_TURN_CONTINUE);

    /* bottom metrics bar */
    lv_obj_t *bar = lv_obj_create(scr);
    lv_obj_set_size(bar, 320, 38);
    lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(bar, COL_PANEL, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    s_lbl_eta = lv_label_create(bar);
    lv_obj_set_style_text_color(s_lbl_eta, COL_TEXT, 0);
    lv_obj_set_style_text_font(s_lbl_eta, &lv_font_montserrat_16, 0);
    lv_obj_align(s_lbl_eta, LV_ALIGN_LEFT_MID, 14, 0);
    lv_label_set_text(s_lbl_eta, "—");

    s_lbl_speed = lv_label_create(bar);
    lv_obj_set_style_text_color(s_lbl_speed, COL_MUTED, 0);
    lv_obj_set_style_text_font(s_lbl_speed, &lv_font_montserrat_16, 0);
    lv_obj_align(s_lbl_speed, LV_ALIGN_CENTER, 0, 0);
    lv_label_set_text(s_lbl_speed, "");

    s_lbl_arrive = lv_label_create(bar);
    lv_obj_set_style_text_color(s_lbl_arrive, COL_TEXT, 0);
    lv_obj_set_style_text_font(s_lbl_arrive, &lv_font_montserrat_16, 0);
    lv_obj_align(s_lbl_arrive, LV_ALIGN_RIGHT_MID, -14, 0);
    lv_label_set_text(s_lbl_arrive, "—");

    lv_timer_create(countdown_timer_cb, 500, NULL);
}

void navc_nav_on_turn(const navc_turn_t *t)
{
    s_turn = *t;
    s_have_turn = true;

    redraw_arrow(s_canvas, s_arrow_buf, ARROW_CANVAS, t->turn_type);

    char buf[24];
    navc_fmt_distance(t->distance_cm, buf, sizeof(buf));
    lv_label_set_text(s_lbl_dist, buf);

    if (t->street[0] != '\0') {
        char street[64];
        snprintf(street, sizeof(street), "onto %s", t->street);
        lv_label_set_text(s_lbl_street, street);
    } else if (t->turn_type == NAVC_TURN_ARRIVE) {
        lv_label_set_text(s_lbl_street, "arriving at destination");
    } else {
        lv_label_set_text(s_lbl_street, "continue ahead");
    }

    if (t->has_next) {
        char then[40];
        char nm[20];
        turn_label(t->next_type, t->next_modifier, nm, sizeof(nm));
        snprintf(then, sizeof(then), "then %s", nm);
        lv_label_set_text(s_lbl_next, then);
        redraw_arrow(s_next_canvas, s_next_buf, NEXT_CANVAS, t->next_type);
        lv_obj_clear_flag(s_next_canvas, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_label_set_text(s_lbl_next, "");
        lv_obj_add_flag(s_next_canvas, LV_OBJ_FLAG_HIDDEN);
    }

    /* bottom bar */
    if (t->flags & NAVC_TURN_F_ETA_DEST) {
        snprintf(buf, sizeof(buf), "%d min", t->eta_dest_min);
        lv_label_set_text(s_lbl_eta, buf);
    } else {
        lv_label_set_text(s_lbl_eta, "—");
    }
    if (t->speed_kmh_x10 > 0) {
        snprintf(buf, sizeof(buf), "%d.%d km/h",
                 t->speed_kmh_x10 / 10, t->speed_kmh_x10 % 10);
        lv_label_set_text(s_lbl_speed, buf);
    } else {
        lv_label_set_text(s_lbl_speed, "");
    }

    /* final approach emphasis */
    lv_obj_set_style_border_color(s_root, COL_ACCENT, 0);
    lv_obj_set_style_border_width(s_root,
        (t->flags & NAVC_TURN_F_FINAL) ? 4 : 0, 0);
}

void navc_nav_on_status(const navc_status_t *s)
{
    if (s->state == NAVC_NAV_STOPPED) {
        s_have_turn = false;
        lv_label_set_text(s_lbl_dist, "—");
        lv_label_set_text(s_lbl_street, "navigation stopped");
        lv_obj_set_style_border_width(s_root, 0, 0);
        if (s->msg[0] != '\0') {
            set_header(s->msg);
        }
    } else if (s->msg[0] != '\0') {
        set_header(s->msg);
    }
}

void navc_nav_on_route(const navc_route_t *r)
{
    char buf[56];
    uint32_t km = r->total_distance_cm / 100000u;
    snprintf(buf, sizeof(buf), "%s %s - %lu km - %d min",
             LV_SYMBOL_RIGHT, r->destination,
             (unsigned long)km, r->total_time_min);
    set_header(buf);
}
