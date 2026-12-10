/*
 * arrows_geo.h — turn-arrow geometry types + table (pure C, no LVGL).
 *
 * arrows_geo.c is AUTO-GENERATED from tools/arrow_geometry.py; this header
 * is hand-written and stable. Kept LVGL-free so the host-side conformance
 * test (tools/protocol_test.py) can compile the table off-device.
 */
#ifndef ARROWS_GEO_H
#define ARROWS_GEO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Keep in sync with tools/arrow_geometry.py (checked at generation time). */
#define NAVC_ARROW_MAX_PTS 32
#define NAVC_GEO_COUNT     18

typedef struct {
    uint16_t x;   /* per-mille of the drawing square, 0..1000 */
    uint16_t y;   /* per-mille, Y UP from the bottom edge    */
} navc_pt_t;

typedef struct {
    const navc_pt_t *primary;     /* never NULL                          */
    const navc_pt_t *secondary;   /* NULL when the arrow has one stroke  */
    uint16_t n_primary;
    uint16_t n_secondary;
    uint8_t  has_head;            /* 0 only for ARRIVE                   */
} navc_arrow_geo_t;

/* Index order = GEO_ORDER in tools/arrow_geometry.py. */
extern const navc_arrow_geo_t *const navc_arrow_table[NAVC_GEO_COUNT];

/* Map any protocol turn type (nav_packets.h) to a geo index; unknown/reserved
 * values fall back to 0 (CONTINUE). */
extern const uint8_t navc_turn_to_geo[256];

#ifdef __cplusplus
}
#endif

#endif /* ARROWS_GEO_H */
