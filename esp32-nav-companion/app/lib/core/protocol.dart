/// protocol.dart — Dart mirror of the BLE companion protocol.
///
/// Byte-for-byte mirror of firmware/src/nav_packets.h; both must agree
/// with docs/BLE_PROTOCOL.md (protocol version 1). The cross-check lives in
/// tools/protocol_test.py; golden vectors live in test/protocol_test.dart.
library;

import 'dart:convert';
import 'dart:typed_data';

// ---------------------------------------------------------------------------
// UUIDs (BLE_PROTOCOL.md §2)
// ---------------------------------------------------------------------------

class ProtoUuids {
  static const String service = '8e7c2dae-c001-4b0d-b516-f5256031a111';
  static const String navData = '8e7c2dae-c002-4b0d-b516-f5256031a111';
  static const String callData = '8e7c2dae-c003-4b0d-b516-f5256031a111';
  static const String mediaInfo = '8e7c2dae-c004-4b0d-b516-f5256031a111';
  static const String mediaCommand = '8e7c2dae-c005-4b0d-b516-f5256031a111';
  static const String deviceStatus = '8e7c2dae-c006-4b0d-b516-f5256031a111';
  static const String deviceCmd = '8e7c2dae-c007-4b0d-b516-f5256031a111';
}

// ---------------------------------------------------------------------------
// Constants (§3)
// ---------------------------------------------------------------------------

class Proto {
  static const int magic = 0xA7;
  static const int version = 0x01;
  static const int headerSize = 6;   // MAGIC..SEQ (fixed part)
  static const int trailerSize = 2;   // CRC16 after the payload
  static const int maxPayload = 72;
  static const int etaDestInvalid = 0xFFFF;

  /// Field length limits (§5–§8).
  static const int maxStreetLen = 24;
  static const int maxStatusMsgLen = 40;
  static const int maxDestLen = 40;
  static const int maxNumberLen = 20;
  static const int maxNameLen = 32;
  static const int maxTitleLen = 30;
  static const int maxArtistLen = 30;
}

// ---------------------------------------------------------------------------
// Packet types (§3.2)
// ---------------------------------------------------------------------------

class PacketType {
  static const int navTurn = 0x01;
  static const int navStatus = 0x02;
  static const int navRoute = 0x03;
  static const int callEvent = 0x10;
  static const int mediaInfo = 0x20;
  static const int mediaPos = 0x21;
  static const int cmdToDevice = 0x30;
  static const int cmdFromDevice = 0x31;
  static const int debugMsg = 0x7E;
  static const int ack = 0x7F;
}

// ---------------------------------------------------------------------------
// Value enums (§4) — names/values mirror NAVC_TURN_* in nav_packets.h
// ---------------------------------------------------------------------------

class TurnType {
  static const int straight = 0x00;
  static const int slightLeft = 0x01;
  static const int left = 0x02;
  static const int sharpLeft = 0x03;
  static const int slightRight = 0x04;
  static const int right = 0x05;
  static const int sharpRight = 0x06;
  static const int uturnLeft = 0x07;
  static const int uturnRight = 0x08;
  static const int forkLeft = 0x10;
  static const int forkRight = 0x11;
  static const int mergeLeft = 0x12;
  static const int mergeRight = 0x13;
  static const int rampLeft = 0x14;
  static const int rampRight = 0x15;
  static const int roundabout = 0x18;
  static const int arrive = 0x20;
  static const int depart = 0x21;
  static const int unknown = 0xFF;

  static const List<int> all = [
    straight, slightLeft, left, sharpLeft, slightRight, right, sharpRight,
    uturnLeft, uturnRight, forkLeft, forkRight, mergeLeft, mergeRight,
    rampLeft, rampRight, roundabout, arrive, depart,
  ];

  static String name(int t) {
    const names = {
      straight: 'Continue', slightLeft: 'Slight left', left: 'Left',
      sharpLeft: 'Sharp left', slightRight: 'Slight right', right: 'Right',
      sharpRight: 'Sharp right', uturnLeft: 'U-turn', uturnRight: 'U-turn',
      forkLeft: 'Fork left', forkRight: 'Fork right',
      mergeLeft: 'Merge left', mergeRight: 'Merge right',
      rampLeft: 'Ramp left', rampRight: 'Ramp right',
      roundabout: 'Roundabout', arrive: 'Arrive', depart: 'Depart',
      unknown: 'Unknown',
    };
    return names[t] ?? 'Unknown';
  }
}

