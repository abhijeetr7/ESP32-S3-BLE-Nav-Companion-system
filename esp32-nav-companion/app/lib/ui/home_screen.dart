/// home_screen.dart — connection, source picker, media/call state, log.
library;

import 'package:flutter/material.dart';
import 'package:provider/provider.dart';

import '../core/protocol.dart';
import '../sources/nav_source.dart';
import '../state/companion_controller.dart';

class HomeScreen extends StatelessWidget {
  const HomeScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final c = context.watch<CompanionController>();
    final connected = c.deviceStatus != null;
    return Scaffold(
      appBar: AppBar(
        title: const Text('Nav Companion'),
        actions: [
          IconButton(
            icon: const Icon(Icons.settings),
            tooltip: 'Settings',
            onPressed: () => Navigator.pushNamed(context, '/settings'),
          ),
        ],
      ),
      body: ListView(
        padding: const EdgeInsets.all(12),
        children: [
          _ConnectionCard(c: c, connected: connected),
          const SizedBox(height: 12),
          _SourceCard(c: c),
          const SizedBox(height: 12),
          _NowPlayingCard(c: c),
          const SizedBox(height: 12),
          _CallCard(c: c),
          const SizedBox(height: 12),
          _LogCard(c: c),
        ],
      ),
    );
  }
}

class _ConnectionCard extends StatelessWidget {
  const _ConnectionCard({required this.c, required this.connected});
  final CompanionController c;
  final bool connected;

  @override
  Widget build(BuildContext context) {
    final st = c.deviceStatus;
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(14),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Icon(connected ? Icons.bluetooth_connected : Icons.bluetooth,
                    color: connected ? const Color(0xFF57E3B4) : Colors.grey),
                const SizedBox(width: 10),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(connected
                          ? 'NavCompanion S3'
                          : c.bleStateName),
                      Text(
                        connected
                            ? 'fw ${st!.fwVersion} · proto ${st.protoVersion}'
                            : 'device not connected',
                        style: const TextStyle(color: Colors.grey, fontSize: 13),
                      ),
                    ],
                  ),
                ),
                connected
                    ? TextButton(
                        onPressed: c.disconnectDevice,
                        child: const Text('Disconnect'),
                      )
                    : FilledButton(
                        onPressed:
                            c.bleStateName == 'scanning' ||
                                    c.bleStateName == 'connecting'
                                ? null
                                : c.connectDevice,
                        child: const Text('Connect'),
                      ),
              ],
            ),
            if (st != null) ...[
              const SizedBox(height: 8),
              Wrap(
                spacing: 8,
                runSpacing: 6,
                children: [
                  _chip('screen ${_screenName(st.screen)}'),
                  _chip('uptime ${st.uptimeS ~/ 60}m'),
                  if (st.navActive) _chip('navigating'),
                  if (st.droppedPackets > 0)
                    _chip('dropped ${st.droppedPackets}',
                        color: Colors.orange),
                  if (st.snoozed) _chip('snoozed'),
                ],
              ),
            ],
          ],
        ),
      ),
    );
  }

  static String _screenName(int s) => switch (s) {
        ScreenId.status => 'status',
        ScreenId.nav => 'nav',
        ScreenId.call => 'call',
        ScreenId.music => 'music',
        _ => 'boot',
      };

  Widget _chip(String t, {Color? color}) => Container(
        padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 4),
        decoration: BoxDecoration(
          color: (color ?? Colors.blueGrey).withAlpha(60),
          borderRadius: BorderRadius.circular(20),
        ),
        child: Text(t, style: const TextStyle(fontSize: 12)),
      );
}

class _SourceCard extends StatelessWidget {
  const _SourceCard({required this.c});
  final CompanionController c;

  @override
  Widget build(BuildContext context) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(14),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text('Navigation source',
                style: TextStyle(fontWeight: FontWeight.bold)),
            const SizedBox(height: 8),
            for (final kind in NavSourceKind.values)
              RadioListTile<NavSourceKind>(
                value: kind,
                groupValue: c.sourceKind,
                dense: true,
                title: Text(kind.label),
                onChanged: (k) => k == null ? null : c.selectSource(k),
              ),
            if (c.sourceKind == NavSourceKind.mapbox ||
                c.sourceKind == NavSourceKind.google) ...[
              const SizedBox(height: 4),
              Text(
                '→ ${c.settings.destination.isEmpty ? 'no destination set (Settings)' : c.settings.destination}',
                style: const TextStyle(color: Colors.grey, fontSize: 13),
              ),
              if (c.lastSession?.state == NavState.rerouting)
                const Padding(
                  padding: EdgeInsets.only(top: 6),
                  child: Text('⚠ route fetch failed — check keys/destination',
                      style: TextStyle(color: Colors.orange)),
                ),
              const SizedBox(height: 8),
              OutlinedButton.icon(
                icon: const Icon(Icons.alt_route),
                label: const Text('Re-route from current position'),
                onPressed: c.reroute,
              ),
            ],
            const SizedBox(height: 8),
            FilledButton.icon(
              icon: const Icon(Icons.open_in_full),
              label: const Text('Open turn mirror / packet lab'),
              onPressed: () => Navigator.pushNamed(context, '/nav'),
            ),
          ],
        ),
      ),
    );
  }
}

class _NowPlayingCard extends StatelessWidget {
  const _NowPlayingCard({required this.c});
  final CompanionController c;

  @override
  Widget build(BuildContext context) {
    final m = c.media;
    final playing = m.state == MediaPlaybackState.playing;
    return Card(
      child: ListTile(
        leading: Icon(playing ? Icons.music_note : Icons.music_off,
            color: playing ? const Color(0xFF57E3B4) : Colors.grey),
        title: Text(m.title.isEmpty ? 'No media session' : m.title),
        subtitle: Text(m.artist.isEmpty
            ? 'Android media sessions show up here'
            : '${m.artist} · ${_mmss(m.positionS)} / ${_mmss(m.durationS)}'),
      ),
    );
  }

  static String _mmss(int s) => '${s ~/ 60}:${(s % 60).toString().padLeft(2, '0')}';
}

class _CallCard extends StatelessWidget {
  const _CallCard({required this.c});
  final CompanionController c;

  @override
  Widget build(BuildContext context) {
    final call = c.call;
    if (call == null || call.state == CallState.idle) {
      return const SizedBox.shrink();
    }
    final ringing = call.state == CallState.ringing;
    return Card(
      color: ringing ? Colors.red.shade900 : null,
      child: ListTile(
        leading: Icon(ringing ? Icons.phone_callback : Icons.phone_in_talk),
        title: Text(ringing ? 'Incoming call' : 'Ongoing call'),
        subtitle: Text(call.name.isEmpty ? call.number : call.name),
      ),
    );
  }
}

class _LogCard extends StatelessWidget {
  const _LogCard({required this.c});
  final CompanionController c;

  @override
  Widget build(BuildContext context) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(14),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text('Activity', style: TextStyle(fontWeight: FontWeight.bold)),
            const SizedBox(height: 6),
            if (c.log.isEmpty)
              const Text('nothing yet', style: TextStyle(color: Colors.grey)),
            for (final line in c.log.take(25))
              Text(line,
                  style: const TextStyle(fontSize: 12, fontFamily: 'monospace'),
                  maxLines: 2,
                  overflow: TextOverflow.ellipsis),
          ],
        ),
      ),
    );
  }
}
