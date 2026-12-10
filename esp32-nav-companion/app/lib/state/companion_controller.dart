/// companion_controller.dart — the app's central ChangeNotifier.
///
/// Owns the BLE central, the active navigation source and the Android
/// bridges (notifications / media / telephony), and forwards events to the
/// device under the throttling rules of docs/BLE_PROTOCOL.md §2.5:
///   * NAV_TURN  — on maneuver change, or ≥ 20 m / 1 s delta, or 1 s age
///   * NAV_STATUS — on every session event
///   * MEDIA_INFO — on track/state change only
///   * MEDIA_POS — 1 Hz while playing (from the native ticker)
library;

import 'dart:async';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:shared_preferences/shared_preferences.dart';

import '../core/ble_companion.dart';
import '../core/protocol.dart';
import '../sources/api_route_sources.dart';
import '../sources/nav_source.dart';
import '../sources/notification_source.dart';
import '../sources/simulator_source.dart';

/// Media metadata snapshot from the Android MediaSession bridge.
class MediaState {
  MediaState(
      {required this.state, this.title = '', this.artist = '', this.durationS = 0, this.positionS = 0});
  final int state; // MediaPlaybackState.*
  final String title;
  final String artist;
  final int durationS;
  final int positionS;
}

/// Telephony snapshot from the Android bridge.
class CallStateInfo {
  CallStateInfo(this.state, this.number, this.name);
  final int state; // CallState.*
  final String number;
  final String name;
}

class AppSettings {
  AppSettings({
    this.mapboxToken = '',
    this.googleKey = '',
    this.destination = '',
    this.sourceKind = NavSourceKind.simulator,
    this.imperialUnits = false,
    this.clock24h = true,
    this.brightness = 60,
  });

  String mapboxToken;
  String googleKey;
  String destination;
  NavSourceKind sourceKind;
  bool imperialUnits;
  bool clock24h;
  int brightness;

  Future<void> save() async {
    final p = await SharedPreferences.getInstance();
    await p.setString('mapboxToken', mapboxToken);
    await p.setString('googleKey', googleKey);
    await p.setString('destination', destination);
    await p.setInt('sourceKind', sourceKind.index);
    await p.setBool('imperialUnits', imperialUnits);
    await p.setBool('clock24h', clock24h);
    await p.setInt('brightness', brightness);
  }

  static Future<AppSettings> load() async {
    final p = await SharedPreferences.getInstance();
    return AppSettings(
      mapboxToken: p.getString('mapboxToken') ?? '',
      googleKey: p.getString('googleKey') ?? '',
      destination: p.getString('destination') ?? '',
      sourceKind: NavSourceKind
          .values[p.getInt('sourceKind')?.clamp(0, 3) ?? 0],
      imperialUnits: p.getBool('imperialUnits') ?? false,
      clock24h: p.getBool('clock24h') ?? true,
      brightness: p.getInt('brightness') ?? 60,
    );
  }
}

class CompanionController extends ChangeNotifier {
  CompanionController() {
    _ble.logStream.listen((l) {
      _log.insert(0, '[ble] $l');
      _trimLog();
      notifyListeners();
    });
    _ble.deviceCommands.listen(_onDeviceCommand);
    _ble.deviceStatus.listen((s) {
      deviceStatus = s;
      notifyListeners();
    });

    // native bridges (Android-only; iOS streams stay silent)
    _notif = NotificationNavSource();
    _notif.updates.listen((u) {
      if (sourceKind == NavSourceKind.notification) _handleUpdate(u);
    });
    _notif.session.listen(_handleSession);

    _mediaChannelSub = const EventChannel('navcompanion/media')
        .receiveBroadcastStream()
        .listen(_onMediaEvent, onError: (dynamic _) {});
    _telChannelSub = const EventChannel('navcompanion/telephony')
        .receiveBroadcastStream()
        .listen(_onCallEvent, onError: (dynamic _) {});
  }

  // ---- singletons -------------------------------------------------------
  final BleCompanion _ble = BleCompanion();
  static const _commands = MethodChannel('navcompanion/commands');

  final List<String> _log = [];
  List<String> get log => _log;
  void _trimLog() {
    if (_log.length > 200) _log.removeRange(200, _log.length);
  }

  void info(String msg) {
    _log.insert(0, '[app] $msg');
    _trimLog();
    notifyListeners();
  }

  // ---- state exposed to UI ----------------------------------------------
  late final NotificationNavSource _notif;
  StreamSubscription? _mediaChannelSub;
  StreamSubscription? _telChannelSub;

