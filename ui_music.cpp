/*
 * ui_music.cpp — media control screen: track info, progress bar, transport
 * and volume buttons. Every button sends CMD_FROM_DEVICE/MEDIA_CMD (§10.2);
 * the phone dispatches it to the active MediaSession (Android only).
 *
 * MEDIA_POS ticks (1 Hz while playing) keep the bar honest; a local 1 s
 * timer advances it between ticks so it never looks frozen.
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

static lv_obj_t *s_lbl_title, *s_lbl_artist, *s_lbl_pos, *s_lbl_dur;
static lv_obj_t *s_bar, *s_btn_play, *s_btn_next, *s_btn_prev;
static lv_obj_t *s_btn_vol_up, *s_btn_vol_dn;
static bool s_playing = false;
static uint16_t s_pos_s = 0, s_dur_s = 0;

static void fmt_mmss(uint16_t s, char *buf, size_t cap)
{
    snprintf(buf, cap, "%d:%02d", s / 60, s % 60);
}

static void refresh_time_labels(void)
{
    char p[12], d[12];
    fmt_mmss(s_pos_s, p, sizeof(p));
    fmt_mmss(s_dur_s, d, sizeof(d));
    lv_label_set_text(s_lbl_pos, p);
    lv_label_set_text(s_lbl_dur, d);
    lv_bar_set_range(s_bar, 0, s_dur_s > 0 ? s_dur_s : 1);
    lv_bar_set_value(s_bar, s_pos_s, LV_ANIM_OFF);
}

static void pos_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (!s_playing || s_dur_s == 0) {
        return;
    }
    if (s_pos_s < s_dur_s) {
        s_pos_s++;
    }
    char p[12];
    fmt_mmss(s_pos_s, p, sizeof(p));
    lv_label_set_text(s_lbl_pos, p);
    lv_bar_set_value(s_bar, s_pos_s, LV_ANIM_OFF);
}

static void media_btn_cb(lv_event_t *e)
{
    uint8_t btn = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    navc_ble_send_media_cmd(btn);
    /* optimistic local feedback */
    if (btn == NAVC_BTN_PLAYPAUSE) {
        s_playing = !s_playing;
        lv_label_set_text(lv_obj_get_child(s_btn_play, 0),
                          s_playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    }
}

