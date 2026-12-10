/// simulator_source.dart — canned route played back for bench testing.
///
/// No GPS, no API keys, no internet: a repeating route of legs with
/// realistic speeds, distance countdown, "then" preview and ETA-to-destination.
/// Great for verifying the device rendering without leaving the desk.
library;

import 'dart:async';

import '../core/protocol.dart';
import 'nav_source.dart';

class _Leg {
  const _Leg(this.street, this.turnType, this.turnModifier, this.lengthM,
      this.speedKmh);
  final String street;       // street you turn ONTO at the end of this leg
  final int turnType;        // maneuver at the end of this leg
  final int turnModifier;    // roundabout exit count
  final double lengthM;      // leg length
  final double speedKmh;     // cruising speed on this leg
}

/// A short, realistic city route: right, straight, roundabout, left,
/// slight left, merge, u-turn, arrive.
const List<_Leg> _legs = [
  _Leg('Main Street', TurnType.right, 0, 800, 48),
  _Leg('Market Road', TurnType.straight, 0, 1200, 60),
  _Leg('Market Road', TurnType.roundabout, 2, 400, 35),
  _Leg('Oak Avenue', TurnType.left, 0, 900, 45),
  _Leg('Elm Court', TurnType.slightLeft, 0, 350, 40),
  _Leg('Elm Court', TurnType.mergeLeft, 0, 700, 65),
  _Leg('Riverside Drive', TurnType.uturnLeft, 0, 500, 30),
  _Leg('Riverside Drive', TurnType.arrive, 0, 250, 20),
];

class SimulatorSource implements NavSource {
  SimulatorSource();

  final _upd = StreamController<NavUpdate>.broadcast();
  final _ses = StreamController<NavSession>.broadcast();
  Timer? _timer;
  int _leg = 0;
  double _done = 0; // meters covered on the current leg
  DateTime _started = DateTime.now();
  int _turnSeq = 0;
  bool _running = false;

  @override
  String get name => 'Simulator';

  @override
  String get status => _running
      ? 'leg ${_leg + 1}/${_legs.length} · loop $_loop'
      : 'stopped';

  int _loop = 1;

  @override
  Stream<NavUpdate> get updates => _upd.stream;

  @override
  Stream<NavSession> get session => _ses.stream;

  @override
  Future<void> start() async {
    if (_running) return;
    _running = true;
    _started = DateTime.now();
    _leg = 0;
    _done = 0;
    _turnSeq = 0;
    _ses.add(NavSession(NavState.active, NavSourceId.simulator,
        'Simulated route (loop $_loop)'));
    _timer = Timer.periodic(const Duration(seconds: 1), (_) => _tick());
    _tick(); // immediate first update
  }

  void _tick() {
    if (!_running) return;
    final leg = _legs[_leg];
    final remainM = leg.lengthM - _done;
    final nextLeg = _legs[(_leg + 1) % _legs.length];

    final distanceCm = (remainM * 100).round();
    final speed = _wobbleSpeed(leg.speedKmh);
    final speedCmS = speed * 100000 / 3600;

    // eta to turn: time until maneuver point
    final etaToTurn = speedCmS > 0 ? (distanceCm / speedCmS).round() : 0;

    // eta to destination: sum of remaining legs at their speeds
    double remainingS = remainM / (leg.speedKmh / 3.6);
    for (int i = _leg + 1; i < _legs.length; i++) {
      remainingS += _legs[i].lengthM / (_legs[i].speedKmh / 3.6);
    }

    _upd.add(NavUpdate(
      turnType: leg.turnType,
      turnModifier: leg.turnModifier,
      distanceCm: distanceCm,
      etaToTurnS: etaToTurn,
      etaDestMin: (remainingS / 60).round(),
      speedKmhX10: (speed * 10).round(),
      street: leg.street,
      nextType: nextLeg.turnType,
      nextModifier: nextLeg.turnModifier,
      turnSeq: _turnSeq,
    ));

    // advance along the leg; 3x speed-up when the leg is long so a full
    // loop stays interesting (~4 min)
    _done += speed / 3.6 * 3;
    if (_done >= leg.lengthM) {
      if (_leg == _legs.length - 1) {
        _ses.add(const NavSession(NavState.arrived, NavSourceId.simulator,
            'Arrived (simulated)'));
        _loop++;
        _leg = 0;
        _turnSeq = (_turnSeq + 1) & 0xFF;
        _ses.add(NavSession(NavState.active, NavSourceId.simulator,
            'Simulated route (loop $_loop)'));
      } else {
        _leg++;
        _turnSeq = (_turnSeq + 1) & 0xFF;
      }
      _done = 0;
    }
  }

  double _wobbleSpeed(double base) {
    final t = DateTime.now().difference(_started).inMilliseconds / 1000;
    final w = base + 6 * (0.6 * t / 30 - 1).abs() + (t % 7) * 0.2;
    return w.clamp(15.0, 110.0);
  }

  @override
  Future<void> stop() async {
    _running = false;
    _timer?.cancel();
    _timer = null;
    _ses.add(const NavSession(NavState.stopped, NavSourceId.simulator));
  }

  @override
  void dispose() {
    stop();
    _upd.close();
    _ses.close();
  }
}