  NavSource? _activeNav;
  NavSourceKind sourceKind = NavSourceKind.simulator;
  NavUpdate? lastUpdate;
  NavSession? lastSession;
  DeviceStatus? deviceStatus;
  MediaState media = MediaState(state: MediaPlaybackState.stopped);
  CallStateInfo? call;
  AppSettings settings = AppSettings();

  String get bleStateName => _ble.state.name;

  // ---- nav-source management ---------------------------------------------

  Future<void> loadSettings() async {
    settings = await AppSettings.load();
    sourceKind = settings.sourceKind;
    notifyListeners();
  }

  Future<void> selectSource(NavSourceKind kind) async {
    await _activeNav?.stop();
    _activeNav?.dispose();
    _activeNav = null;
    sourceKind = kind;
    settings.sourceKind = kind;
    await settings.save();
    lastUpdate = null;
    lastSession = null;
    notifyListeners();

    switch (kind) {
      case NavSourceKind.simulator:
        _activeNav = SimulatorSource();
        break;
      case NavSourceKind.notification:
        _activeNav = null; // _notif streams are always live
        _handleSession(const NavSession(
            NavState.active, NavSourceId.googleMapsSniff, 'listening…'));
        return;
      case NavSourceKind.mapbox:
        _activeNav = MapboxSource(
            apiKey: settings.mapboxToken, destination: settings.destination);
      case NavSourceKind.google:
        _activeNav = GoogleSource(
            apiKey: settings.googleKey, destination: settings.destination);
    }

    _activeNav!.updates.listen(_handleUpdate);
    _activeNav!.session.listen(_handleSession);
    info('nav source: ${kind.label}');
    await _activeNav!.start();
  }

  Future<void> reroute() async {
    if (_activeNav is ApiNavSource) {
      await (_activeNav as ApiNavSource).reroute();
      info('rerouting…');
    } else if (_activeNav != null) {
      await _activeNav!.start();
    }
  }

  // ---- NAV_TURN throttling (§2.5) -----------------------------------------

  DateTime _lastTurnSent = DateTime.fromMillisecondsSinceEpoch(0);
  NavUpdate? _lastTurnSentData;
  int _sentSeq = 0;

  void _handleUpdate(NavUpdate u) {
    lastUpdate = u;
    notifyListeners();
    if (!_ble.isConnected) return;

    final now = DateTime.now();
    final changedManeuver = _lastTurnSentData == null ||
        u.turnType != _lastTurnSentData!.turnType ||
        u.turnModifier != _lastTurnSentData!.turnModifier ||
        u.turnSeq != _lastTurnSentData!.turnSeq;
    final movedEnough = _lastTurnSentData == null ||
        (u.distanceCm - _lastTurnSentData!.distanceCm).abs() > 2000;
    final oldEnough = now.difference(_lastTurnSent).inMilliseconds >= 1000;
    final finalApproachSteps = u.distanceCm < 10000 &&
        (_lastTurnSentData == null ||
            u.distanceCm < _lastTurnSentData!.distanceCm - 1000);

    if (changedManeuver || movedEnough || oldEnough || finalApproachSteps) {
      _lastTurnSent = now;
      _lastTurnSentData = u;
      _sentSeq = (_sentSeq + 1) & 0xFFFF;
      _ble.sendNavTurn(u.toPacket());
    }
  }

  void _handleSession(NavSession s) {
    lastSession = s;
    notifyListeners();
    _ble.sendNavStatus(s.state, s.source, s.message);
  }

  // ---- media + telephony bridges -------------------------------------------

  void _onMediaEvent(dynamic event) {
    final m = event as Map;
    final newState = _mediaStateFromName((m['state'] ?? '') as String);
    final title = (m['title'] ?? '') as String;
    final artist = (m['artist'] ?? '') as String;
    final durationS = (((m['durationMs'] ?? 0) as num) / 1000).round();
    final positionS = (((m['positionMs'] ?? 0) as num) / 1000).round();

    final trackChanged =
        media.title != title || media.artist != artist || media.state != newState;
    final prev = media;
    media = MediaState(
        state: newState,
        title: title,
        artist: artist,
        durationS: durationS,
        positionS: positionS);
    notifyListeners();

    if (!_ble.isConnected) return;
    if (trackChanged) {
      _ble.sendMediaInfo(newState, durationS, positionS, title, artist);
    } else if (newState == MediaPlaybackState.playing &&
        (prev.positionS != positionS ||
            DateTime.now().difference(_lastPosSent).inMilliseconds >= 1000)) {
      _lastPosSent = DateTime.now();
      _ble.sendMediaPos(positionS, durationS);
    }
  }

  DateTime _lastPosSent = DateTime.fromMillisecondsSinceEpoch(0);

