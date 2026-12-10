/*
 * arrows.c — draws a turn arrow onto an LVGL canvas.
 *
 * Everything here mirrors tools/arrow_preview.py (the PIL reference renderer)
 * so the PNG in docs/images/turn_arrows.png is exactly what shows on device:
 *
 *   body width       = 8.5% of the drawing square  (BODY_W)
 *   secondary width  = 5.2%                        (SEC_W)
 *   head length      = 17%                         (HEAD_L)
 *   head barb flare  = ±24° from the travel direction
 *   head tip         = 45% of head length beyond the last polyline point
 */
#include "arrows.h"

#include <math.h>

#include "ui.h"   /* navc_theme_arrow_color() / navc_theme_arrow_secondary_color() */

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define BODY_W_PCT  85   /* body stroke width, per-mille of size  /10  (8.5%) */
#define SEC_W_PCT   52   /* secondary stroke width                  (5.2%) */
#define HEAD_L_PCT  170  /* arrowhead length                       (17.0%) */
#define BARB_DEG    24.0f
#define TIP_FACTOR  45   /* head tip extends 45% of head length     (4.5%) */

/* Static scratch for canvas points; sizes are bounded by NAVC_ARROW_MAX_PTS. */
static lv_point_t s_pts[NAVC_ARROW_MAX_PTS];

static inline lv_coord_t sx(const navc_pt_t *p, lv_coord_t size)
{
    return (lv_coord_t)((uint32_t)p->x * (uint32_t)size / 1000u);
}

static inline lv_coord_t sy(const navc_pt_t *p, lv_coord_t size)
{
    /* geometry is Y-up, canvas is Y-down */
    return (lv_coord_t)(size - (uint32_t)p->y * (uint32_t)size / 1000u);
}

static void draw_stroke(lv_obj_t *canvas, const navc_pt_t *geo, uint16_t n,
                        lv_coord_t size, lv_color_t color, lv_opa_t opa,
                        lv_coord_t width)
{
    if (n < 2) {
        return;
    }
    for (uint16_t i = 0; i < n; i++) {
        s_pts[i].x = sx(&geo[i], size);
        s_pts[i].y = sy(&geo[i], size);
    }
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = color;
    dsc.width = width;
    dsc.opa = opa;
    dsc.round_start = 1;
    dsc.round_end = 1;
    lv_canvas_draw_line(canvas, s_pts, n, &dsc);
}

static void draw_head(lv_obj_t *canvas, const navc_pt_t *geo, uint16_t n,
                      lv_coord_t size, lv_color_t color)
{
    if (n < 2) {
        return;
    }
    /* auto tangent from the last polyline segment */
    float hx = (float)sx(&geo[n - 1], size);
    float hy = (float)sy(&geo[n - 1], size);
    float dx = hx - (float)sx(&geo[n - 2], size);
    float dy = hy - (float)sy(&geo[n - 2], size);
    float norm = sqrtf(dx * dx + dy * dy);
    if (norm < 1.0f) {
        return;
    }
    float ux = dx / norm;
    float uy = dy / norm;
    float h = (float)HEAD_L_PCT * (float)size / 1000.0f;

    float ang = atan2f(uy, ux);
    float back = ang + (float)M_PI;
    lv_point_t tri[3];
    tri[0].x = (lv_coord_t)(hx + ux * h * 0.45f);
    tri[0].y = (lv_coord_t)(hy + uy * h * 0.45f);
    tri[1].x = (lv_coord_t)(hx + h * cosf(back - BARB_DEG));
    tri[1].y = (lv_coord_t)(hy + h * sinf(back - BARB_DEG));
    tri[2].x = (lv_coord_t)(hx + h * cosf(back + BARB_DEG));
    tri[2].y = (lv_coord_t)(hy + h * sinf(back + BARB_DEG));

    lv_draw_rect_dsc_t fill;
    lv_draw_rect_dsc_init(&fill);
    fill.bg_color = color;
    fill.bg_opa = LV_OPA_COVER;
    fill.border_opa = LV_OPA_TRANSP;
    fill.shadow_opa = LV_OPA_TRANSP;
    fill.radius = 0;
    lv_canvas_draw_polygon(canvas, tri, 3, &fill);
}

void navc_arrow_draw(lv_obj_t *canvas, uint8_t turn_type, lv_coord_t size)
{
    const navc_arrow_geo_t *geo =
        navc_arrow_table[navc_turn_to_geo[turn_type]];

    lv_coord_t body_w = (lv_coord_t)((uint32_t)BODY_W_PCT * (uint32_t)size / 1000u);
    lv_coord_t sec_w  = (lv_coord_t)((uint32_t)SEC_W_PCT * (uint32_t)size / 1000u);

    if (geo->secondary != NULL && geo->n_secondary >= 2) {
        draw_stroke(canvas, geo->secondary, geo->n_secondary, size,
                    navc_theme_arrow_secondary_color(), LV_OPA_70, sec_w);
    }
    draw_stroke(canvas, geo->primary, geo->n_primary, size,
                navc_theme_arrow_color(), LV_OPA_COVER, body_w);
    if (geo->has_head) {
        draw_head(canvas, geo->primary, geo->n_primary, size,
                  navc_theme_arrow_color());
    }
}
