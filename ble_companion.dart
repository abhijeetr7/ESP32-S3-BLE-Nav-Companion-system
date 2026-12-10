// ble_companion.dart — BLE central role: connect, MTU, subscribe, write.
//
// Wraps flutter_blue_plus for the profile of docs/BLE_PROTOCOL.md:
//  * scan by service UUID (the device advertises it)
//  * connect -> request MTU 185 -> discover -> subscribe notifications
//  * write framed packets with "write without response" (fast path) and
//    automatic fallback to "write with response"
import 'dart:async';
import 'dart:typed_data';

import 'package:flutter_blue_plus/flutter_blue_plus.dart';

import 'protocol.dart';

/// Connection lifecycle states surfaced to the UI.
enum BleState { disconnected, scanning, connecting, connected, disconnecting }

/// One log line of BLE traffic (shown in the app home screen).
class BleLogLine {
  BleLogLine(this.time, this.text, {this.error = false});
  final DateTime time;
  final String text;
  final bool error;
  String get hhmmss =>
      '${time.hour.toString().padLeft(2, '0')}:'
      '${time.minute.toString().padLeft(2, '0')}:'
      '${time.second.toString().padLeft(2, '0')}';
}

class BleCompanion extends Stream<String> /* see log() */ {
  BleCompanion();

  BluetoothDevice? _device;
  BluetoothCharacteristic? _chNav;
  BluetoothCharacteristic? _chCall;
  BluetoothCharacteristic? _chMedia;
  BluetoothCharacteristic? _chCmd;
  BluetoothCharacteristic? _chMediaCmd;
  BluetoothCharacteristic? _chStatus;

  StreamSubscription? _deviceStateSub;
  StreamSubscription? _mcmdSub;
  StreamSubscription? _statusSub;

  final _logCtl = StreamController<BleLogLine>.broadcast();
  Stream<BleLogLine> get logStream => _logCtl.stream;

  final _statusCtl = StreamController<DeviceStatus?>.broadcast();
  final _rcmdCtl = StreamController<DeviceCommandPacket>.broadcast();

  /// Decoded CMD_FROM_DEVICE packets (media buttons, call control, pong).
  Stream<DeviceCommandPacket> get deviceCommands => _rcmdCtl.stream;

  /// Latest DeviceStatus block (§7).
  Stream<DeviceStatus?> get deviceStatus => _statusCtl.stream;

  BleState state = BleState.disconnected;
  int mtu = 23;

  // Per-type SEQ counters (§3).
  int _seqNav = 0, _seqCall = 0, _seqMedia = 0, _seqCmd = 0;

  bool get isConnected => state == BleState.connected;

  void _log(String s, {bool error = false}) =>
      _logCtl.add(BleLogLine(DateTime.now(), s, error: error));

  // -------------------------------------------------------------------------
  // connect / disconnect
  // -------------------------------------------------------------------------

  /// Scan up to [timeout]s for a device advertising the companion service.
  Future<BluetoothDevice?> scan({int timeout = 6}) async {
    state = BleState.scanning;
    _log('scanning for NavCompanion…');
    final guid = Guid(ProtoUuids.service);
    await FlutterBluePlus.startScan(
      withServices: [guid],
      timeout: Duration(seconds: timeout),
    );
    final found =
        FlutterBluePlus.lastScanResults.where((r) => r.advertisementData
            .serviceUuids
            .contains(guid)).toList();
    if (found.isEmpty) {
      _log('no device found', error: true);
      state = BleState.disconnected;
      return null;
    }
    return found.first.device;
  }

  /// Connect and bring the whole profile up. Returns true on success.
  Future<bool> connect(BluetoothDevice device) async {
    if (state == BleState.connected || state == BleState.connecting) {
      return state == BleState.connected;
    }
    state = BleState.connecting;
    _log('connecting to ${device.platformName}');
    try {
      await device.connect(autoConnect: false);
      try {
        await device.requestMtu(185);
      } catch (_) {
        // some stacks reject explicit exchange; iOS negotiates automatically
      }
      mtu = device.mtuNow;
      if (mtu < 89) {
        _log('ATT MTU too small ($mtu < 89) — packets may not fit',
            error: true);
      }
      _log('connected, MTU $mtu');

      final services = await device.discoverServices();
      for (final svc in services) {
        for (final ch in svc.characteristics) {
          final uuid = ch.uuid.toString().toLowerCase();
          if (uuid == ProtoUuids.navData) _chNav = ch;
          if (uuid == ProtoUuids.callData) _chCall = ch;
          if (uuid == ProtoUuids.mediaInfo) _chMedia = ch;
          if (uuid == ProtoUuids.deviceCmd) _chCmd = ch;
          if (uuid == ProtoUuids.mediaCommand) _chMediaCmd = ch;
          if (uuid == ProtoUuids.deviceStatus) _chStatus = ch;
        }
      }
      if (_chNav == null || _chMediaCmd == null) {
        throw Exception('companion service not found');
      }

      _mcmdSub?.cancel();
      _mcmdSub = _chMediaCmd!.onValueReceived.listen(_onRcmd);
      await _chMediaCmd!.setNotifyValue(true);

      _statusSub?.cancel();
      _statusSub = _chStatus!.onValueReceived.listen(_onStatus);
      await _chStatus!.setNotifyValue(true);
      if (_chStatus != null) {
        final v = _chStatus!.lastValue;
        if (v.isNotEmpty) _onStatus(v);
      }

      _device = device;
      state = BleState.connected;
      _log('profile ready');

      _deviceStateSub?.cancel();
      _deviceStateSub = device.connectionState.listen((s) {
        if (s == BluetoothConnectionState.disconnected &&
            state == BleState.connected) {
          _handleDisconnected();
        }
      });

      return true;
    } catch (e) {
      _log('connect failed: $e', error: true);
      await _cleanup();
      return false;
    }
  }

