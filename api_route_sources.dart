/// api_route_sources.dart — GPS-follow navigation from routing REST APIs.
///
/// Two sources share one "follower" engine:
///   * [MapboxSource]  — Mapbox Directions v5 + (optional) Geocoding v6
///   * [GoogleSource] — Google Directions API
///
/// How it works: on the first GPS fix (or after a reroute) the route is
/// fetched once; after that, every GPS fix only advances the current step
/// pointer and computes the distance to the next maneuver point (haversine,
/// [distanceCm]) — no further API calls while on-route. Step advance:
/// within 40 m of the maneuver point, or three consecutive fixes moving
/// AWAY from it (passed the junction). Rerouting is explicit (the app UI
/// exposes a Re-route action; off-route auto-detection would need a
/// map-matching API).
library;

import 'dart:async';
import 'dart:convert';

import 'package:geolocator/geolocator.dart';
import 'package:http/http.dart' as http;

import '../core/protocol.dart';
import 'nav_source.dart';

/// One step of a route: the maneuver at its END plus the street to turn onto.
class RouteStep {
  RouteStep(this.lat, this.lon, this.turnType, this.turnModifier, this.street,
      this.lengthM, this.durationS);
  final double lat, lon;
  final int turnType;
  final int turnModifier;
  final String street;
  final double lengthM;
  final double durationS;
}

/// Shared follower: fetch once, then track GPS against the step list.
abstract class ApiNavSource implements NavSource {
  ApiNavSource({required this.apiKey, required this.destination});

  /// API key (Mapbox token / Google key) — from settings screen.
  String apiKey;
  /// Destination: "lat,lon" or free text (geocoded when the API supports it).
  String destination;

  final _upd = StreamController<NavUpdate>.broadcast();
  final _ses = StreamController<NavSession>.broadcast();
  StreamSubscription<Position>? _posSub;
  Timer? _ticker;

  List<RouteStep> _steps = [];
  int _step = 0;
  int _turnSeq = 0;
  Position? _lastPos;
  int _awayCount = 0;
  double _lastManeuverDist = 1e12;
  double _routeDistanceM = 0;
  bool _running = false;
  bool _fetching = false;

  bool get hasKey => apiKey.trim().isNotEmpty;

  // ---- subclass responsibilities -------------------------------------------

  @override
  String get name;

  /// Fetch [steps], total distance (m) and total duration (s) for the route
  /// from [from] to [destination]. Throws with a human message on failure.
  Future<(List<RouteStep>, double, double)> fetchRoute(Position from);

  int get sourceId;

  // ---- NavSource ----------------------------------------------------------

  @override
  Stream<NavUpdate> get updates => _upd.stream;

  @override
  Stream<NavSession> get session => _ses.stream;

  @override
  String get status => _steps.isEmpty
      ? 'no route'
      : 'step ${_step + 1}/${_steps.length} · '
          '${(_routeDistanceM / 1000).toStringAsFixed(1)} km route';

  @override
  Future<void> start() async {
    if (_running) return;
    _running = true;
    final perm = await Geolocator.requestPermission();
    if (perm == LocationPermission.denied ||
        perm == LocationPermission.deniedForever) {
      _ses.add(NavSession(NavState.offRoute, sourceId,
          'Location permission denied'));
      await stop();
      return;
    }
    _ses.add(NavSession(NavState.active, sourceId, destination));
    _posSub = Geolocator.getPositionStream(
      locationSettings: const LocationSettings(
        accuracy: LocationAccuracy.bestForNavigation,
        distanceFilter: 5,
      ),
    ).listen(_onPosition, onError: (Object e) {
      _ses.add(NavSession(NavState.rerouting, sourceId, 'GPS error: $e'));
    });
    _ticker = Timer.periodic(const Duration(seconds: 1), (_) => _tick());
  }

  Future<void> reroute() async {
    _steps = [];
    _step = 0;
    if (_lastPos != null) {
      await _maybeFetchRoute(_lastPos!);
    }
  }