class NavState {
  static const int stopped = 0x00;
  static const int active = 0x01;
  static const int rerouting = 0x02;
  static const int arrived = 0x03;
  static const int offRoute = 0x04;
}

class NavSourceId {
  static const int unknown = 0x00;
  static const int googleMapsSniff = 0x01;
  static const int wazeSniff = 0x02;
  static const int mapbox = 0x03;
  static const int googleDirections = 0x04;
  static const int simulator = 0x05;
}

class CallState {
  static const int idle = 0x00;
  static const int ringing = 0x01;
  static const int active = 0x02;
}

class MediaPlaybackState {
  static const int stopped = 0x00;
  static const int playing = 0x01;
  static const int paused = 0x02;
}

class ScreenId {
  static const int boot = 0x00;
  static const int status = 0x01;
  static const int nav = 0x02;
  static const int call = 0x03;
  static const int music = 0x04;
}

/// DeviceCommand payloads the phone sends (§10.1).
class DeviceCommand {
  static const int ping = 0x01;
  static const int setBrightness = 0x02;
  static const int showScreen = 0x03;
  static const int setUnits = 0x04;
  static const int setClock24h = 0x05;
  static const int setTime = 0x06;
  static const int snoozeNav = 0x07;
  static const int requestStatus = 0x08;
}

/// CMD_FROM_DEVICE payloads the device sends (§10.2).
class DeviceRcmd {
  static const int mediaCmd = 0x01;
  static const int pong = 0x02;
  static const int callCtrl = 0x03;
  static const int ack = 0x04;
}

class MediaButton {
  static const int playPause = 0x00;
  static const int next = 0x01;
  static const int previous = 0x02;
  static const int volumeUp = 0x03;
  static const int volumeDown = 0x04;
  static const int stop = 0x05;
}

class CallAction {
  static const int answer = 0x00;
  static const int decline = 0x01;
}

// ---------------------------------------------------------------------------
// CRC-16/CCITT-FALSE (§3.1) — identical to navc_crc16()
// ---------------------------------------------------------------------------

int crc16(List<int> data, [int start = 0, int? end]) {
  end ??= data.length;
  int crc = 0xFFFF;
  for (int i = start; i < end; i++) {
    crc ^= data[i] << 8;
    for (int b = 0; b < 8; b++) {
      crc = (crc & 0x8000) != 0 ? ((crc << 1) ^ 0x1021) & 0xFFFF
                                : (crc << 1) & 0xFFFF;
    }
  }
  return crc;
}

// ---------------------------------------------------------------------------
// Framing (§3)
// ---------------------------------------------------------------------------

/// Exception thrown by [ProtoCodec] on any protocol violation.
class ProtocolException implements Exception {
  ProtocolException(this.message);
  final String message;
  @override
  String toString() => 'ProtocolException: $message';
}

class DecodedPacket {
  DecodedPacket(this.type, this.seq, this.payload);
  final int type;
  final int seq;
  final Uint8List payload;
}

class ProtoCodec {
  /// Build one framed packet (§3): header, payload, CRC16 trailer.
  /// Throws on payload overflow.
  static Uint8List build(int type, int seq, List<int> payload) {
    if (payload.length > Proto.maxPayload) {
      throw ProtocolException('payload too long (${payload.length} bytes)');
    }
    final out = Uint8List(Proto.headerSize + payload.length + Proto.trailerSize);
    out[0] = Proto.magic;
    out[1] = Proto.version;
    out[2] = type;
    out[3] = payload.length;
    out[4] = seq & 0xFF;
    out[5] = (seq >> 8) & 0xFF;
    out.setRange(6, 6 + payload.length, payload);
    // CRC trailer over the contiguous block TYPE, LEN, SEQ, payload
    final crc = crc16(out, 2, out.length - 2);
    out[out.length - 2] = crc & 0xFF;
    out[out.length - 1] = (crc >> 8) & 0xFF;
    return out;
  }

