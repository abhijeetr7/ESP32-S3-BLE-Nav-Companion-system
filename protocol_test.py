#!/usr/bin/env python3
"""
protocol_test.py — conformance test for the Nav Companion BLE protocol.

Verifies the three implementations agree with docs/BLE_PROTOCOL.md:
  1. Golden byte vectors (§9) through the REAL firmware codec
     (firmware/src/nav_packets.c compiled here and driven via ctypes).
  2. Enum/UUID cross-check between:
       - firmware/src/nav_packets.h   (C, source of the device behavior)
       - app/lib/core/protocol.dart   (Dart, source of the app behavior)
       - docs/BLE_PROTOCOL.md         (the spec)
       - firmware/src/companion_ble.cpp (UUIDs used by the GATT server)
  3. Parser robustness: bad magic/version/CRC/length are rejected.
  4. arrows_geo.c table integrity: every turn type maps to a valid geo,
     coordinates within the unit square.

Run:  python tools/protocol_test.py
Exit code 0 = everything conforms.
"""

import ctypes
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))
FW = os.path.join(ROOT, "firmware", "src")

failures = []


def check(name, cond, detail=""):
    status = "ok  " if cond else "FAIL"
    print(f"[{status}] {name}" + (f" — {detail}" if detail and not cond else ""))
    if not cond:
        failures.append(name)


# ---------------------------------------------------------------------------
# 1. build + load the real firmware codec
# ---------------------------------------------------------------------------

def build_lib():
    src = os.path.join(FW, "nav_packets.c")
    geo = os.path.join(FW, "arrows_geo.c")
    out = tempfile.mkdtemp(prefix="navc_test_")
    lib = os.path.join(out, "libnavc.so")
    cmd = ["gcc", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror",
           "-I", FW, src, geo, "-o", lib]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stderr)
        raise SystemExit("firmware codec failed to compile on the host")
    return lib


lib = ctypes.CDLL(build_lib())

lib.navc_crc16.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
lib.navc_crc16.restype = ctypes.c_uint16

# navc_packet_t layout: {u8 type; u8 len; u16 seq; const u8* payload}
class NavcPacket(ctypes.Structure):
    _fields_ = [("type", ctypes.c_ubyte),
                ("len", ctypes.c_ubyte),
                ("seq", ctypes.c_uint16),
                ("payload", ctypes.c_void_p)]

lib.navc_parse_packet.argtypes = [ctypes.c_char_p, ctypes.c_size_t,
                                  ctypes.POINTER(NavcPacket)]
lib.navc_parse_packet.restype = ctypes.c_int

lib.navc_build_packet.argtypes = [ctypes.c_char_p, ctypes.c_size_t,
                                  ctypes.c_ubyte, ctypes.c_uint16,
                                  ctypes.c_char_p, ctypes.c_size_t]
lib.navc_build_packet.restype = ctypes.c_size_t

lib.navc_parse_turn.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p]
lib.navc_parse_turn.restype = ctypes.c_int

# -----------------------------------------------------------------------
# CRC vectors (§9.1)
# -----------------------------------------------------------------------
for text, expected in [(b"", 0xFFFF), (b"123456789", 0x29B1), (b"A7", 0x6546)]:
    got = lib.navc_crc16(text, len(text))
    check(f"CRC16({text!r}) == 0x{expected:04X}", got == expected,
          f"got 0x{got:04X}")

# -----------------------------------------------------------------------
# NAV_TURN golden vector (§9.2) — parse the EXACT wire bytes through C
# (CRC trailer at the end of the packet)
# -----------------------------------------------------------------------
GOLDEN_TURN_WIRE = bytes.fromhex(
    "a7 01 01 18 00 00"
    "05 00 03 00 60 ea 00 00 0e 00 ff ff 40 1f 07 4d 61 69 6e 20 53 74 05 00"
    "92 aa"
)
GOLDEN_TURN_PAYLOAD = bytes.fromhex(
    "05 00 03 00 60 ea 00 00 0e 00 ff ff 40 1f 07 4d 61 69 6e 20 53 74 05 00"
)

pkt = NavcPacket()
rc = lib.navc_parse_packet(GOLDEN_TURN_WIRE, len(GOLDEN_TURN_WIRE),
                           ctypes.byref(pkt))
check("parse NAV_TURN golden: framing OK", rc == 0, f"rc={rc}")
check("parse NAV_TURN golden: type", pkt.type == 0x01)
check("parse NAV_TURN golden: payload len", pkt.len == 24)
check("parse NAV_TURN golden: payload bytes",
      ctypes.string_at(pkt.payload, 24) == GOLDEN_TURN_PAYLOAD)