  void _handleDisconnected() {
    _log('device disconnected', error: true);
    _cleanup();
  }

  Future<void> _cleanup() async {
    await _mcmdSub?.cancel();
    await _statusSub?.cancel();
    await _deviceStateSub?.cancel();
    _mcmdSub = null;
    _statusSub = null;
    _deviceStateSub = null;
    _chNav = _chCall = _chMedia = _chCmd = _chMediaCmd = _chStatus = null;
    state = BleState.disconnected;
    _statusCtl.add(null);
  }

  Future<void> disconnect() async {
    state = BleState.disconnecting;
    try {
      await _device?.disconnect();
    } finally {
      _handleDisconnected();
    }
  }

  // -------------------------------------------------------------------------
  // notifications from device
  // -------------------------------------------------------------------------

  void _onRcmd(List<int> raw) {
    try {
      final pkt = ProtoCodec.parse(raw is Uint8List ? raw : Uint8List.fromList(raw));
      if (pkt.type == PacketType.cmdFromDevice) {
        final cmd = DeviceCommandPacket.decode(pkt.payload);
        if (cmd != null) {
          _rcmdCtl.add(cmd);
          if (cmd.cmd == DeviceRcmd.pong) {
            _log('pong from device');
          } else if (cmd.cmd == DeviceRcmd.mediaCmd) {
            _log('device pressed media button ${cmd.p0}');
          }
        }
      } else if (pkt.type == PacketType.debugMsg) {
        _log('device: ${String.fromCharCodes(pkt.payload)}');
      }
    } on ProtocolException catch (e) {
      _log('bad device packet: $e', error: true);
    }
  }

  void _onStatus(List<int> raw) {
    final st = DeviceStatus.decode(
        raw is Uint8List ? raw : Uint8List.fromList(raw));
    if (st != null) {
      _statusCtl.add(st);
    }
  }

  // -------------------------------------------------------------------------
  // writers (phone -> device)
  // -------------------------------------------------------------------------

  Future<bool> _write(BluetoothCharacteristic? ch, int type, int seq,
      List<int> payload) async {
    if (state != BleState.connected || ch == null) {
      return false;
    }
    final packet = ProtoCodec.build(type, seq, payload);
    try {
      try {
        await ch.write(packet, withoutResponse: true);
      } on Exception {
        // some stacks reject WWR for short MTUs; retry with response
        await ch.write(packet, withoutResponse: false);
      }
      return true;
    } catch (e) {
      _log('write failed: $e', error: true);
      return false;
    }
  }

  /// NAV_TURN (§5.1).
  Future<bool> sendNavTurn(NavTurnPacket t) =>
      _write(_chNav, PacketType.navTurn, _seqNav++ & 0xFFFF, t.encode());

  /// NAV_STATUS (§5.2).
  Future<bool> sendNavStatus(int state, int source, [String msg = '']) =>
      _write(_chNav, PacketType.navStatus, _seqNav++ & 0xFFFF,
          encodeNavStatus(state, source, msg));

  /// NAV_ROUTE (§5.3).
  Future<bool> sendNavRoute(int totalCm, int totalMin, String dest) =>
      _write(_chNav, PacketType.navRoute, _seqNav++ & 0xFFFF,
          encodeNavRoute(totalCm, totalMin, dest));

  /// CALL_EVENT (§6).
  Future<bool> sendCallEvent(int state, String number, [String name = '']) =>
      _write(_chCall, PacketType.callEvent, _seqCall++ & 0xFFFF,
          encodeCallEvent(state, number, name));

  /// MEDIA_INFO (§8.1).
  Future<bool> sendMediaInfo(int state, int durationS, int positionS,
          String title, String artist) =>
      _write(_chMedia, PacketType.mediaInfo, _seqMedia++ & 0xFFFF,
          encodeMediaInfo(state, durationS, positionS, title, artist));

  /// MEDIA_POS (§8.2).
  Future<bool> sendMediaPos(int positionS, [int durationS = 0]) =>
      _write(_chMedia, PacketType.mediaPos, _seqMedia++ & 0xFFFF,
          encodeMediaPos(positionS, durationS));

  /// CMD_TO_DEVICE (§10.1).
  Future<bool> sendCmd(List<int> payload) =>
      _write(_chCmd, PacketType.cmdToDevice, _seqCmd++ & 0xFFFF, payload);

  // ---------------------------------------------------------------------
  // Stream<String> plumbing (kept minimal: log text lines for diagnostics)
  // ---------------------------------------------------------------------

  @override
  StreamSubscription<String> listen(
    void Function(String event)? onData, {
    Function? onError,
    void Function()? onDone,
    bool? cancelOnError,
  }) {
    return _logCtl.stream
        .map((l) => l.text)
        .listen(onData,
            onError: onError, onDone: onDone, cancelOnError: cancelOnError);
  }
}
