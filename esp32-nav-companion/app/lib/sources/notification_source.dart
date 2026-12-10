/// notification_source.dart — Android: turn data sniffed from Google Maps /
/// Waze navigation notifications.
///
/// Kotlin side (app/android/.../NotificationSnifferService.kt) forwards every
/// notification of the known nav apps over an EventChannel; this side parses
/// them heuristically: distance from the title, maneuver + street from the
/// text ("In 250 m" / "Turn left onto Main Street").
///
/// Heuristic by design: the notification payloads are not a stable API and
/// differ per app version/language. The keyword table below covers English;
/// add patterns for your language in [maneuverFromText]. Everything that
/// fails to parse is dropped (never sent to the device).
library;

import 'dart:async';

import 'package:flutter/services.dart';

import '../core/protocol.dart';
import 'nav_source.dart';

/// Raw notification as forwarded by NotificationSnifferService.kt.
class SniffedNotification {
  SniffedNotification(this.pkg, this.title, this.text, this.bigText);
  final String pkg;
  final String title;
  final String text;
  final String bigText;
}

class NotificationNavSource implements NavSource {
  static const _channel = EventChannel('navcompanion/notifications');

  NotificationNavSource() {
    _sub = _channel.receiveBroadcastStream().listen(_onEvent,
        onError: (dynamic e) {
      // '$e' is interpolated, so this NavSession cannot be const
      _ses.add(NavSession(
          NavState.rerouting, NavSourceId.googleMapsSniff, 'bridge: $e'));
    });
  }

  StreamSubscription? _sub;
  Timer? _stopTimer;

  final _upd = StreamController<NavUpdate>.broadcast();
  final _ses = StreamController<NavSession>.broadcast();

  String _currentApp = '';
  DateTime _lastNotif = DateTime.fromMillisecondsSinceEpoch(0);
  int _reportedSource = NavSourceId.googleMapsSniff;

  @override
  String get name => 'Notification sniffer';

  @override
  String get status => _currentApp.isEmpty
      ? 'waiting for Google Maps / Waze navigation…'
      : 'sniffing ${_appLabel(_currentApp)}';

  static String _appLabel(String pkg) {
    if (pkg.contains('waze')) return 'Waze';
    if (pkg.contains('maps')) return 'Google Maps';
    return pkg;
  }

  @override
  Stream<NavUpdate> get updates => _upd.stream;

  @override
  Stream<NavSession> get session => _ses.stream;

  @override
  Future<void> start() async {
    _currentApp = '';
    _ses.add(const NavSession(
        NavState.active, NavSourceId.googleMapsSniff, 'listening…'));
    // If notifications stop for > 20 s, consider the session over.
    _stopTimer?.cancel();
    _stopTimer = Timer.periodic(const Duration(seconds: 5), (_) {
      final idle = DateTime.now().difference(_lastNotif).inSeconds;
      if (_currentApp.isNotEmpty && idle > 20) {
        _currentApp = '';
        _ses.add(const NavSession(
            NavState.stopped, NavSourceId.googleMapsSniff));
      }
    });
  }

  @override
  Future<void> stop() async {
    _stopTimer?.cancel();
    _stopTimer = null;
    _currentApp = '';
    _ses.add(const NavSession(
        NavState.stopped, NavSourceId.googleMapsSniff));
  }

  void _onEvent(dynamic event) {
    final map = event as Map;
    final pkg = (map['pkg'] ?? '') as String;
    final title = (map['title'] ?? '') as String;
    final text = (map['text'] ?? '') as String;
    final bigText = (map['bigText'] ?? '') as String;
    final notif = SniffedNotification(pkg, title, text, bigText);

    final update = parse(notif);
    if (update == null) return;

    if (_currentApp != pkg) {
      _currentApp = pkg;
      _reportedSource =
          pkg.contains('waze') ? NavSourceId.wazeSniff : NavSourceId.googleMapsSniff;
      _ses.add(NavSession(NavState.active, _reportedSource,
          'sniffing ${_appLabel(pkg)}'));
    }
    _lastNotif = DateTime.now();
    _upd.add(update);
  }

  // ---------------------------------------------------------------------------
  // Heuristic parser
  // ---------------------------------------------------------------------------

  /// Parse one notification into a [NavUpdate]; null when it carries no
  /// recognizable turn instruction.
  static NavUpdate? parse(SniffedNotification n) {
    final combined = '${n.title} ${n.text} ${n.bigText}';
    final turn = maneuverFromText(combined);
    final distance = distanceFromText(combined);
    if (turn == null && distance == null) return null; // no nav content
    // distance-only refresh (notification title "250 m", same turn) keeps
    // the previous maneuver: the device counts down what it already shows.
    final street = streetFromText(n.text.isNotEmpty ? n.text : n.bigText);
    return NavUpdate(
      turnType: turn ?? TurnType.straight,
      distanceCm: distance ?? 0,
      street: street,
      turnSeq: 0,
    );
  }

  /// "In 250 m", "in 1,2 km", "350 ft" -> centimetres.
  static int? distanceFromText(String s) {
    final m = RegExp(
            r'(\d+(?:[.,]\d+)?)\s*(km|m|ft|mi(?:les)?|м|км)\b',
            caseSensitive: false)
        .firstMatch(s);
    if (m == null) return null;
    final v = double.tryParse(m.group(1)!.replaceAll(',', '.')) ?? 0;
    switch (m.group(2)!.toLowerCase()) {
      case 'km':
      case 'км':
        return (v * 100000).round();
      case 'm':
      case 'м':
        return (v * 100).round();
      case 'ft':
        return (v * 30.48).round();
      default:
        return (v * 160934.4).round(); // miles
    }
  }

  /// "Turn left onto Main St" -> ([TurnType.left], "Main St").
  static (int, String)? _turnAndStreet(String s) {
    // order matters: longest patterns first
    const patterns = <String, int>{
      'sharp left': TurnType.sharpLeft,
      'sharp right': TurnType.sharpRight,
      'slight left': TurnType.slightLeft,
      'slight right': TurnType.slightRight,
      'u-turn': TurnType.uturnLeft,
      'turn left': TurnType.left,
      'turn right': TurnType.right,
      'keep left': TurnType.slightLeft,
      'keep right': TurnType.slightRight,
      'exit left': TurnType.rampLeft,
      'exit right': TurnType.rampRight,
      'merge left': TurnType.mergeLeft,
      'merge right': TurnType.mergeRight,
      'fork left': TurnType.forkLeft,
      'fork right': TurnType.forkRight,
      'left onto': TurnType.left,
      'right onto': TurnType.right,
      'at the roundabout take the': TurnType.roundabout,
      'roundabout': TurnType.roundabout,
    };
    final lower = s.toLowerCase();
    for (final p in patterns.entries) {
      if (lower.contains(p.key)) {
        final onto = RegExp('(?:onto|on|take)\\s+([^,.;]+)',
                caseSensitive: false)
            .firstMatch(s);
        return (p.value, onto?.group(1)?.trim() ?? '');
      }
    }
    return null;
  }

  static int? maneuverFromText(String s) => _turnAndStreet(s)?.$1;

  static String streetFromText(String s) => _turnAndStreet(s)?.$2 ?? '';

  @override
  void dispose() {
    _sub?.cancel();
    _stopTimer?.cancel();
    _upd.close();
    _ses.close();
  }
}
