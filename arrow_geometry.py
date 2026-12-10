#!/usr/bin/env python3
"""
arrow_geometry.py — canonical vector geometry for the turn-by-turn arrows.

Single source of truth for arrow artwork:
  * tools/gen_arrows_table.py compiles this into firmware/src/arrows_geo.c
  * tools/arrow_preview.py renders this into docs/images/turn_arrows.png

Coordinate system: unit square (0..1, 0..1), X right, Y up (0 = bottom edge).
"Per-mille" in the generated C table = coordinate * 1000, uint16.

Each arrow is:
  primary   : list of (x, y) — the main stroke; the arrowhead sits at its last
              point, oriented along the last segment (auto tangent).
  secondary : optional list of (x, y) — context stroke (the fork branch you do
              NOT take, the lane that merges in, the tail of the arrival pin).
              Drawn thinner by the renderer, never carries a head.
  has_head  : False only for ARRIVE (pin icon has no direction).

Turn geometry convention (matches navigation signage):
  slight  left/right — exits ~40 deg off straight (up-left / up-right)
  normal  left/right — exits sideways (west / east)
  sharp   left/right — exits ~135 deg off straight (down-left / down-right)
"""

import math


# ----------------------------------------------------------------- helpers
def line(p0, p1, n=1):
    """Straight segment sampled into n+1 points."""
    pts = []
    for i in range(n + 1):
        t = i / n
        pts.append((p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t))
    return pts


def arc(cx, cy, r, a0_deg, a1_deg, n=20):
    """Arc sampled into n+1 points. Angles in degrees, CCW positive, Y up."""
    a0, a1 = math.radians(a0_deg), math.radians(a1_deg)
    pts = []
    for i in range(n + 1):
        a = a0 + (a1 - a0) * i / n
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def join(*parts):
    """Concatenate polylines, dropping the duplicated joint point."""
    out = list(parts[0])
    for p in parts[1:]:
        if abs(out[-1][0] - p[0][0]) > 1e-6 or abs(out[-1][1] - p[0][1]) > 1e-6:
            raise AssertionError(f"polylines do not touch: {out[-1]} != {p[0]}")
        out.extend(p[1:])
    return out


def turn(p_start, heading_in_deg, heading_out_deg, radius, exit_len, n=14):
    """
    Rounded corner + straight exit with EXACT tangents:
      go straight is NOT included — call with the end of your entry stub.
      p_start: where the corner begins (already reached heading `heading_in`).
      Returns [corner arc..., exit segment...] starting at p_start.
    Left turns (heading_out > heading_in) sweep CCW, right turns CW.
    """
    h0 = math.radians(heading_in_deg)
    h1 = math.radians(heading_out_deg)
    left = ((heading_out_deg - heading_in_deg) % 360 + 360) % 360 < 180
    # circle center sits perpendicular to travel: left side for left turns
    side = 1 if left else -1
    cx = p_start[0] - side * radius * math.sin(h0)   # rotate heading by -90°*side
    cy = p_start[1] + side * radius * math.cos(h0)
    # start angle: from center towards p_start
    a0 = math.atan2(p_start[1] - cy, p_start[0] - cx)
    sweep = h1 - h0
    # normalize sweep to the turning side, magnitude < 360
    sweep = sweep % (2 * math.pi) if left else -((-sweep) % (2 * math.pi))
    arc_pts = []
    for i in range(n + 1):
        a = a0 + sweep * i / n
        arc_pts.append((cx + radius * math.cos(a), cy + radius * math.sin(a)))
    end = arc_pts[-1]
    ex, ey = math.cos(h1), math.sin(h1)
    exit_end = (end[0] + exit_len * ex, end[1] + exit_len * ey)
    return arc_pts + line(end, exit_end, n=2)[1:]


def mirror_x(pts):
    """Mirror a polyline horizontally (left-hand arrow -> right-hand arrow)."""
    return [(1.0 - x, y) for (x, y) in pts]


# ----------------------------------------------------------------- arrows
# All arrows "enter" from the bottom of the unit square (the rider drives
# upward on the screen); the head points where they will leave.

ARROWS = {}

# --- straight family --------------------------------------------------------
ARROWS["CONTINUE"] = dict(
    primary=line((0.5, 0.06), (0.5, 0.58)),
    secondary=None,
    has_head=True,
)

