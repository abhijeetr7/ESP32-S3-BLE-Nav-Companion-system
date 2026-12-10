/// nav_screen.dart — live turn mirror (what the device shows) and the
/// packet lab for sending hand-composed NAV_TURN packets to the device.
library;

import 'package:flutter/material.dart';
import 'package:provider/provider.dart';

import '../core/protocol.dart';
import '../sources/nav_source.dart';
import '../state/companion_controller.dart';
import 'arrow_painter.dart';

class NavScreen extends StatefulWidget {
  const NavScreen({super.key});

  @override
  State<NavScreen> createState() => _NavScreenState();
}

class _NavScreenState extends State<NavScreen> {
  // packet lab state
  int _labType = TurnType.right;
  int _labModifier = 0;
  double _labDistanceM = 250;
  final _labStreet = TextEditingController(text: 'Main St');
  bool _labSending = false;

  @override
  void dispose() {
    _labStreet.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final c = context.watch<CompanionController>();
    final u = c.lastUpdate;
    return Scaffold(
      appBar: AppBar(title: const Text('Turn mirror')),
      body: ListView(
        padding: const EdgeInsets.all(12),
        children: [
          Card(
            child: Padding(
              padding: const EdgeInsets.all(14),
              child: u == null
                  ? const Text(
                      'No navigation data yet. Start navigation or pick the '
                      'Simulator source on the home screen.',
                      style: TextStyle(color: Colors.grey))
                  : _Mirror(update: u),
            ),
          ),
          const SizedBox(height: 12),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(14),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text('Packet lab',
                      style: TextStyle(fontWeight: FontWeight.bold)),
                  const SizedBox(height: 4),
                  const Text(
                      'Compose a NAV_TURN and send it to the device as-is '
                      '(bypasses throttling). Requires a BLE connection.',
                      style: TextStyle(color: Colors.grey, fontSize: 13)),
                  const SizedBox(height: 12),
                  DropdownButtonFormField<int>(
                    value: _labType,
                    decoration: const InputDecoration(labelText: 'Turn type'),
                    items: [
                      for (final t in TurnType.all)
                        DropdownMenuItem(
                            value: t, child: Text(TurnType.name(t))),
                    ],
                    onChanged: (v) => setState(() {
                      _labType = v ?? TurnType.right;
                      if (_labType != TurnType.roundabout) {
                        _labModifier = 0; // exit numbers only for roundabouts
                      }
                    }),
                  ),
                  if (_labType == TurnType.roundabout) ...[
                    const SizedBox(height: 10),
                    Row(
                      children: [
                        const Text('Exit #'),
                        const SizedBox(width: 12),
                        for (final n in [1, 2, 3, 4])
                          Padding(
                            padding: const EdgeInsets.only(right: 8),
                            child: ChoiceChip(
                              label: Text('$n'),
                              selected: _labModifier == n,
                              onSelected: (sel) =>
                                  setState(() => _labModifier = n),
                            ),
                          ),
                      ],
                    ),
                  ],
                  const SizedBox(height: 10),
                  Text('Distance to turn: ${_labDistanceM.round()} m'),
                  Slider(
                    value: _labDistanceM,
                    min: 10,
                    max: 2000,
                    onChanged: (v) => setState(() => _labDistanceM = v),
                  ),
                  TextField(
                    controller: _labStreet,
                    decoration:
                        const InputDecoration(labelText: 'Street (onto …)'),
                  ),
                  const SizedBox(height: 12),
                  FilledButton.icon(
                    icon: const Icon(Icons.send),
                    label: _labSending
                        ? const SizedBox(
                            width: 16,
                            height: 16,
                            child: CircularProgressIndicator(strokeWidth: 2),
                          )
                        : const Text('Send to device'),
                    onPressed: c.deviceStatus == null || _labSending
                        ? null
                        : () async {
                            setState(() => _labSending = true);
                            try {
                              await c.sendManualTurn(NavTurnPacket(
                                turnType: _labType,
                                turnModifier: _labModifier,
                                distanceCm: (_labDistanceM * 100).round(),
                                street: _labStreet.text,
                                turnSeq: 0,
                              ));
                            } finally {
                              if (mounted) {
                                setState(() => _labSending = false);
                              }
                            }
                          },
                  ),
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }
}

/// Live mirror of the device's nav screen.
class _Mirror extends StatelessWidget {
  const _Mirror({required this.update});
  final NavUpdate update;

  @override
  Widget build(BuildContext context) {
    return Row(
      children: [
        SizedBox(
          width: 130,
          height: 130,
          child: CustomPaint(
            painter: ArrowPainter(turnType: update.turnType),
          ),
        ),
        const SizedBox(width: 16),
        Expanded(
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text(
                _fmtDistance(update.distanceCm),
                style: const TextStyle(
                    fontSize: 42,
                    fontWeight: FontWeight.bold,
                    color: Color(0xFF57E3B4)),
              ),
              Text(
                update.street.isEmpty
                    ? 'continue ahead'
                    : 'onto ${update.street}',
                style: const TextStyle(fontSize: 18),
              ),
              const SizedBox(height: 8),
              if (update.nextType != null) ...[
                Row(
                  children: [
                    SizedBox(
                      width: 40,
                      height: 40,
                      child: CustomPaint(
                        painter: ArrowPainter(
                            turnType: update.nextType!,
                            color: const Color(0xFF8CA0B4)),
                      ),
                    ),
                    const SizedBox(width: 8),
                    Text(
                      update.nextType == TurnType.roundabout &&
                              update.nextModifier > 0
                          ? 'then exit ${update.nextModifier}'
                          : 'then ${TurnType.name(update.nextType!)}',
                      style: const TextStyle(color: Colors.grey),
                    ),
                  ],
                ),
              ],
              const SizedBox(height: 8),
              Text(
                '${update.speedKmhX10 ~/ 10}.${update.speedKmhX10 % 10} km/h'
                '${update.etaDestMin != null ? " · ${update.etaDestMin} min to destination" : ""}',
                style: const TextStyle(color: Colors.grey, fontSize: 13),
              ),
            ],
          ),
        ),
      ],
    );
  }

  static String _fmtDistance(int cm) {
    if (cm < 100000) return '${cm ~/ 100} m';
    final km = cm / 100000;
    return km >= 10 ? '${km.round()} km' : '${km.toStringAsFixed(1)} km';
  }
}
