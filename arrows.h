/*
 * arrows.h — turn-arrow rendering onto an LVGL canvas.
 *
 * Geometry types and the table itself live in arrows_geo.h (pure C, no
 * LVGL), so tools/protocol_test.py can compile and sanity-check the
 * generated table on the host. This module only scales, flips Y and draws:
 *   - primary polyline:  thick, round caps, accent color
 *   - secondary polyline: thinner, muted (context stroke)
 *   - arrowhead: filled triangle at the end of the primary, oriented along
 *     the last polyline segment (auto tangent)
 */
#ifndef ARROWS_H
#define ARROWS_H

#include <stdbool.h>
#include <stdint.h>

#include "arrows_geo.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Draw `turn_type` (a NAVC_TURN_* value) onto `canvas`.
 *
 * `size_px` is the side of the drawing square in canvas pixels (the canvas is
 * assumed to be exactly size_px × size_px). Colors follow the active theme
 * (navc_theme_arrow_color() from ui.h).
 * The canvas buffer is NOT cleared first — callers control the background.
 */
void navc_arrow_draw(lv_obj_t *canvas, uint8_t turn_type, lv_coord_t size_px);

#ifdef __cplusplus
}
#endif

#endif /* ARROWS_H */
