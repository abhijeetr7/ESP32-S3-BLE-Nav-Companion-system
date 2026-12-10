/// nav_source.dart — data model + interface every navigation source shares.
///
/// Sources (see docs/ARCHITECTURE.md):
///   * [NavSourceKind.simulator]    – bench testing, no GPS / no API keys
///   * [NavSourceKind.notification] – Android: Google Maps / Waze sniffer
///   * [NavSourceKind.mapbox]       – Mapbox Directions REST + GPS follow
///   * [NavSourceKind.google]       – Google Directions REST + GPS follow
library;

import 'dart:math' as math;

import '../core/protocol.dart';

enum NavSourceKind {
  simulator('Simulator', NavSourceId.simulator),
  notification('Notification sniffer', NavSourceId.googleMapsSniff),
  mapbox('Mapbox Directions', NavSourceId.mapbox),
  google('Google Directions', NavSourceId.googleDirections);

  const NavSourceKind(this.label, this.sourceId);
  final String label;
  final int sourceId;
}

/// The turn the driver needs NOW — a straight mapping of NAV_TURN (§5.1).
class NavUpdate {
  NavUpdate({
    required this.turnType,
    this.turnModifier = 0,
    required this.distanceCm,
    this.etaToTurnS = 0,
    this.etaDestMin,
    this.speedKmhX10 = 0,
    this.street = '',
    this.nextType,
    this.nextModifier = 0,
    this.turnSeq = 0,
  });

  final int turnType;
  final int turnModifier;
  final int distanceCm;
  final int etaToTurnS;
  final int? etaDestMin;
  final int speedKmhX10;
  final String street;
  final int? nextType;
  final int nextModifier;
  final int turnSeq;

  NavTurnPacket toPacket() => NavTurnPacket(
        turnType: turnType,
        turnModifier: turnModifier,
        distanceCm: distanceCm,
        etaToTurnS: etaToTurnS,
        etaDestMin: etaDestMin,
        speedKmhX10: speedKmhX10,
        street: street,
        nextType: nextType,
        nextModifier: nextModifier,
        turnSeq: turnSeq,
      );
}

/// NAV_STATUS data (§5.2).
class NavSession {
  const NavSession(this.state, this.source, [this.message = '']);
  final int state;
  final int source;
  final String message;
}

/// Abstract navigation source.
abstract class NavSource {
  String get name;

  /// Turn updates; the controller throttles + forwards them to the device.
  Stream<NavUpdate> get updates;

  /// Session lifecycle events (started / stopped / rerouting / …).
  Stream<NavSession> get session;

  Future<void> start();
  Future<void> stop();

  /// Free-form status for the home screen (e.g. "3 sats · route 12 km").
  String get status;

  void dispose() {}
}

/// Haversine distance in cm — used by the API sources to compute the
/// distance to the next maneuver point.
double distanceCm(double lat1, double lon1, double lat2, double lon2) {
  const r = 6371000.0; // earth radius, m
  final dLat = (lat2 - lat1) * math.pi / 180;
  final dLon = (lon2 - lon1) * math.pi / 180;
  final a = math.sin(dLat / 2) * math.sin(dLat / 2) +
      math.sin(dLon / 2) *
          math.sin(dLon / 2) *
          math.cos(lat1 * math.pi / 180) *
          math.cos(lat2 * math.pi / 180);
  return 2 * r * math.atan2(math.sqrt(a), math.sqrt(1 - a)) * 100;
}