static void make_icon_btn(lv_obj_t *parent, const char *sym, uint8_t btn_id,
                          const void *user_data_unused)
{
    (void)user_data_unused;
    lv_obj_t *b = lv_btn_create(parent);
    lv_obj_set_size(b, 64, 64);
    lv_obj_set_style_radius(b, 18, 0);
    lv_obj_set_style_bg_color(b, COL_PANEL, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_add_event_cb(b, media_btn_cb, LV_EVENT_CLICKED,
                        (void *)(uintptr_t)btn_id);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, sym);
    lv_obj_set_style_text_color(l, COL_TEXT, 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
    lv_obj_center(l);
    if (btn_id == NAVC_BTN_PREV)      s_btn_prev    = b;
    else if (btn_id == NAVC_BTN_NEXT) s_btn_next    = b;
    else if (btn_id == NAVC_BTN_PLAYPAUSE) s_btn_play = b;
    else if (btn_id == NAVC_BTN_VOL_UP)   s_btn_vol_up = b;
    else if (btn_id == NAVC_BTN_VOL_DOWN) s_btn_vol_dn = b;
}

void navc_music_screen_create(lv_obj_t *scr)
{
    lv_obj_set_style_bg_color(scr, COL_BG, 0);

    s_lbl_title = lv_label_create(scr);
    lv_label_set_text(s_lbl_title, "No media");
    lv_obj_set_style_text_color(s_lbl_title, COL_TEXT, 0);
    lv_obj_set_style_text_font(s_lbl_title, &lv_font_montserrat_28, 0);
    lv_obj_set_width(s_lbl_title, 300);
    lv_label_set_long_mode(s_lbl_title, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(s_lbl_title, LV_ALIGN_TOP_LEFT, 10, 14);

    s_lbl_artist = lv_label_create(scr);
    lv_label_set_text(s_lbl_artist, "—");
    lv_obj_set_style_text_color(s_lbl_artist, COL_MUTED, 0);
    lv_obj_set_style_text_font(s_lbl_artist, &lv_font_montserrat_20, 0);
    lv_obj_set_width(s_lbl_artist, 300);
    lv_label_set_long_mode(s_lbl_artist, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(s_lbl_artist, LV_ALIGN_TOP_LEFT, 10, 52);

    /* progress */
    s_bar = lv_bar_create(scr);
    lv_obj_set_size(s_bar, 280, 10);
    lv_obj_align(s_bar, LV_ALIGN_TOP_MID, 0, 108);
    lv_obj_set_style_bg_color(s_bar, COL_PANEL, 0);
    lv_obj_set_style_bg_opa(s_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_bar, COL_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_bar_set_range(s_bar, 0, 1);

    s_lbl_pos = lv_label_create(scr);
    lv_obj_set_style_text_color(s_lbl_pos, COL_MUTED, 0);
    lv_obj_set_style_text_font(s_lbl_pos, &lv_font_montserrat_14, 0);
    lv_obj_align(s_lbl_pos, LV_ALIGN_TOP_LEFT, 20, 124);
    lv_label_set_text(s_lbl_pos, "0:00");

    s_lbl_dur = lv_label_create(scr);
    lv_obj_set_style_text_color(s_lbl_dur, COL_MUTED, 0);
    lv_obj_set_style_text_font(s_lbl_dur, &lv_font_montserrat_14, 0);
    lv_obj_align(s_lbl_dur, LV_ALIGN_TOP_RIGHT, -20, 124);
    lv_label_set_text(s_lbl_dur, "0:00");

    /* transport */
    make_icon_btn(scr, LV_SYMBOL_PREV, NAVC_BTN_PREV, NULL);
    lv_obj_align(s_btn_prev, LV_ALIGN_BOTTOM_LEFT, 24, -28);
    make_icon_btn(scr, LV_SYMBOL_PLAY, NAVC_BTN_PLAYPAUSE, NULL);
    lv_obj_align(s_btn_play, LV_ALIGN_BOTTOM_MID, 0, -28);
    make_icon_btn(scr, LV_SYMBOL_NEXT, NAVC_BTN_NEXT, NULL);
    lv_obj_align(s_btn_next, LV_ALIGN_BOTTOM_RIGHT, -24, -28);

    /* volume */
    make_icon_btn(scr, LV_SYMBOL_VOLUME_MID " -", NAVC_BTN_VOL_DOWN, NULL);
    lv_obj_set_size(s_btn_vol_dn, 76, 46);
    lv_obj_align(s_btn_vol_dn, LV_ALIGN_BOTTOM_LEFT, 16, 76);
    make_icon_btn(scr, LV_SYMBOL_VOLUME_MAX " +", NAVC_BTN_VOL_UP, NULL);
    lv_obj_set_size(s_btn_vol_up, 76, 46);
    lv_obj_align(s_btn_vol_up, LV_ALIGN_BOTTOM_RIGHT, -16, 76);

    lv_timer_create(pos_timer_cb, 1000, NULL);
}

void navc_music_on_media(const navc_media_t *m)
{
    s_playing = (m->state == NAVC_MEDIA_PLAYING);
    s_dur_s = m->duration_s;
    s_pos_s = m->position_s;

    lv_label_set_text(s_lbl_title, m->title[0] ? m->title : "No media");
    lv_label_set_text(s_lbl_artist, m->artist[0] ? m->artist : "—");
    lv_label_set_text(lv_obj_get_child(s_btn_play, 0),
                      s_playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    refresh_time_labels();
}

void navc_music_on_pos(const navc_media_pos_t *p)
{
    s_pos_s = p->position_s;
    if (p->duration_s != 0) {
        s_dur_s = p->duration_s;
    }
    refresh_time_labels();
}