# turn payload fields via a ctypes mirror of navc_turn_t
class NavcTurn(ctypes.Structure):
    _fields_ = [
        ("turn_type", ctypes.c_ubyte), ("turn_modifier", ctypes.c_ubyte),
        ("flags", ctypes.c_ubyte), ("turn_seq", ctypes.c_ubyte),
        ("distance_cm", ctypes.c_uint32), ("eta_to_turn_s", ctypes.c_uint16),
        ("eta_dest_min", ctypes.c_uint16), ("speed_kmh_x10", ctypes.c_uint16),
        ("street", ctypes.c_char * 25), ("has_next", ctypes.c_bool),
        ("next_type", ctypes.c_ubyte), ("next_modifier", ctypes.c_ubyte),
    ]

t = NavcTurn()
rc = lib.navc_parse_turn(GOLDEN_TURN_PAYLOAD, len(GOLDEN_TURN_PAYLOAD),
                         ctypes.byref(t))
check("parse NAV_TURN payload: rc OK", rc == 0, f"rc={rc}")
check("turn_type == RIGHT", t.turn_type == 0x05)
check("flags == has_next|has_street", t.flags == 0x03)
check("distance_cm == 60000", t.distance_cm == 60000)
check("eta_to_turn_s == 14", t.eta_to_turn_s == 14)
check("eta_dest_min invalid", t.eta_dest_min == 0xFFFF)
check("speed == 80.0 km/h", t.speed_kmh_x10 == 8000)
check("street == 'Main St'", t.street == b"Main St")
check("has_next / next RIGHT", t.has_next and t.next_type == 0x05)

# rebuild the packet from its pieces — must round-trip byte-exact
buf = ctypes.create_string_buffer(128)
n = lib.navc_build_packet(buf, 128, 0x01, 0, GOLDEN_TURN_PAYLOAD,
                          len(GOLDEN_TURN_PAYLOAD))
check("build NAV_TURN golden: byte-exact round trip",
      n == len(GOLDEN_TURN_WIRE) and buf.raw[:n] == GOLDEN_TURN_WIRE)

# -----------------------------------------------------------------------
# MEDIA_POS golden vector (§9.3)
# -----------------------------------------------------------------------
GOLDEN_POS_WIRE = bytes.fromhex("a7 01 21 04 00 00 2c 01 00 00 0f 83")
rc = lib.navc_parse_packet(GOLDEN_POS_WIRE, len(GOLDEN_POS_WIRE),
                           ctypes.byref(pkt))
check("parse MEDIA_POS golden: framing OK", rc == 0 and pkt.type == 0x21)
check("parse MEDIA_POS golden: payload",
      ctypes.string_at(pkt.payload, 4) == bytes([0x2C, 0x01, 0x00, 0x00]))

# -----------------------------------------------------------------------
# 3. robustness: malformed input must be dropped
# -----------------------------------------------------------------------
bad = bytearray(GOLDEN_TURN_WIRE)
bad[0] = 0x00  # magic
rc = lib.navc_parse_packet(bytes(bad), len(bad), ctypes.byref(pkt))
check("reject bad magic", rc == 2, f"rc={rc}")

bad = bytearray(GOLDEN_TURN_WIRE)
bad[1] = 0x02  # version
rc = lib.navc_parse_packet(bytes(bad), len(bad), ctypes.byref(pkt))
check("reject bad version", rc == 3, f"rc={rc}")

bad = bytearray(GOLDEN_TURN_WIRE)
bad[20] ^= 0xFF  # payload bit flip -> CRC
rc = lib.navc_parse_packet(bytes(bad), len(bad), ctypes.byref(pkt))
check("reject bad CRC", rc == 5, f"rc={rc}")

rc = lib.navc_parse_packet(GOLDEN_TURN_WIRE[:-3], len(GOLDEN_TURN_WIRE) - 3,
                           ctypes.byref(pkt))
check("reject truncated packet", rc == 1, f"rc={rc}")

bad = bytearray(GOLDEN_POS_WIRE)
bad[3] = 72  # LEN clamped at 72; total now mismatches
rc = lib.navc_parse_packet(bytes(bad), len(bad), ctypes.byref(pkt))
check("reject length mismatch", rc == 1, f"rc={rc}")

# device->phone encoders round-trip through the parser
n = lib.navc_build_media_cmd(buf, 128, 7, 3)  # button VOL_UP (0x03)
rc = lib.navc_parse_packet(buf.raw[:n], n, ctypes.byref(pkt))
check("build/parse media cmd", rc == 0 and pkt.type == 0x31 and pkt.seq == 7
      and ctypes.string_at(pkt.payload, 2) == bytes([0x01, 0x03]))
n = lib.navc_build_call_ctrl(buf, 128, 8, 1)  # decline
rc = lib.navc_parse_packet(buf.raw[:n], n, ctypes.byref(pkt))
check("build/parse call ctrl (decline)",
      rc == 0 and ctypes.string_at(pkt.payload, 2) == bytes([0x03, 0x01]))
