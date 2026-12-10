/**
 * @file lv_conf.h
 * Configuration file for LVGL 8.3.x — ESP32-S3 Nav Companion
 *
 * Loaded via platformio.ini build flag: -DLV_CONF_INCLUDE_SIMPLE
 * (LVGL looks for a plain "lv_conf.h" on the include path; this file
 * lives in firmware/include/).
 *
 * Macros not defined here fall back to the defaults of lv_conf_template.h
 * (release/8.3). Only deviations from stock are commented.
 */

#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

/*====================
   COLOR SETTINGS
 *====================*/

/*Color depth: 16 = RGB565 (native for ILI9341 + lv_color_t is 2 bytes,
 * which the arrow canvas buffers rely on).*/
#define LV_COLOR_DEPTH 16

/*Swap the 2 bytes of RGB565. 0: byte order handled in the flush callback
 * (TFT_eSPI pushColors(..., true)); keep 0 here.*/
#define LV_COLOR_16_SWAP 0

/*Enable transparent screen (drawing over a different layer). Not needed.*/
#define LV_COLOR_SCREEN_TRANSP 0

/*Chroma key (index 0 pixels) — not used, keep stock behavior.*/
#define LV_INDEXED_CHROMA 0

/*Adjust the chroma key: unused with LV_COLOR_SCREEN_TRANSP 0.*/

/*===================
   MEMORY SETTINGS
 *===================*/

/*Use the Arduino heap (malloc/free) instead of LVGL's static pool. The S3
 *has 512 KB SRAM; a big static pool would compete with the arrow canvas
 *buffers (~58 KB, see ui_nav.cpp).*/
#define LV_MEM_CUSTOM 1
#define LV_MEM_CUSTOM_INCLUDE <stdlib.h>

/*With LV_MEM_CUSTOM==1 the built-in pool size settings below are ignored
 *and kept at template defaults.*/

/*====================
   HAL SETTINGS
 *====================*/

/*Default refresh period in ms; 20 ms keeps scroll/touch latency low while
 *SPI flushes of a 320x240 panel are cheap (~4 ms full frame at 40 MHz).*/
#define LV_DISP_DEF_REFR_PERIOD 20

/*Input device read period in ms (touch).*/
#define LV_INDEV_DEF_READ_PERIOD 20

/*Use Arduino millis() as the tick source — no lv_tick_inc() calls needed
 *in the sketch loop.*/
#define LV_TICK_CUSTOM 1
#define LV_TICK_CUSTOM_INCLUDE "Arduino.h"
#define LV_TICK_CUSTOM_SYS_TIME_EXPR (millis())

/*=======================
 * FEATURE CONFIGURATION
 *=======================*/

/*Log module: off in production (frees flash; the BLE-side diagnostics use
 *their own counters).*/
#define LV_USE_LOG 0

/*Show CPU usage and FPS count in the corner: debug aid only.*/
#define LV_USE_PERF_MONITOR 0

/*Show used LVGL memory in the corner: debug aid only (and only effective
 *when LV_MEM_CUSTOM==0).*/
#define LV_USE_MEM_MONITOR 0

/*====================
   FEATURE SETTINGS
 *====================*/

/*1: make the pointer pressed state "sticky" — irrelevant for our touch UI.*/

/*Default animation durations (ms) for screen-change fades and the call
 *pulse animation.*/
#define LV_ANIM_DEF_DURATION 250
#define LV_INDEV_DEF_DRAG_THROW 20

/*==================
 *  FONT USAGE
 *==================*/

/*Montserrat sizes compiled in. Each adds ~3-10 KB of flash:
 *  14 default UI text, 16 status bar, 20 secondary labels,
 *  28 street/caller names, 36 media title, 48 turn distance / clock. */
#define LV_FONT_MONTSERRAT_8  0
#define LV_FONT_MONTSERRAT_10 0
#define LV_FONT_MONTSERRAT_12 0
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_18 0
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_22 0
#define LV_FONT_MONTSERRAT_24 0
#define LV_FONT_MONTSERRAT_26 0
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_30 0
#define LV_FONT_MONTSERRAT_32 0
#define LV_FONT_MONTSERRAT_34 0
#define LV_FONT_MONTSERRAT_36 1
#define LV_FONT_MONTSERRAT_38 0
#define LV_FONT_MONTSERRAT_40 0
#define LV_FONT_MONTSERRAT_42 0
#define LV_FONT_MONTSERRAT_44 0
#define LV_FONT_MONTSERRAT_46 0
#define LV_FONT_MONTSERRAT_48 1

/*Default font: 14 px Montserrat (used by the theme and any widget without
 *an explicit font).*/
#define LV_FONT_DEFAULT &lv_font_montserrat_14

/*===================
 *  THEME SETTINGS
 *===================*/

/*The default theme, forced dark — the UI palette is layered on top of it
 *in ui.cpp (navc_ui_theme_apply).*/
#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 1

#define LV_USE_THEME_BASIC 1
#define LV_USE_THEME_MONO  0

/*================
 *  LAYOUTS
 *===============*/

/*Flex layout is the workhorse of every screen in this project.*/
#define LV_USE_FLEX 1
#define LV_USE_GRID 0

/*====================
 *  WIDGETS USAGE
 *====================*/

/* All core widgets stay enabled (LVGL's extra widgets like the keyboard
 * have #error guards that fire when their dependencies are switched off —
 * see lv_conf_internal.h defaults). Flash headroom is plentiful with the
 * huge_app partition, so nothing is gained by pruning them. */
#define LV_USE_ARC       1
#define LV_USE_BAR       1   /* music progress */
#define LV_USE_BTN       1   /* media + call buttons */
#define LV_USE_BTNMATRIX 1
#define LV_USE_CANVAS    1   /* arrow rendering (arrows.c) */
#define LV_USE_CHART     1
#define LV_USE_CHECKBOX  1
#define LV_USE_DROPDOWN  1
#define LV_USE_IMG       1
#define LV_USE_LABEL     1
#define LV_USE_LINE      1
#define LV_USE_ROLLER    1
#define LV_USE_SLIDER    1
#define LV_USE_SWITCH    1
#define LV_USE_TEXTAREA  1
#define LV_USE_TABLE     1
#define LV_USE_ANIMIMG   1

/*==================
 *  EXTRA COMPONENTS
 *==================*/

/*LV_USE_MSGBOX, LV_USE_SPINBOX, ... stay at template defaults (0/1 per
 *template) — none of them are used by this firmware.*/

/*Building examples/demos: off (saves flash, faster compiles).*/
#define LV_BUILD_EXAMPLES 0

#endif /*LV_CONF_H*/