  @override
  Future<void> stop() async {
    _running = false;
    await _posSub?.cancel();
    _posSub = null;
    _ticker?.cancel();
    _ticker = null;
    _ses.add(NavSession(NavState.stopped, sourceId));
  }

  @override
  void dispose() {
    stop();
    _upd.close();
    _ses.close();
  }

  // ---- engine ---------------------------------------------------------------

  Future<void> _maybeFetchRoute(Position pos) async {
    if (_fetching || _steps.isNotEmpty) return;
    _fetching = true;
    try {
      final (steps, dist, dur) = await fetchRoute(pos);
      _steps = steps;
      _routeDistanceM = dist;
      _step = 0;
      _turnSeq = 0;
      _awayCount = 0;
      _lastManeuverDist = 1e12;
      _ses.add(NavSession(NavState.active, sourceId,
          '${steps.length} steps · ${(dist / 1000).toStringAsFixed(1)} km'));
    } catch (e) {
      _ses.add(NavSession(
          NavState.rerouting, sourceId, 'route fetch failed: $e'));
    } finally {
      _fetching = false;
    }
  }

  Future<void> _onPosition(Position pos) async {
    _lastPos = pos;
    await _maybeFetchRoute(pos);
  }

  void _tick() {
    final pos = _lastPos;
    if (pos == null || _steps.isEmpty) return;
    final step = _steps[_step];

    final distCm = distanceCm(pos.latitude, pos.longitude, step.lat, step.lon);
    final distM = distCm / 100;

    // step advance: within 40 m of the maneuver, or past it (moving away
    // for 3 consecutive fixes)
    if (distM < 40) {
      _advanceStep();
      return;
    }
    if (distM > _lastManeuverDist + 4) {
      _awayCount++;
      if (_awayCount >= 3) {
        _advanceStep();
        return;
      }
    } else {
      _awayCount = 0;
    }
    _lastManeuverDist = distM;

    // ETA to destination: route duration minus the durations of the
    // steps we already consumed (good enough while on-route)
    double remainingS = 0;
    for (int i = _step; i < _steps.length; i++) {
      remainingS += _steps[i].durationS;
    }
    final etaToTurn =
        pos.speed > 0.5 ? (distM / pos.speed).round() : 0;

    _upd.add(NavUpdate(
      turnType: step.turnType,
      turnModifier: step.turnModifier,
      distanceCm: distCm.round(),
      etaToTurnS: etaToTurn,
      etaDestMin: remainingS > 0 ? (remainingS / 60).round() : null,
      speedKmhX10: (pos.speed * 3.6 * 10).round(),
      street: step.street,
      nextType: _step + 1 < _steps.length ? _steps[_step + 1].turnType : null,
      nextModifier:
          _step + 1 < _steps.length ? _steps[_step + 1].turnModifier : 0,
      turnSeq: _turnSeq,
    ));
  }

  void _advanceStep() {
    if (_step < _steps.length - 1) {
      _step++;
      _turnSeq = (_turnSeq + 1) & 0xFF;
    } else {
      _upd.add(NavUpdate(
        turnType: TurnType.arrive,
        distanceCm: 0,
        etaToTurnS: 0,
        street: 'destination',
        turnSeq: _turnSeq,
      ));
      _ses.add(NavSession(NavState.arrived, sourceId, destination));
    }
    _awayCount = 0;
    _lastManeuverDist = 1e12;
  }
}

// ---------------------------------------------------------------------------
// Mapbox Directions v5
// ---------------------------------------------------------------------------

class MapboxSource extends ApiNavSource {
  MapboxSource({required super.apiKey, required super.destination});

  @override
  String get name => 'Mapbox';

  @override
  int get sourceId => NavSourceId.mapbox;

