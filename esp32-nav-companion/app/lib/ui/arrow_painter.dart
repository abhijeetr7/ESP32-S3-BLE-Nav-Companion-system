/// arrow_painter.dart — draws a protocol turn type with CustomPaint.
///
/// A compact visual mirror of the device's arrows.c rendering for the app's
/// nav mirror screen. The geometric source of truth for the DEVICE is
/// firmware/src/arrows_geo.c (generated from tools/arrow_geometry.py); this
/// painter reproduces the same shapes with Canvas paths — treat it as the
/// app-side approximation.
library;

import 'dart:math' as math;

import 'package:flutter/material.dart';

import '../core/protocol.dart';

class ArrowPainter extends CustomPainter {
  ArrowPainter({required this.turnType, this.color = const Color(0xFF57E3B4)});
  final int turnType;
  final Color color;

  @override
  void paint(Canvas canvas, Size size) {
    final paint = Paint()
      ..color = color
      ..style = PaintingStyle.stroke
      ..strokeWidth = size.width * 0.085
      ..strokeCap = StrokeCap.round
      ..strokeJoin = StrokeJoin.round;
    final secPaint = Paint()
      ..color = color.withAlpha(110)
      ..style = PaintingStyle.stroke
      ..strokeWidth = size.width * 0.05
      ..strokeCap = StrokeCap.round
      ..strokeJoin = StrokeJoin.round;

    final s = size.width;
    Offset p(double x, double y) => Offset(x * s, (1.0 - y) * s);

    // All paths in the unit square, y-up, entering from the bottom.
    List<List<Offset>> strokes;
    switch (turnType) {
      case TurnType.slightLeft:
        strokes = [_curve(p(0.66, 0.10), p(0.66, 0.42), p(0.26, 0.68))];
      case TurnType.left:
        strokes = [_curve(p(0.66, 0.10), p(0.66, 0.62), p(0.16, 0.62))];
      case TurnType.sharpLeft:
        strokes = [
          _curve(p(0.72, 0.10), p(0.72, 0.40), p(0.30, 0.66), p(0.22, 0.34))
        ];
      case TurnType.slightRight:
        strokes = [_curve(p(0.34, 0.10), p(0.34, 0.42), p(0.74, 0.68))];
      case TurnType.right:
        strokes = [_curve(p(0.34, 0.10), p(0.34, 0.62), p(0.84, 0.62))];
      case TurnType.sharpRight:
        strokes = [
          _curve(p(0.28, 0.10), p(0.28, 0.40), p(0.70, 0.66), p(0.78, 0.34))
        ];
      case TurnType.uturnLeft:
        strokes = [
          _curve(p(0.78, 0.08), p(0.78, 0.34), p(0.55, 0.50), p(0.32, 0.30),
              p(0.32, 0.16)),
        ];
      case TurnType.uturnRight:
        strokes = [
          _curve(p(0.22, 0.08), p(0.22, 0.34), p(0.45, 0.50), p(0.68, 0.30),
              p(0.68, 0.16)),
        ];
      case TurnType.forkLeft:
        strokes = [
          _curve(p(0.54, 0.08), p(0.54, 0.34), p(0.22, 0.62)),
          [p(0.54, 0.34), p(0.54, 0.62)],
        ];
      case TurnType.forkRight:
        strokes = [
          _curve(p(0.46, 0.08), p(0.46, 0.34), p(0.78, 0.62)),
          [p(0.46, 0.34), p(0.46, 0.62)],
        ];
      case TurnType.mergeLeft:
        strokes = [
          [p(0.5, 0.08), p(0.5, 0.66)],
          _curve(p(0.9, 0.08), p(0.9, 0.34), p(0.58, 0.58)),
        ];
      case TurnType.mergeRight:
        strokes = [
          [p(0.5, 0.08), p(0.5, 0.66)],
          _curve(p(0.1, 0.08), p(0.1, 0.34), p(0.42, 0.58)),
        ];
      case TurnType.rampLeft:
        strokes = [
          _curve(p(0.62, 0.08), p(0.62, 0.36), p(0.20, 0.64)),
          [p(0.42, 0.08), p(0.42, 0.62)],
        ];
      case TurnType.rampRight:
        strokes = [
          _curve(p(0.38, 0.08), p(0.38, 0.36), p(0.80, 0.64)),
          [p(0.58, 0.08), p(0.58, 0.62)],
        ];
      case TurnType.roundabout:
        strokes = [
          // entry stub + ring CCW + exit heading up
          [p(0.20, 0.08), p(0.30, 0.18)],
          _arc(p(0.46, 0.42), 0.26),
          [p(0.645, 0.48), p(0.68, 0.32)],
        ];
      case TurnType.arrive:
        strokes = [
          _arc(p(0.5, 0.70), 0.17), // ring
          [p(0.5, 0.52), p(0.5, 0.10)], // tail
        ];
      default: // straight / depart / unknown
        strokes = [
          [p(0.5, 0.08), p(0.5, 0.60)],
        ];
    }

    for (var i = 0; i < strokes.length; i++) {
      // multi-stroke arrows: index 1+ is the muted context stroke
      // (roundabout draws entry+ring+exit in order, all primary)
      final isSecondary = strokes.length > 1 &&
          i == 1 &&
          turnType != TurnType.roundabout;
      canvas.drawPath(Path()..addPolygon(strokes[i], false),
          isSecondary ? secPaint : paint);
    }

    // Arrowhead: at the end of the LAST stroke, along its final tangent.
    // (ARRIVE has none; ROUNDABOUT's exit stroke ends heading up.)
    if (turnType != TurnType.arrive) {
      _drawHead(canvas, strokes.last, s);
    }
  }