  /// Validate + decode one framed packet. Throws [ProtocolException].
  static DecodedPacket parse(Uint8List data) {
    if (data.length < Proto.headerSize + Proto.trailerSize) {
      throw ProtocolException('short packet (${data.length} bytes)');
    }
    if (data[0] != Proto.magic) throw ProtocolException('bad magic');
    if (data[1] != Proto.version) {
      throw ProtocolException('version ${data[1]}');
    }
    final len = data[3];
    if (data.length != Proto.headerSize + len + Proto.trailerSize) {
      throw ProtocolException(
          'length mismatch: len=$len total=${data.length}');
    }
    final recv = data[data.length - 2] | (data[data.length - 1] << 8);
    if (crc16(data, 2, data.length - 2) != recv) {
      throw ProtocolException('CRC mismatch');
    }
    return DecodedPacket(
        data[2],
        data[4] | (data[5] << 8),
        Uint8List.sublistView(data, 6, 6 + len));
  }
}

// ---------------------------------------------------------------------------
// Payload builders (phone -> device, §5–§8, §10.1)
// ---------------------------------------------------------------------------

/// NAV_TURN payload model (§5.1).
class NavTurnPacket {
  NavTurnPacket({
    required this.turnType,
    this.turnModifier = 0,
    this.distanceCm = 0,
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
  final int? etaDestMin; // null = not valid (0xFFFF on the wire)
  final int speedKmhX10;
  final String street;
  final int? nextType; // null = no "then" preview
  final int nextModifier;
  final int turnSeq;

  Uint8List encode() {
    final street = utf8.encode(_clamp(this.street, Proto.maxStreetLen));
    final flags =
        (nextType != null ? 0x01 : 0) |
        (street.isNotEmpty ? 0x02 : 0) |
        (distanceCm < 10000 ? 0x04 : 0) | // final approach < 100 m
        (etaDestMin != null ? 0x08 : 0);
    final p = BytesBuilder();
    p.addByte(turnType);
    p.addByte(turnModifier);
    p.addByte(flags);
    p.addByte(turnSeq);
    _u32(p, distanceCm);
    _u16(p, etaToTurnS);
    _u16(p, etaDestMin ?? Proto.etaDestInvalid);
    _u16(p, speedKmhX10);
    p.addByte(street.length);
    p.add(street);
    if (nextType != null) {
      p.addByte(nextType!);
      p.addByte(nextModifier);
    }
    return p.toBytes();
  }

  static String _clamp(String s, int max) {
    while (utf8.encode(s).length > max) {
      s = s.substring(0, s.length - 1);
    }
    return s;
  }
}

Uint8List encodeNavStatus(int state, int source, [String message = '']) {
  final msg = utf8.encode(_clampStr(message, Proto.maxStatusMsgLen));
  final p = BytesBuilder();
  p.addByte(state);
  p.addByte(source);
  p.addByte(0);
  p.addByte(msg.length);
  p.add(msg);
  return p.toBytes();
}

Uint8List encodeNavRoute(
    int totalDistanceCm, int totalTimeMin, String destination) {
  final dest = utf8.encode(_clampStr(destination, Proto.maxDestLen));
  final p = BytesBuilder();
  _u32(p, totalDistanceCm);
  _u16(p, totalTimeMin);
  p.addByte(dest.length);
  p.add(dest);
  return p.toBytes();
}

Uint8List encodeCallEvent(int state, String number, [String name = '']) {
  final num = utf8.encode(_clampStr(number, Proto.maxNumberLen));
  final nm = utf8.encode(_clampStr(name, Proto.maxNameLen));
  final p = BytesBuilder();
  p.addByte(state);
  p.addByte(nm.isNotEmpty ? 0x01 : 0x00);
  p.addByte(num.length);
  p.addByte(nm.length);
  p.add(num);
  p.add(nm);
  return p.toBytes();
}

Uint8List encodeMediaInfo(int state, int durationS, int positionS,
    String title, String artist) {
  final t = utf8.encode(_clampStr(title, Proto.maxTitleLen));
  final a = utf8.encode(_clampStr(artist, Proto.maxArtistLen));
  final p = BytesBuilder();
  p.addByte(state);
  p.addByte(0);
  _u16(p, durationS);
  _u16(p, positionS);
  p.addByte(t.length);
  p.addByte(a.length);
  p.add(t);
  p.add(a);
  return p.toBytes();
}

Uint8List encodeMediaPos(int positionS, [int durationS = 0]) {
  final p = BytesBuilder();
  _u16(p, positionS);
  _u16(p, durationS);
  return p.toBytes();
}

Uint8List encodeCmdBrightness(int percent) {
  final p = BytesBuilder();
  p.addByte(DeviceCommand.setBrightness);
  p.addByte(percent.clamp(0, 100));
  return p.toBytes();
}

Uint8List encodeCmdShowScreen(int screen) {
  final p = BytesBuilder();
  p.addByte(DeviceCommand.showScreen);
  p.addByte(screen);
  return p.toBytes();
}

Uint8List encodeCmdUnits(int imperial) {
  final p = BytesBuilder();
  p.addByte(DeviceCommand.setUnits);
  p.addByte(imperial);
  return p.toBytes();
}

Uint8List encodeCmdClock24(int on) {
  final p = BytesBuilder();
  p.addByte(DeviceCommand.setClock24h);
  p.addByte(on);
  return p.toBytes();
}

Uint8List encodeCmdTime(int epochSeconds) {
  final p = BytesBuilder();
  p.addByte(DeviceCommand.setTime);
  _u32(p, epochSeconds);
  return p.toBytes();
}

Uint8List encodeCmdSnooze(int minutes) {
  final p = BytesBuilder();
  p.addByte(DeviceCommand.snoozeNav);
  p.addByte(minutes);
  return p.toBytes();
}

Uint8List encodeCmdPing() {
  final p = BytesBuilder();
  p.addByte(DeviceCommand.ping);
  return p.toBytes();
}

Uint8List encodeCmdRequestStatus() {
  final p = BytesBuilder();
  p.addByte(DeviceCommand.requestStatus);
  return p.toBytes();
}

String _clampStr(String s, int max) {
  while (utf8.encode(s).length > max) {
    s = s.substring(0, s.length - 1);
  }
  return s;
}

// ---------------------------------------------------------------------------
// Device -> phone decoding (§10.2, §7)
// ---------------------------------------------------------------------------

/// CMD_FROM_DEVICE payload.
class DeviceCommandPacket {
  DeviceCommandPacket(this.cmd, this.p0, this.p1, this.p2, this.p3);
  final int cmd;
  final int p0, p1, p2, p3;

  static DeviceCommandPacket? decode(Uint8List payload) {
    if (payload.isEmpty) return null;
    return DeviceCommandPacket(
      payload[0],
      payload.length > 1 ? payload[1] : 0,
      payload.length > 2 ? payload[2] : 0,
      payload.length > 3 ? payload[3] : 0,
      payload.length > 4 ? payload[4] : 0,
    );
  }
}

/// Fixed 12-byte DeviceStatus block (§7).
class DeviceStatus {
  DeviceStatus({
    required this.protoVersion,
    required this.fwMajor,
    required this.fwMinor,
    required this.fwPatch,
    required this.batteryPct,
    required this.screen,
    required this.uptimeS,
    required this.droppedPackets,
    required this.bleConnected,
    required this.navActive,
    required this.callActive,
    required this.mediaActive,
    required this.snoozed,
  });

  final int protoVersion;
  final int fwMajor, fwMinor, fwPatch;
  final int batteryPct; // 0xFF = no gauge
  final int screen;
  final int uptimeS;
  final int droppedPackets;
  final bool bleConnected, navActive, callActive, mediaActive, snoozed;

  String get fwVersion => '$fwMajor.$fwMinor.$fwPatch';

  static DeviceStatus? decode(Uint8List b) {
    if (b.length < 12) return null;
    return DeviceStatus(
      protoVersion: b[0],
      fwMajor: b[1],
      fwMinor: b[2],
      fwPatch: b[3],
      batteryPct: b[4],
      screen: b[5],
      uptimeS: b[6] | (b[7] << 8),
      droppedPackets: b[8],
      bleConnected: (b[9] & 0x01) != 0,
      navActive: (b[9] & 0x02) != 0,
      callActive: (b[9] & 0x04) != 0,
      mediaActive: (b[9] & 0x08) != 0,
      snoozed: (b[9] & 0x10) != 0,
    );
  }
}

// ---------------------------------------------------------------------------
// little-endian writers
// ---------------------------------------------------------------------------

void _u16(BytesBuilder p, int v) {
  p.addByte(v & 0xFF);
  p.addByte((v >> 8) & 0xFF);
}

void _u32(BytesBuilder p, int v) {
  p.addByte(v & 0xFF);
  p.addByte((v >> 8) & 0xFF);
  p.addByte((v >> 16) & 0xFF);
  p.addByte((v >> 24) & 0xFF);
}
