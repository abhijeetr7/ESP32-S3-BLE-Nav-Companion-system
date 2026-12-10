/// settings_screen.dart — API keys, destination, device preferences,
/// Android permission helpers.
library;

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:provider/provider.dart';

import '../state/companion_controller.dart';

class SettingsScreen extends StatefulWidget {
  const SettingsScreen({super.key});

  @override
  State<SettingsScreen> createState() => _SettingsScreenState();
}

class _SettingsScreenState extends State<SettingsScreen> {
  static const _commands = MethodChannel('navcompanion/commands');
  late final TextEditingController _mapbox;
  late final TextEditingController _google;
  late final TextEditingController _dest;
  bool _notifAccess = false;

  @override
  void initState() {
    super.initState();
    final c = context.read<CompanionController>();
    _mapbox = TextEditingController(text: c.settings.mapboxToken);
    _google = TextEditingController(text: c.settings.googleKey);
    _dest = TextEditingController(text: c.settings.destination);
    _checkAccess();
  }

  Future<void> _checkAccess() async {
    try {
      final ok = await _commands.invokeMethod<bool>('hasNotificationAccess');
      if (mounted) setState(() => _notifAccess = ok ?? false);
    } on PlatformException {
      setState(() => _notifAccess = false); // iOS / not Android
    }
  }

  @override
  void dispose() {
    _mapbox.dispose();
    _google.dispose();
    _dest.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final c = context.watch<CompanionController>();
    return Scaffold(
      appBar: AppBar(title: const Text('Settings')),
      body: ListView(
        padding: const EdgeInsets.all(12),
        children: [
          Card(
            child: Padding(
              padding: const EdgeInsets.all(14),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text('Routing APIs',
                      style: TextStyle(fontWeight: FontWeight.bold)),
                  const SizedBox(height: 4),
                  const Text(
                      'Used by the Mapbox / Google sources. The sniffer and '
                      'simulator need no keys.',
                      style: TextStyle(color: Colors.grey, fontSize: 13)),
                  const SizedBox(height: 10),
                  TextField(
                    controller: _mapbox,
                    decoration: const InputDecoration(
                        labelText: 'Mapbox access token',
                        prefixIcon: Icon(Icons.vpn_key)),
                    onSubmitted: (v) => c.setApiKeys(mapbox: v.trim()),
                  ),
                  const SizedBox(height: 8),
                  TextField(
                    controller: _google,
                    decoration: const InputDecoration(
                        labelText: 'Google Directions API key',
                        prefixIcon: Icon(Icons.vpn_key)),
                    onSubmitted: (v) => c.setApiKeys(google: v.trim()),
                  ),
                  const SizedBox(height: 8),
                  TextField(
                    controller: _dest,
                    decoration: const InputDecoration(
                        labelText: 'Destination (address or "lat,lon")',
                        prefixIcon: Icon(Icons.place)),
                    onSubmitted: (v) => c.setDestination(v.trim()),
                  ),
                ],
              ),
            ),
          ),
          const SizedBox(height: 12),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(14),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text('Device preferences',
                      style: TextStyle(fontWeight: FontWeight.bold)),
                  SwitchListTile(
                    title: const Text('Imperial units (ft / mi)'),
                    value: c.settings.imperialUnits,
                    onChanged: c.setImperialUnits,
                  ),
                  SwitchListTile(
                    title: const Text('24-hour clock'),
                    value: c.settings.clock24h,
                    onChanged: c.setClock24,
                  ),
                  Text('Backlight brightness: ${c.settings.brightness}%'),
                  Slider(
                    value: c.settings.brightness.toDouble(),
                    min: 10,
                    max: 100,
                    onChanged: (v) => c.setBrightness(v.round()),
                  ),
                ],
              ),
            ),
          ),
          const SizedBox(height: 12),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(14),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text('Android permissions',
                      style: TextStyle(fontWeight: FontWeight.bold)),
                  const SizedBox(height: 6),
                  ListTile(
                    dense: true,
                    leading: Icon(
                      _notifAccess ? Icons.check_circle : Icons.error_outline,
                      color: _notifAccess ? const Color(0xFF57E3B4) : Colors.orange,
                    ),
                    title: const Text('Notification access'),
                    subtitle: Text(_notifAccess
                        ? 'Google Maps / Waze sniffing active'
                        : 'Required for the notification source'),
                    trailing: TextButton(
                      onPressed: () async {
                        await _commands
                            .invokeMethod('openNotificationSettings');
                        await Future<void>.delayed(
                            const Duration(seconds: 1));
                        await _checkAccess();
                      },
                      child: const Text('Grant'),
                    ),
                  ),
                  ListTile(
                    dense: true,
                    leading: const Icon(Icons.phone),
                    title: const Text('Answer / decline calls'),
                    subtitle: const Text(
                        'ANSWER_PHONE_CALLS permission (for call buttons on the device)'),
                    trailing: TextButton(
                      onPressed: () async {
                        await _commands.invokeMethod('requestCallPermissions');
                      },
                      child: const Text('Request'),
                    ),
                  ),
                ],
              ),
            ),
          ),
          const SizedBox(height: 12),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(14),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text('About', style: TextStyle(fontWeight: FontWeight.bold)),
                  const SizedBox(height: 6),
                  const Text(
                      'ESP32-S3 Nav Companion · BLE protocol v1 · '
                      'see docs/BLE_PROTOCOL.md in the repository.'),
                  if (c.deviceStatus != null)
                    Text(
                        'device firmware ${c.deviceStatus!.fwVersion} · '
                        '${c.deviceStatus!.droppedPackets} dropped packets'),
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }
}