n = lib.navc_build_pong(buf, 128, 9)
rc = lib.navc_parse_packet(buf.raw[:n], n, ctypes.byref(pkt))
check("build/parse pong", rc == 0 and ctypes.string_at(pkt.payload, 1) == b"\x02")

# ---------------------------------------------------------------------------
# 2. cross-implementation consistency (C header vs Dart vs spec vs firmware)
# ---------------------------------------------------------------------------

def read(p):
    with open(p, encoding="utf-8") as f:
        return f.read()

c_hdr = read(os.path.join(FW, "nav_packets.h"))
dart = read(os.path.join(ROOT, "app", "lib", "core", "protocol.dart"))
spec = read(os.path.join(ROOT, "docs", "BLE_PROTOCOL.md"))
ble_cpp = read(os.path.join(FW, "companion_ble.cpp"))

# --- UUIDs ---
uuids = {
    "service": "8e7c2dae-c001-4b0d-b516-f5256031a111",
    "navData": "8e7c2dae-c002-4b0d-b516-f5256031a111",
    "callData": "8e7c2dae-c003-4b0d-b516-f5256031a111",
    "mediaInfo": "8e7c2dae-c004-4b0d-b516-f5256031a111",
    "mediaCommand": "8e7c2dae-c005-4b0d-b516-f5256031a111",
    "deviceStatus": "8e7c2dae-c006-4b0d-b516-f5256031a111",
    "deviceCmd": "8e7c2dae-c007-4b0d-b516-f5256031a111",
}
for name, u in uuids.items():
    check(f"UUID {name} in spec", u in spec)
    check(f"UUID {name} in Dart codec", u in dart)
    if name in ("navData", "callData", "mediaInfo", "mediaCommand",
                "deviceStatus", "deviceCmd", "service"):
        check(f"UUID {name} in firmware GATT server", u in ble_cpp)

# --- turn types: C enum vs Dart vs spec vs geo mapping ---
def c_enum(name):
    m = re.search(rf"NAVC_TURN_{name}\s*=\s*(0x[0-9A-Fa-f]+|\d+)", c_hdr)
    return int(m.group(1), 0) if m else None

def dart_const(camel):
    m = re.search(rf"static const int {camel} = (0x[0-9A-Fa-f]+|\d+);", dart)
    return int(m.group(1), 0) if m else None

def snake_to_camel(s):
    # 'continue' is a Dart keyword: the Dart codec names it 'straight'
    if s == "CONTINUE":
        return "straight"
    parts = s.lower().split("_")
    return parts[0] + "".join(p.title() for p in parts[1:])

TURN_NAMES = ["CONTINUE", "SLIGHT_LEFT", "LEFT", "SHARP_LEFT",
              "SLIGHT_RIGHT", "RIGHT", "SHARP_RIGHT", "UTURN_LEFT",
              "UTURN_RIGHT", "FORK_LEFT", "FORK_RIGHT", "MERGE_LEFT",
              "MERGE_RIGHT", "RAMP_LEFT", "RAMP_RIGHT", "ROUNDABOUT",
              "ARRIVE", "DEPART", "UNKNOWN"]

for name in TURN_NAMES:
    cv, dv = c_enum(name), dart_const(snake_to_camel(name))
    check(f"turn {name}: C==Dart", cv is not None and cv == dv,
          f"C={cv} Dart={dv}")
    if name != "UNKNOWN":
        check(f"turn {name}: value in spec table", f"`0x{cv:02X}`" in spec,
              "spec missing 0x%02X" % cv)

# geo mapping: every turn type maps to a valid, non-degenerate geometry
GEO_COUNT = 18
turn_to_geo = (ctypes.c_ubyte * 256).in_dll(lib, "navc_turn_to_geo")
for name in TURN_NAMES:
    tv = c_enum(name)
    idx = turn_to_geo[tv]
    expect_fallback = (name == "UNKNOWN")
    ok = 0 <= idx < GEO_COUNT and (not expect_fallback or idx == 0)
    check(f"turn {name}: geo index {idx} valid", ok)
check("geo table has 18 entries", GEO_COUNT == len(
    [l for l in read(os.path.join(FW, "arrows_geo.c")).splitlines()
     if l.startswith("    &navc_geo_")]))

