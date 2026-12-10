#!/usr/bin/env python3
"""
gen_arrows_table.py — compile tools/arrow_geometry.py into the firmware table.

Writes firmware/src/arrows_geo.c (per-mille uint16 coordinates, pre-sampled
polylines: the firmware only scales and draws, no bezier/arc math on device).

Regenerate after changing tools/arrow_geometry.py:
    python tools/arrow_preview.py      # refresh docs/images/turn_arrows.png
    python tools/gen_arrows_table.py   # refresh firmware/src/arrows_geo.c
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arrow_geometry import (ARROWS, GEO_ORDER,  # noqa: E402
                            MAX_PRIMARY_PTS, MAX_SECONDARY_PTS, TURN_TYPE_TO_GEO)

MAX_PER_MILLE = 1000


def pm(v):
    x = int(round(v * MAX_PER_MILLE))
    assert 0 <= x <= 0xFFFF, v
    return x


def c_name(name):
    return "navc_geo_" + name.lower()


def emit_pts(var, pts):
    lines = []
    for (x, y) in pts:
        lines.append(f"    {{{pm(x):4d},{pm(y):4d}}},")
    body = "\n".join(lines)
    if not body:
        body = "    {0,0},"
    return f"static const navc_pt_t {var}[NAVC_ARROW_MAX_PTS] = {{\n{body}\n}};"


def main():
    out = []
    out.append("/*")
    out.append(" * arrows_geo.c — turn arrow geometry table.")
    out.append(" *")
    out.append(" * AUTO-GENERATED from tools/arrow_geometry.py by")
    out.append(" * tools/gen_arrows_table.py — DO NOT EDIT BY HAND.")
    out.append(" *")
    out.append(" * Coordinates: per-mille of the unit drawing square (0..1000),")
    out.append(" * X right, Y UP from the bottom edge. The renderer (arrows.c)")
    out.append(" * flips Y when blitting to the canvas.")
    out.append(" */")
    out.append("")
    out.append('#include "arrows_geo.h"')
    out.append("")
    out.append("#if NAVC_ARROW_MAX_PTS < %d" % MAX_PRIMARY_PTS)
    out.append('#error "NAVC_ARROW_MAX_PTS too small for arrows_geo.c (primary)"')
    out.append("#endif")
    out.append("")

    for key in GEO_ORDER:
        geo = ARROWS[key]
        name = c_name(key)
        out.append(f"/* {key} */")
        out.append(emit_pts(f"{name}_p", geo["primary"]))
        if geo["secondary"]:
            out.append(emit_pts(f"{name}_s", geo["secondary"]))
        out.append("static const navc_arrow_geo_t {name} = {{".format(name=name))
        out.append(f"    .n_primary   = {len(geo['primary'])},")
        out.append(f"    .n_secondary = {len(geo['secondary']) if geo['secondary'] else 0},")
        out.append(f"    .primary     = {name}_p,")
        if geo["secondary"]:
            out.append(f"    .secondary   = {name}_s,")
        else:
            out.append(f"    .secondary   = 0,")
        out.append(f"    .has_head    = {1 if geo['has_head'] else 0},")
        out.append("};")
        out.append("")

    out.append("/* Lookup order = GEO_ORDER in tools/arrow_geometry.py. */")
    out.append("const navc_arrow_geo_t *const navc_arrow_table[NAVC_GEO_COUNT] = {")
    for key in GEO_ORDER:
        out.append(f"    &{c_name(key)},")
    out.append("};")
    out.append("")
    out.append("/* Turn-type (docs/BLE_PROTOCOL.md §4.1) -> geo index. */")
    out.append("/* Unmapped/reserved values fall back to geo 0 (CONTINUE). */")
    out.append("const uint8_t navc_turn_to_geo[256] = {")
    rows = []
    for tv in range(256):
        idx = None
        for name, geo_key in TURN_TYPE_TO_GEO.items():
            if turn_value(name) == tv:
                idx = GEO_ORDER.index(geo_key)
                break
        rows.append(f"    {0 if idx is None else idx},")
    # emit 16 per line for readability
    joined = []
    for i in range(0, 256, 16):
        joined.append("    " + " ".join(r.strip() for r in rows[i:i + 16]))
    out.extend(joined)
    out.append("};")
    out.append("")

    dst = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                       "..", "firmware", "src", "arrows_geo.c")
    with open(os.path.normpath(dst), "w") as f:
        f.write("\n".join(out))
    print(f"wrote {os.path.normpath(dst)} "
          f"(max primary pts: {MAX_PRIMARY_PTS}, max secondary pts: {MAX_SECONDARY_PTS})")


def turn_value(name):
    """Turn enum values from docs/BLE_PROTOCOL.md §4.1 / nav_packets.h."""
    return {
        "CONTINUE": 0x00, "SLIGHT_LEFT": 0x01, "LEFT": 0x02, "SHARP_LEFT": 0x03,
        "SLIGHT_RIGHT": 0x04, "RIGHT": 0x05, "SHARP_RIGHT": 0x06,
        "UTURN_LEFT": 0x07, "UTURN_RIGHT": 0x08,
        "FORK_LEFT": 0x10, "FORK_RIGHT": 0x11,
        "MERGE_LEFT": 0x12, "MERGE_RIGHT": 0x13,
        "RAMP_LEFT": 0x14, "RAMP_RIGHT": 0x15,
        "ROUNDABOUT": 0x18, "ARRIVE": 0x20, "DEPART": 0x21, "UNKNOWN": 0xFF,
    }[name]


if __name__ == "__main__":
    main()