  void _drawHead(Canvas canvas, List<Offset> stroke, double s) {
    if (stroke.length < 2) return;
    final a = stroke[stroke.length - 2], b = stroke[stroke.length - 1];
    final d = b - a;
    if (d.distance < 0.001) return;
    final u = Offset(d.dx / d.distance, d.dy / d.distance);
    final h = s * 0.17;
    final tip = Offset(b.dx + u.dx * h * 0.45, b.dy + u.dy * h * 0.45);
    final back = Offset(-u.dx, -u.dy);
    Offset rot(Offset v, double ang) => Offset(
        v.dx * math.cos(ang) - v.dy * math.sin(ang),
        v.dx * math.sin(ang) + v.dy * math.cos(ang));
    final r1 = rot(back, 0.42);
    final r2 = rot(back, -0.42);
    final b1 = Offset(b.dx + r1.dx * h, b.dy + r1.dy * h);
    final b2 = Offset(b.dx + r2.dx * h, b.dy + r2.dy * h);
    canvas.drawPath(
      Path()..addPolygon([tip, b1, b2], true),
      Paint()
        ..color = color
        ..style = PaintingStyle.fill,
    );
  }

  /// Bezier through 2–5 control points, sampled into ~24 segments.
  /// (dart:ui Offset has no `*` operator — everything goes through [_mul].)
  List<Offset> _curve(Offset p0, Offset p1, Offset p2,
      [Offset? p3, Offset? p4]) {
    Offset mul(Offset v, double k) => Offset(v.dx * k, v.dy * k);
    final pts = [p0, p1, p2, if (p3 != null) p3, if (p4 != null) p4];
    final out = <Offset>[pts.first];
    const n = 24;
    for (var i = 1; i <= n; i++) {
      final t = i / n;
      final u = 1 - t;
      Offset v;
      switch (pts.length) {
        case 3:
          v = mul(pts[0], u * u) +
              mul(pts[1], 2 * u * t) +
              mul(pts[2], t * t);
        case 4:
          v = mul(pts[0], u * u * u) +
              mul(pts[1], 3 * u * u * t) +
              mul(pts[2], 3 * u * t * t) +
              mul(pts[3], t * t * t);
        default: // 5: cubic to pts[3], quadratic to pts[4]
          if (t < 0.5) {
            final t2 = t * 2, u2 = 1 - t2;
            v = mul(pts[0], u2 * u2 * u2) +
                mul(pts[1], 3 * u2 * u2 * t2) +
                mul(pts[2], 3 * u2 * t2 * t2) +
                mul(pts[3], t2 * t2 * t2);
          } else {
            final t2 = (t - 0.5) * 2, u2 = 1 - t2;
            v = mul(pts[2], u2 * u2) +
                mul(pts[3], 2 * u2 * t2) +
                mul(pts[4], t2 * t2);
          }
      }
      out.add(v);
    }
    return out;
  }

  List<Offset> _arc(Offset center, double r) {
    final out = <Offset>[];
    const n = 28;
    for (var i = 0; i <= n; i++) {
      final a = i / n * 2 * math.pi;
      out.add(center + Offset(r * math.cos(a), -r * math.sin(a)));
    }
    return out;
  }

  @override
  bool shouldRepaint(covariant ArrowPainter oldDelegate) =>
      oldDelegate.turnType != turnType;
}