# --- packet types ---
for c_name, dart_name, val in [
    ("NAV_TURN", "navTurn", 0x01), ("NAV_STATUS", "navStatus", 0x02),
    ("NAV_ROUTE", "navRoute", 0x03), ("CALL_EVENT", "callEvent", 0x10),
    ("MEDIA_INFO", "mediaInfo", 0x20), ("MEDIA_POS", "mediaPos", 0x21),
    ("CMD_TO_DEVICE", "cmdToDevice", 0x30),
    ("CMD_FROM_DEV", "cmdFromDevice", 0x31),
]:
    cval = re.search(rf"NAVC_PKT_{c_name}\s*=\s*(0x[0-9A-Fa-f]+|\d+)", c_hdr)
    dval = re.search(rf"static const int {dart_name} = (0x[0-9A-Fa-f]+|\d+);", dart)
    ok = (cval and dval and
          int(cval.group(1), 0) == int(dval.group(1), 0) == val)
    check(f"packet type {c_name}: C==Dart==0x{val:02X}", ok)

# --- media buttons: C enum vs Dart ---
for c_name, dart_name, val in [
    ("PLAYPAUSE", "playPause", 0), ("NEXT", "next", 1), ("PREV", "previous", 2),
    ("VOL_UP", "volumeUp", 3), ("VOL_DOWN", "volumeDown", 4), ("STOP", "stop", 5),
]:
    cval = re.search(rf"NAVC_BTN_{c_name}\s*=\s*(0x[0-9A-Fa-f]+|\d+)", c_hdr)
    dval = re.search(rf"static const int {dart_name} = (0x[0-9A-Fa-f]+|\d+);", dart)
    ok = (cval and dval and
          int(cval.group(1), 0) == int(dval.group(1), 0) == val)
    check(f"media button {c_name} == {val}", ok)

# --- golden vectors embedded in the spec match what we generate ---
check("spec carries the exact NAV_TURN golden wire bytes",
      GOLDEN_TURN_WIRE.hex(" ").upper() in spec.replace(",", "").upper()
      or GOLDEN_TURN_WIRE.hex(" ").upper() in spec.upper())
check("spec carries the exact MEDIA_POS golden wire bytes",
      "A7 01 21 04 00 00 2C 01 00 00 0F 83" in spec.upper())

# ---------------------------------------------------------------------------
# 4. arrows_geo.c table integrity via ctypes
# ---------------------------------------------------------------------------

class NavcPt(ctypes.Structure):
    _fields_ = [("x", ctypes.c_uint16), ("y", ctypes.c_uint16)]

class NavcGeo(ctypes.Structure):
    _fields_ = [("primary", ctypes.POINTER(NavcPt)),
                ("secondary", ctypes.POINTER(NavcPt)),
                ("n_primary", ctypes.c_uint16),
                ("n_secondary", ctypes.c_uint16),
                ("has_head", ctypes.c_ubyte)]

geo_table = (ctypes.POINTER(NavcGeo) * GEO_COUNT).in_dll(lib, "navc_arrow_table")
for i in range(GEO_COUNT):
    g = geo_table[i].contents
    ok = g.n_primary >= 2 and g.n_primary <= 32
    ok = ok and all(0 <= g.primary[j].x <= 1000 and 0 <= g.primary[j].y <= 1000
                    for j in range(g.n_primary))
    if g.n_secondary:
        ok = ok and all(0 <= g.secondary[j].x <= 1000 and
                        0 <= g.secondary[j].y <= 1000
                        for j in range(g.n_secondary))
    check(f"geo[{i}] coordinates in unit square", ok)

# turn_to_geo consistency with tools/arrow_geometry.py's TURN_TYPE_TO_GEO
sys.path.insert(0, HERE)
from arrow_geometry import GEO_ORDER, TURN_TYPE_TO_GEO  # noqa: E402
for turn_key, geo_key in TURN_TYPE_TO_GEO.items():
    tv = {"CONTINUE": 0x00, "SLIGHT_LEFT": 0x01, "LEFT": 0x02,
          "SHARP_LEFT": 0x03, "SLIGHT_RIGHT": 0x04, "RIGHT": 0x05,
          "SHARP_RIGHT": 0x06, "UTURN_LEFT": 0x07, "UTURN_RIGHT": 0x08,
          "FORK_LEFT": 0x10, "FORK_RIGHT": 0x11, "MERGE_LEFT": 0x12,
          "MERGE_RIGHT": 0x13, "RAMP_LEFT": 0x14, "RAMP_RIGHT": 0x15,
          "ROUNDABOUT": 0x18, "ARRIVE": 0x20, "DEPART": 0x21,
          "UNKNOWN": 0xFF}[turn_key]
    check(f"turn_to_geo[{turn_key}] == GEO_ORDER.index({geo_key})",
          turn_to_geo[tv] == GEO_ORDER.index(geo_key))

# ---------------------------------------------------------------------------
print()
if failures:
    print(f"FAILED: {len(failures)} check(s):")
    for f in failures:
        print(f"  - {f}")
    sys.exit(1)
print("all protocol conformance checks passed")
