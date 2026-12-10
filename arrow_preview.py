#!/usr/bin/env python3
"""
arrow_preview.py — render the canonical arrow geometry to a preview sheet.

This is the *visual* reference for the firmware's LVGL canvas renderer
(firmware/src/arrows.c): same geometry, same thick-round-cap strokes and the
same auto-tangent arrowhead, drawn with PIL.

Usage:
    python tools/arrow_preview.py            # writes docs/images/turn_arrows.png
    python tools/arrow_preview.py --ascii    # ASCII art to stdout (quick check)

The PNG is checked into the repo so docs can embed it; regenerate after
editing tools/arrow_geometry.py.
"""

import math
import os
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arrow_geometry import ARROWS, GEO_ORDER  # noqa: E402

# Match firmware/src/arrows.c proportions
BODY_W = 0.085   # stroke width / cell
SEC_W = 0.052    # secondary stroke width / cell
HEAD_L = 0.17    # arrowhead length / cell
HEAD_BARB = 24.0  # degrees each side of the tip direction
BG = (10, 14, 20)
FG = (120, 235, 200)      # accent green used on the device
SEC = (90, 130, 150)      # muted context stroke


def _head_triangle(pts, size):
    """Return the filled triangle for the arrowhead: (tip, barb_l, barb_r)."""
    if len(pts) < 2:
        return None
    (x0, y0), (x1, y1) = pts[-2], pts[-1]
    dx, dy = x1 - x0, y1 - y0
    norm = math.hypot(dx, dy)
    if norm < 1e-6:
        return None
    ux, uy = dx / norm, dy / norm
    h = HEAD_L * size
    a = math.radians(HEAD_BARB)
    # tip beyond the head point along travel direction
    tip = (x1 + ux * h * 0.45, y1 + uy * h * 0.45)
    # barbs behind, flared by ±(180-a)
    bl = (x1 + h * math.cos(math.atan2(uy, ux) + math.pi - a),
          y1 + h * math.sin(math.atan2(uy, ux) + math.pi - a))
    br = (x1 + h * math.cos(math.atan2(uy, ux) + math.pi + a),
          y1 + h * math.sin(math.atan2(uy, ux) + math.pi + a))
    return tip, bl, br


def draw_arrow(d, geo, ox, oy, size, fg=FG, sec=SEC):
    """Draw one arrow into a square cell with top-left pixel (ox, oy)."""
    sx = lambda p: ox + p[0] * size
    sy = lambda p: oy + (1.0 - p[1]) * size  # flip Y (geometry is Y-up)

    if geo["secondary"]:
        d.line([(sx(p), sy(p)) for p in geo["secondary"]],
               fill=sec, width=max(2, int(SEC_W * size)), joint="curve")
        for p in (geo["secondary"][0], geo["secondary"][-1]):
            r = max(1, int(SEC_W * size / 2))
            d.ellipse([sx(p) - r, sy(p) - r, sx(p) + r, sy(p) + r], fill=sec)

    d.line([(sx(p), sy(p)) for p in geo["primary"]],
           fill=fg, width=max(3, int(BODY_W * size)), joint="curve")
    for p in (geo["primary"][0], geo["primary"][-1]):
        r = max(2, int(BODY_W * size / 2))
        d.ellipse([sx(p) - r, sy(p) - r, sx(p) + r, sy(p) + r], fill=fg)

    if geo["has_head"]:
        tri = _head_triangle([(sx(p), sy(p)) for p in geo["primary"]], size)
        if tri:
            d.polygon(tri, fill=fg)


def render_sheet(path, cell=210, cols=6):
    rows = (len(GEO_ORDER) + cols - 1) // cols
    pad = 14
    label_h = 26
    W = cols * cell + (cols + 1) * pad
    H = rows * (cell + label_h) + (rows + 1) * pad
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)

    font = None
    for fp in (
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
    ):
        if os.path.exists(fp):
            font = ImageFont.truetype(fp, 15)
            break
    if font is None:
        font = ImageFont.load_default()

    for i, key in enumerate(GEO_ORDER):
        c, r = i % cols, i // cols
        ox = pad + c * (cell + pad)
        oy = pad + r * (cell + label_h + pad)
        # cell card
        d.rectangle([ox, oy, ox + cell, oy + cell], outline=(40, 52, 66), width=2)
        draw_arrow(d, ARROWS[key], ox, oy, cell)
        label = key.replace("_", " ")
        tw = d.textlength(label, font=font)
        d.text((ox + (cell - tw) / 2, oy + cell + 5), label,
               fill=(190, 205, 220), font=font)

    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path)
    print(f"wrote {path} ({W}x{H})")


def render_ascii(cell=33):
    """Coarse ASCII check of each arrow, straight to stdout."""
    for key in GEO_ORDER:
        geo = ARROWS[key]
        print(f"--- {key} ---")
        for row in range(cell - 1, -1, -1):
            line_chars = []
            for col in range(cell):
                # crude sample: distance from point to polyline segments
                px, py = (col + 0.5) / cell, (row + 0.5) / cell
                ch = " "
                hit = _near(geo["primary"], px, py, BODY_W / 2 + 0.008)
                if geo["secondary"] and _near(geo["secondary"], px, py, SEC_W / 2 + 0.008):
                    ch = "."
                if hit:
                    ch = "#"
                line_chars.append(ch)
            print("".join(line_chars))


def _near(pts, px, py, tol):
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        dx, dy = x1 - x0, y1 - y0
        if dx == 0 and dy == 0:
            continue
        t = max(0.0, min(1.0, ((px - x0) * dx + (py - y0) * dy) / (dx * dx + dy * dy)))
        qx, qy = x0 + t * dx, y0 + t * dy
        if math.hypot(px - qx, py - qy) <= tol:
            return True
    return False


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "..", "docs", "images", "turn_arrows.png")
    if "--ascii" in sys.argv:
        render_ascii()
    else:
        render_sheet(os.path.normpath(out))
