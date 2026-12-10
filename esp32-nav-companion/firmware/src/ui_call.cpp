/*
 * ui_call.cpp — caller ID screen.
 *
 * RINGING: pulsing "Incoming call" + caller name/number + Answer/Decline.
 * ACTIVE:  "Ongoing call" + caller + End call.
 * IDLE:    cleared by the screen manager; this screen just resets itself.
 *
 * Answer/Decline send CMD_FROM_DEVICE/CALL_CTRL (§10.2); the phone executes
 * them through TelecomManager (Android; requires the ANSWER_PHONE_CALLS
 * runtime permission — see app/…/MainActivity.kt).
 */
#include "ui.h"

#include <stdio.h>

#include <lvgl.h>

#include "companion_ble.h"

#define COL_BG      lv_color_hex(0x0B0F14)
#define COL_PANEL   lv_color_hex(0x131A22)
#define COL_ACCENT  lv_color_hex(0x57E3B4)
#define COL_TEXT    lv_color_hex(0xE8EEF4)
#define COL_MUTED   lv_color_hex(0x8CA0B4)
#define COL_RED     lv_color_hex(0xEF4444)

static lv_obj_t *s_lbl_state, *s_lbl_name, *s_lbl_number;
static lv_obj_t *s_btn_answer, *s_btn_decline, *s_root;
static bool s_pulse_on;
static uint8_t s_last_state = NAVC_CALL_IDLE;

static void pulse_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (s_lbl_state == NULL) {
        return;
    }
    if (s_last_state != NAVC_CALL_RINGING) {
        lv_obj_set_style_text_color(s_lbl_state, COL_ACCENT, 0);
        return;
    }
    s_pulse_on = !s_pulse_on;
    lv_obj_set_style_text_color(s_lbl_state,
                                 s_pulse_on ? COL_ACCENT : COL_MUTED, 0);
}

static void answer_cb(lv_event_t *e)
{
    (void)e;
    navc_ble_send_call_ctrl(NAVC_CALL_ACTION_ANSWER);
}

static void decline_cb(lv_event_t *e)
{
    (void)e;
    navc_ble_send_call_ctrl(NAVC_CALL_ACTION_DECLINE);
}

static void make_btn(lv_obj_t *parent, lv_obj_t **out, const char *sym,
                     const char *txt, lv_color_t col, lv_event_cb_t cb,
                     lv_align_t align, int32_t x_off)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_size(btn, 150, 54);
    lv_obj_align(btn, align, x_off, 0);
    lv_obj_set_style_bg_color(btn, col, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_radius(btn, 12, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl = lv_label_create(btn);
    char buf[48];
    snprintf(buf, sizeof(buf), "%s %s", sym, txt);
    lv_label_set_text(lbl, buf);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0x0B0F14), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
    lv_obj_center(lbl);
    *out = btn;
}

void navc_call_screen_create(lv_obj_t *scr)
{
    s_root = scr;
    lv_obj_set_style_bg_color(s_root, COL_BG, 0);

    s_lbl_state = lv_label_create(scr);
    lv_label_set_text(s_lbl_state, LV_SYMBOL_CALL "  incoming call");
    lv_obj_set_style_text_font(s_lbl_state, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(s_lbl_state, COL_ACCENT, 0);
    lv_obj_align(s_lbl_state, LV_ALIGN_TOP_MID, 0, 18);

    s_lbl_name = lv_label_create(scr);
    lv_label_set_text(s_lbl_name, "Unknown caller");
    lv_obj_set_style_text_font(s_lbl_name, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(s_lbl_name, COL_TEXT, 0);
    lv_obj_set_width(s_lbl_name, 300);
    lv_label_set_long_mode(s_lbl_name, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(s_lbl_name, LV_ALIGN_TOP_MID, 0, 78);

    s_lbl_number = lv_label_create(scr);
    lv_label_set_text(s_lbl_number, "");
    lv_obj_set_style_text_font(s_lbl_number, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(s_lbl_number, COL_MUTED, 0);
    lv_obj_align(s_lbl_number, LV_ALIGN_TOP_MID, 0, 116);

    /* buttons: Answer (left, accent) / Decline (right, red) */
    make_btn(scr, &s_btn_answer, LV_SYMBOL_OK, "Answer", COL_ACCENT,
             answer_cb, LV_ALIGN_BOTTOM_LEFT, 10);
    make_btn(scr, &s_btn_decline, LV_SYMBOL_CLOSE, "Decline", COL_RED,
             decline_cb, LV_ALIGN_BOTTOM_RIGHT, -10);

    lv_timer_create(pulse_timer_cb, 450, NULL);
}

void navc_call_on_call(const navc_call_t *c)
{
    s_last_state = c->state;
    if (c->name[0] != '\0') {
        lv_label_set_text(s_lbl_name, c->name);
    } else {
        lv_label_set_text(s_lbl_name, "Unknown caller");
    }
    lv_label_set_text(s_lbl_number, c->number);

    if (c->state == NAVC_CALL_RINGING) {
        lv_label_set_text(s_lbl_state, LV_SYMBOL_CALL "  incoming call");
        /* Answer + Decline */
        lv_obj_t *decline_lbl = lv_obj_get_child(s_btn_decline, 0);
        lv_label_set_text(decline_lbl, LV_SYMBOL_CLOSE " Decline");
        lv_obj_clear_flag(s_btn_answer, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_btn_decline, LV_OBJ_FLAG_HIDDEN);
    } else if (c->state == NAVC_CALL_ACTIVE) {
        lv_label_set_text(s_lbl_state, LV_SYMBOL_CALL "  ongoing call");
        lv_obj_add_flag(s_btn_answer, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_btn_decline, LV_OBJ_FLAG_HIDDEN);
        lv_obj_t *decline_lbl = lv_obj_get_child(s_btn_decline, 0);
        lv_label_set_text(decline_lbl, LV_SYMBOL_CLOSE " End");
    } else {
        /* IDLE: reset for next time */
        lv_label_set_text(s_lbl_state, LV_SYMBOL_CALL "  incoming call");
        lv_obj_clear_flag(s_btn_answer, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_btn_decline, LV_OBJ_FLAG_HIDDEN);
        lv_obj_t *decline_lbl = lv_obj_get_child(s_btn_decline, 0);
        lv_label_set_text(decline_lbl, LV_SYMBOL_CLOSE " Decline");
    }
}