# --- left family (right family is the x-mirror) ----------------------------
# Slight left: rise, corner to ~140 deg, exit up-left.
ARROWS["SLIGHT_LEFT"] = dict(
    primary=join(
        line((0.66, 0.06), (0.66, 0.42)),
        turn((0.66, 0.42), 90, 140, 0.16, 0.30),
    ),
    secondary=None,
    has_head=True,
)

# Left: rise, 90 deg corner, exit west.
ARROWS["LEFT"] = dict(
    primary=join(
        line((0.66, 0.06), (0.66, 0.42)),
        turn((0.66, 0.42), 90, 180, 0.20, 0.34),
    ),
    secondary=None,
    has_head=True,
)

# Sharp left: rise, 135 deg corner, exit down-left (south-west).
ARROWS["SHARP_LEFT"] = dict(
    primary=join(
        line((0.72, 0.06), (0.72, 0.40)),
        turn((0.72, 0.40), 90, 225, 0.20, 0.26),
    ),
    secondary=None,
    has_head=True,
)

# --- right family ----------------------------------------------------------
ARROWS["SLIGHT_RIGHT"] = dict(primary=mirror_x(ARROWS["SLIGHT_LEFT"]["primary"]),
                              secondary=None, has_head=True)
ARROWS["RIGHT"] = dict(primary=mirror_x(ARROWS["LEFT"]["primary"]),
                       secondary=None, has_head=True)
ARROWS["SHARP_RIGHT"] = dict(primary=mirror_x(ARROWS["SHARP_LEFT"]["primary"]),
                             secondary=None, has_head=True)

# --- u-turns ----------------------------------------------------------------
# Up, 180-degree loop to the LEFT, back down; head points down.
ARROWS["UTURN_LEFT"] = dict(
    primary=(
        line((0.78, 0.06), (0.78, 0.32))
        + arc(0.55, 0.32, 0.23, 0, 180, n=22)[1:]          # top half, CCW
        + line((0.32, 0.32), (0.32, 0.14), n=1)[1:]        # down leg
    ),
    secondary=None,
    has_head=True,
)
ARROWS["UTURN_RIGHT"] = dict(primary=mirror_x(ARROWS["UTURN_LEFT"]["primary"]),
                             secondary=None, has_head=True)

# --- forks / ramps (common stem that splits) ---------------------------------
def _fork(left):
    # shared stem, then primary takes the diverging branch
    px = 0.54 if left else 0.46
    stem = line((px, 0.06), (px, 0.34))
    main = join(stem, turn((px, 0.34), 90, 145 if left else 35, 0.10, 0.34))
    other = join(stem, turn((px, 0.34), 90, 78 if left else 102, 0.12, 0.32))
    return dict(primary=main, secondary=other, has_head=True)


ARROWS["FORK_LEFT"] = _fork(left=True)
ARROWS["FORK_RIGHT"] = _fork(left=False)

# Ramp: through-road stays straight (context), the ramp peels off.
def _ramp(left):
    px_main, px_thru = (0.60, 0.40) if left else (0.40, 0.60)
    main = join(
        line((px_main, 0.06), (px_main, 0.36)),
        turn((px_main, 0.36), 90, 150 if left else 30, 0.13, 0.36),
    )
    other = line((px_thru, 0.06), (px_thru, 0.66))
    return dict(primary=main, secondary=other, has_head=True)


ARROWS["RAMP_LEFT"] = _ramp(left=True)
ARROWS["RAMP_RIGHT"] = _ramp(left=False)

# --- merges (main road + the lane coming in) --------------------------------
ARROWS["MERGE_LEFT"] = dict(
    primary=line((0.5, 0.06), (0.5, 0.66)),
    secondary=join(
        line((0.9, 0.06), (0.9, 0.34)),
        turn((0.9, 0.34), 90, 145, 0.13, 0.32),
    ),
    has_head=True,
)
ARROWS["MERGE_RIGHT"] = dict(
    primary=ARROWS["MERGE_LEFT"]["primary"],
    secondary=mirror_x(ARROWS["MERGE_LEFT"]["secondary"]),
    has_head=True,
)

# --- roundabout ---------------------------------------------------------------
# Enter from bottom-left along the ring tangent, travel CCW (right-hand
# traffic) a quarter of the ring, leave heading up from its right side.
_AR_CX, _AR_CY, _AR_R = 0.44, 0.40, 0.24
_AR_ENTRY = -80.0    # deg: angle on the ring where the entry stub attaches
_AR_EXIT = 10.0      # deg: angle on the ring where we leave