  @override
  Future<(List<RouteStep>, double, double)> fetchRoute(Position from) async {
    if (!hasKey) {
      throw Exception('Mapbox token missing (Settings)');
    }
    var dest = destination.trim();
    // free text -> geocode (Geocoding v6)
    final ll = RegExp(r'^(-?\d+(\.\d+)?),\s*(-?\d+(\.\d+)?)$').firstMatch(dest);
    double destLat, destLon;
    if (ll != null) {
      destLat = double.parse(ll.group(1)!);
      destLon = double.parse(ll.group(3)!);
    } else {
      final geo = await http.get(Uri.parse(
          'https://api.mapbox.com/search/geocode/v6/forward'
          '?q=${Uri.encodeQueryComponent(dest)}&limit=1'
          '&access_token=$apiKey'));
      if (geo.statusCode != 200) {
        throw Exception('geocoding HTTP ${geo.statusCode}');
      }
      final gj = jsonDecode(geo.body) as Map<String, dynamic>;
      final feats = gj['features'] as List;
      if (feats.isEmpty) throw Exception('destination not found');
      final c = (feats.first as Map)['geometry']['properties']['coordinates']
          as List;
      destLon = (c.first as num).toDouble();
      destLat = (c.last as num).toDouble();
    }

    final uri = Uri.parse(
        'https://api.mapbox.com/directions/v5/mapbox/driving/'
        '${from.longitude},${from.latitude};$destLon,$destLat'
        '?steps=true&overview=false&access_token=$apiKey');
    final res = await http.get(uri);
    if (res.statusCode != 200) {
      throw Exception('Directions HTTP ${res.statusCode}');
    }
    final body = jsonDecode(res.body) as Map<String, dynamic>;
    final routes = body['routes'] as List;
    if (routes.isEmpty) throw Exception('no route found');
    final route = routes.first as Map<String, dynamic>;
    final legs = route['legs'] as List;
    if (legs.isEmpty) throw Exception('route has no legs');

    final steps = <RouteStep>[];
    for (final rawStep in (legs.first as Map)['steps'] as List) {
      final s = rawStep as Map<String, dynamic>;
      final man = s['maneuver'] as Map<String, dynamic>;
      final loc = (man['location'] as List);
      final street = (s['name'] as String? ?? '').trim();
      final (type, mod) = _mapManeuver(
          man['type'] as String, man['modifier'] as String?,
          man['exit'] as int?);
      steps.add(RouteStep(
        (loc.last as num).toDouble(),
        (loc.first as num).toDouble(),
        type,
        mod,
        street,
        (s['distance'] as num).toDouble(),
        (s['duration'] as num).toDouble(),
      ));
    }
    return (
      steps,
      (route['distance'] as num).toDouble(),
      (route['duration'] as num).toDouble(),
    );
  }

  /// Mapbox maneuver type+modifier -> (TurnType, modifier).
  static (int, int) _mapManeuver(String type, String? modifier, int? exit) {
    switch (type) {
      case 'depart':
        return (TurnType.depart, 0);
      case 'arrive':
      case 'end of road':
        return (TurnType.arrive, 0);
      case 'roundabout':
      case 'rotary':
      case 'roundabout turn':
      case 'exit roundabout':
      case 'exit rotary':
        return (TurnType.roundabout, (exit ?? 1).clamp(1, 15));
    }
    final m = modifier ?? 'straight';
    final right = m.contains('right');
    switch (m) {
      case 'uturn':
        return right ? (TurnType.uturnRight, 0) : (TurnType.uturnLeft, 0);
      case 'slight left':
        return (TurnType.slightLeft, 0);
      case 'slight right':
        return (TurnType.slightRight, 0);
      case 'sharp left':
        return (TurnType.sharpLeft, 0);
      case 'sharp right':
        return (TurnType.sharpRight, 0);
      case 'left':
      case 'right':
        final base = right ? TurnType.right : TurnType.left;
        if (type == 'fork') {
          return (right ? TurnType.forkRight : TurnType.forkLeft, 0);
        }
        if (type == 'merge') {
          return (right ? TurnType.mergeRight : TurnType.mergeLeft, 0);
        }
        if (type == 'on ramp') {
          return (right ? TurnType.rampRight : TurnType.rampLeft, 0);
        }
        return (base, 0);
      default:
        return (TurnType.straight, 0);
    }
  }
}

