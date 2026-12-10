/// Golden vectors from docs/BLE_PROTOCOL.md §9 — run with `flutter test`.
library;

import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:nav_companion/core/protocol.dart';

void main() {
  test('CRC-16/CCITT-FALSE check values (§9.1)', () {
    expect(crc16(''.codeUnits), 0xFFFF);
    expect(crc16('123456789'.codeUnits), 0x29B1);
    expect(crc16('A7'.codeUnits), 0x6546);
  });

  test('NAV_TURN golden vector (§9.2) round-trips through the codec', () {
    final payload = NavTurnPacket(
      turnType: TurnType.right,
      turnModifier: 0,
      distanceCm: 60000,
      etaToTurnS: 14,
      etaDestMin: null,
      speedKmhX10: 0x1F40,
      street: 'Main St',
      nextType: TurnType.right,
      nextModifier: 0,
      turnSeq: 0,
    ).encode();

    final expectedPayload = <int>[
      0x05, 0x00, 0x03, 0x00, 0x60, 0xEA, 0x00, 0x00,
      0x0E, 0x00, 0xFF, 0xFF, 0x40, 0x1F, 0x07, 0x4D,
      0x61, 0x69, 0x6E, 0x20, 0x53, 0x74, 0x05, 0x00,
    ];
    expect(payload, expectedPayload);

    final wire = ProtoCodec.build(PacketType.navTurn, 0, payload);
    final expectedWire = <int>[
      0xA7, 0x01, 0x01, 0x18, 0x00, 0x00, ...expectedPayload, 0x92, 0xAA,
    ];
    expect(wire, expectedWire);

    final decoded = ProtoCodec.parse(wire);
    expect(decoded.type, PacketType.navTurn);
    expect(decoded.seq, 0);
    expect(decoded.payload, expectedPayload);
  });

  test('MEDIA_POS golden vector (§9.3)', () {
    final wire = ProtoCodec.build(
        PacketType.mediaPos, 0, encodeMediaPos(300, 0));
    expect(wire, [
      0xA7, 0x01, 0x21, 0x04, 0x00, 0x00, 0x2C, 0x01, 0x00, 0x00, 0x0F, 0x83,
    ]);
    final back = ProtoCodec.parse(wire);
    expect(back.payload, [0x2C, 0x01, 0x00, 0x00]);
  });

  test('DeviceStatus 12-byte block decodes (§7)', () {
    final st = DeviceStatus.decode(Uint8List.fromList([
      0x01, 0x01, 0x00, 0x00, 0xFF, 0x02, 0x34, 0x12, 0x00, 0x0B, 0x00, 0x00,
    ]));
    expect(st, isNotNull);
    expect(st!.protoVersion, 1);
    expect(st.fwVersion, '1.0.0');
    expect(st.screen, ScreenId.nav);
    expect(st.uptimeS, 0x1234);
    expect(st.batteryPct, 0xFF);
    expect(st.bleConnected, true);
    expect(st.navActive, true);
    expect(st.callActive, false);
    expect(st.mediaActive, true);
    expect(st.snoozed, false);
  });

  test('bad magic / version / CRC are rejected (§3)', () {
    final good = ProtoCodec.build(
        PacketType.navTurn, 7, [0x00]);
    final badMagic = Uint8List.fromList(good)..[0] = 0x00;
    expect(() => ProtoCodec.parse(badMagic), throwsA(isA<ProtocolException>()));
    final badVersion = Uint8List.fromList(good)..[1] = 0x02;
    expect(
        () => ProtoCodec.parse(badVersion), throwsA(isA<ProtocolException>()));
    final badCrc = Uint8List.fromList(good)..[6] ^= 0xFF;
    expect(() => ProtoCodec.parse(badCrc), throwsA(isA<ProtocolException>()));
  });

  test('string limits clamp to the protocol maximums (§5–§8)', () {
    final long = 'x' * 200;
    final p = NavTurnPacket(turnType: 0, street: long).encode();
    expect(p.length, 15 + 24); // len byte max 24
    expect(p[14], 24);
    expect(encodeNavStatus(0, 0, long)[3], 40);
    expect(encodeNavRoute(0, 0, long)[6], 40);
    expect(encodeCallEvent(0, long, long)[2], 20);
    expect(encodeCallEvent(0, '', long)[3], 32);
    expect(encodeMediaInfo(0, 0, 0, long, long)[6], 30);
    expect(encodeMediaInfo(0, 0, 0, '', long)[7], 30);
  });
}