  int _mediaStateFromName(String s) => switch (s) {
        'playing' => MediaPlaybackState.playing,
        'paused' => MediaPlaybackState.paused,
        _ => MediaPlaybackState.stopped,
      };

  void _onCallEvent(dynamic event) {
    final m = event as Map;
    final state = switch ((m['state'] ?? '') as String) {
      'ringing' => CallState.ringing,
      'offhook' => CallState.active,
      _ => CallState.idle,
    };
    final number = (m['number'] ?? '') as String;
    final name = (m['name'] ?? '') as String;
    call = CallStateInfo(state, number, name);
    notifyListeners();
    if (_ble.isConnected) {
      _ble.sendCallEvent(state, number, name);
    }
  }

  // ---- device-originated commands (§10.2) ------------------------------------

  Future<void> _onDeviceCommand(DeviceCommandPacket cmd) async {
    switch (cmd.cmd) {
      case DeviceRcmd.mediaCmd:
        await _commands.invokeMethod('sendMediaButton', cmd.p0);
        info('device: media button ${cmd.p0}');
        break;
      case DeviceRcmd.callCtrl:
        if (cmd.p0 == CallAction.answer) {
          await _commands.invokeMethod('answerCall');
        } else {
          await _commands.invokeMethod('declineCall');
        }
        break;
      case DeviceRcmd.pong:
        // first pong after connect: push time + preferences (§10.1)
        await _syncSettingsToDevice();
        break;
      default:
        break;
    }
    notifyListeners();
  }

  Future<void> _syncSettingsToDevice() async {
    if (!_ble.isConnected) return;
    // local wall clock as if UTC (protocol §10.1: the device formats naively)
    final now = DateTime.now();
    final localAsUtc =
        now.millisecondsSinceEpoch ~/ 1000 + now.timeZoneOffset.inSeconds;
    await _ble.sendCmd(encodeCmdTime(localAsUtc));
    await _ble.sendCmd(encodeCmdUnits(settings.imperialUnits ? 1 : 0));
    await _ble.sendCmd(encodeCmdClock24(settings.clock24h ? 1 : 0));
    await _ble.sendCmd(encodeCmdBrightness(settings.brightness));
    info('device settings synced (time, units, brightness)');
  }

  // ---- settings mutations -----------------------------------------------------

  Future<void> setImperialUnits(bool on) async {
    settings.imperialUnits = on;
    await settings.save();
    if (_ble.isConnected) {
      await _ble.sendCmd(encodeCmdUnits(on ? 1 : 0));
    }
    notifyListeners();
  }

  Future<void> setClock24(bool on) async {
    settings.clock24h = on;
    await settings.save();
    if (_ble.isConnected) {
      await _ble.sendCmd(encodeCmdClock24(on ? 1 : 0));
    }
    notifyListeners();
  }

  Future<void> setBrightness(int pct) async {
    settings.brightness = pct.clamp(0, 100);
    await settings.save();
    if (_ble.isConnected) {
      await _ble.sendCmd(encodeCmdBrightness(settings.brightness));
    }
    notifyListeners();
  }

  Future<void> setApiKeys({String? mapbox, String? google}) async {
    if (mapbox != null) settings.mapboxToken = mapbox;
    if (google != null) settings.googleKey = google;
    await settings.save();
    notifyListeners();
  }

  Future<void> setDestination(String dest) async {
    settings.destination = dest;
    await settings.save();
    notifyListeners();
  }

  Future<void> showScreenOnDevice(int screen) async {
    if (_ble.isConnected) {
      await _ble.sendCmd(encodeCmdShowScreen(screen));
    }
  }

  // ---- BLE lifecycle ------------------------------------------------------------

  Future<bool> connectDevice() async {
    final d = await _ble.scan();
    if (d == null) return false;
    final ok = await _ble.connect(d);
    if (ok) {
      await _ble.sendCmd(encodeCmdPing());
      if (media.state != MediaPlaybackState.stopped) {
        await _ble.sendMediaInfo(media.state, media.durationS,
            media.positionS, media.title, media.artist);
      }
    }
    notifyListeners();
    return ok;
  }

  Future<void> disconnectDevice() async {
    await _ble.disconnect();
    notifyListeners();
  }

  /// Manual NAV_TURN for the packet lab: bypasses throttling, direct send.
  Future<bool> sendManualTurn(NavTurnPacket t) {
    return _ble.sendNavTurn(t);
  }

  @override
  void dispose() {
    _activeNav?.dispose();
    _mediaChannelSub?.cancel();
    _telChannelSub?.cancel();
    _notif.dispose();
    _ble.disconnect();
    super.dispose();
  }
}