def _on_ring(a_deg):
    a = math.radians(a_deg)
    return (_AR_CX + _AR_R * math.cos(a), _AR_CY + _AR_R * math.sin(a))


def _ring_tangent(a_deg):
    """Unit travel direction of CCW motion on the ring at angle a_deg."""
    a = math.radians(a_deg)
    return (-math.sin(a), math.cos(a))


_ENTRY_P = _on_ring(_AR_ENTRY)
_ENTRY_T = _ring_tangent(_AR_ENTRY)                 # travel dir entering
_ENTRY_BASE = (_ENTRY_P[0] - 0.30 * _ENTRY_T[0],     # stub start, back along
               _ENTRY_P[1] - 0.30 * _ENTRY_T[1])     # the tangent
_EXIT_P = _on_ring(_AR_EXIT)
_EXIT_T = _ring_tangent(_AR_EXIT)                   # ~heading up
_EXIT_END = (_EXIT_P[0] + 0.36 * _EXIT_T[0], _EXIT_P[1] + 0.36 * _EXIT_T[1])

ARROWS["ROUNDABOUT"] = dict(
    primary=(
        # entry stub, tangential to the ring
        line(_ENTRY_BASE, _ENTRY_P, n=3)
        # around the ring, CCW
        + arc(_AR_CX, _AR_CY, _AR_R, _AR_ENTRY, _AR_EXIT, n=26)[1:]
        # exit stub continuing the ring tangent (up)
        + line(_EXIT_P, _EXIT_END, n=2)[1:]
    ),
    secondary=None,
    has_head=True,
)

# --- arrive (destination pin: ring + tail, no directional head) ---------------
ARROWS["ARRIVE"] = dict(
    primary=arc(0.5, 0.68, 0.17, 0, 360, n=28),
    secondary=line((0.5, 0.50), (0.5, 0.06)),
    has_head=False,
)

# --- depart (leaving the start: plain straight arrow) -------------------------
ARROWS["DEPART"] = dict(
    primary=ARROWS["CONTINUE"]["primary"],
    secondary=None,
    has_head=True,
)

# ----------------------------------------------------------------- order
# Index order of the generated table. Firmware maps turn types onto these.
GEO_ORDER = [
    "CONTINUE",
    "SLIGHT_LEFT", "LEFT", "SHARP_LEFT",
    "SLIGHT_RIGHT", "RIGHT", "SHARP_RIGHT",
    "UTURN_LEFT", "UTURN_RIGHT",
    "FORK_LEFT", "FORK_RIGHT",
    "MERGE_LEFT", "MERGE_RIGHT",
    "RAMP_LEFT", "RAMP_RIGHT",
    "ROUNDABOUT",
    "ARRIVE",
    "DEPART",
]

MAX_PRIMARY_PTS = max(len(ARROWS[k]["primary"]) for k in GEO_ORDER)
MAX_SECONDARY_PTS = max(len(ARROWS[k]["secondary"] or []) for k in GEO_ORDER)

# Which geo each protocol turn type uses (docs/BLE_PROTOCOL.md §4.1).
# Types without their own artwork fall back to the closest shape.
TURN_TYPE_TO_GEO = {
    "CONTINUE": "CONTINUE",
    "SLIGHT_LEFT": "SLIGHT_LEFT",
    "LEFT": "LEFT",
    "SHARP_LEFT": "SHARP_LEFT",
    "SLIGHT_RIGHT": "SLIGHT_RIGHT",
    "RIGHT": "RIGHT",
    "SHARP_RIGHT": "SHARP_RIGHT",
    "UTURN_LEFT": "UTURN_LEFT",
    "UTURN_RIGHT": "UTURN_RIGHT",
    "FORK_LEFT": "FORK_LEFT",
    "FORK_RIGHT": "FORK_RIGHT",
    "MERGE_LEFT": "MERGE_LEFT",
    "MERGE_RIGHT": "MERGE_RIGHT",
    "RAMP_LEFT": "RAMP_LEFT",
    "RAMP_RIGHT": "RAMP_RIGHT",
    "ROUNDABOUT": "ROUNDABOUT",
    "ARRIVE": "ARRIVE",
    "DEPART": "DEPART",
    "UNKNOWN": "CONTINUE",
}