// ---------------------------------------------------------------------------
// Google Directions API
// ---------------------------------------------------------------------------

class GoogleSource extends ApiNavSource {
  GoogleSource({required super.apiKey, required super.destination});

  @override
  String get name => 'Google Directions';

  @override
  int get sourceId => NavSourceId.googleDirections;

  @override
  Future<(List<RouteStep>, double, double)> fetchRoute(Position from) async {
    if (!hasKey) {
      throw Exception('Google API key missing (Settings)');
    }
    final uri = Uri.parse(
        'https://maps.googleapis.com/maps/api/directions/json'
        '?origin=${from.latitude},${from.longitude}'
        '&destination=${Uri.encodeQueryComponent(destination.trim())}'
        '&mode=driving&key=$apiKey');
    final res = await http.get(uri);
    if (res.statusCode != 200) {
      throw Exception('Directions HTTP ${res.statusCode}');
    }
    final body = jsonDecode(res.body) as Map<String, dynamic>;
    if (body['status'] != 'OK') {
      throw Exception('Directions ${body['status']}');
    }
    final leg =
        (((body['routes'] as List).first as Map)['legs'] as List).first
            as Map<String, dynamic>;

    final steps = <RouteStep>[];
    for (final rawStep in (leg['steps'] as List)) {
      final s = rawStep as Map<String, dynamic>;
      final end = s['end_location'] as Map<String, dynamic>;
      final (type, mod) = _mapManeuver(s['maneuver'] as String?);
      // street name: Google gives no clean per-step street field; strip the
      // "onto <b>X</b>" from the instruction HTML.
      final html = s['html_instructions'] as String? ?? '';
      final street = _streetFromHtml(html);
      steps.add(RouteStep(
        (end['lat'] as num).toDouble(),
        (end['lng'] as num).toDouble(),
        type,
        mod,
        street,
        ((s['distance'] as Map)['value'] as num).toDouble(),
        ((s['duration'] as Map)['value'] as num).toDouble(),
      ));
    }
    return (
      steps,
      ((leg['distance'] as Map)['value'] as num).toDouble(),
      ((leg['duration'] as Map)['value'] as num).toDouble(),
    );
  }

  static (int, int) _mapManeuver(String? m) {
    switch (m) {
      case 'turn-slight-left':
        return (TurnType.slightLeft, 0);
      case 'turn-left':
        return (TurnType.left, 0);
      case 'turn-sharp-left':
        return (TurnType.sharpLeft, 0);
      case 'turn-slight-right':
        return (TurnType.slightRight, 0);
      case 'turn-right':
        return (TurnType.right, 0);
      case 'turn-sharp-right':
        return (TurnType.sharpRight, 0);
      case 'uturn-left':
        return (TurnType.uturnLeft, 0);
      case 'uturn-right':
        return (TurnType.uturnRight, 0);
      case 'roundabout-left':
      case 'roundabout-right':
        return (TurnType.roundabout, 0);
      case 'fork-left':
        return (TurnType.forkLeft, 0);
      case 'fork-right':
        return (TurnType.forkRight, 0);
      case 'merge-left':
        return (TurnType.mergeLeft, 0);
      case 'merge-right':
        return (TurnType.mergeRight, 0);
      case 'ramp-left':
        return (TurnType.rampLeft, 0);
      case 'ramp-right':
        return (TurnType.rampRight, 0);
      case 'straight':
        return (TurnType.straight, 0);
      default:
        return (TurnType.straight, 0);
    }
  }

  static String _streetFromHtml(String html) {
    // "Turn <b>right</b> onto <b>Main St</b>" -> "Main St"
    final onto = RegExp(r'onto\s+<b>(.*?)</b>', caseSensitive: false)
        .firstMatch(html);
    if (onto != null) return onto.group(1)!;
    // fall back to the tail after the last <b>…</b>
    final m = RegExp(r'<b>(.*?)</b>').allMatches(html);
    if (m.isNotEmpty) return m.last.group(1)!;
    return '';
  }
}
