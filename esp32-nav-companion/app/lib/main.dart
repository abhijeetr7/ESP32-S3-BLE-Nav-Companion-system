/// main.dart — app entry point.
library;

import 'package:flutter/material.dart';
import 'package:provider/provider.dart';

import 'state/companion_controller.dart';
import 'ui/home_screen.dart';
import 'ui/nav_screen.dart';
import 'ui/settings_screen.dart';

void main() async {
  WidgetsFlutterBinding.ensureInitialized();
  final controller = CompanionController();
  await controller.loadSettings();
  runApp(ChangeNotifierProvider.value(
    value: controller,
    child: const NavCompanionApp(),
  ));
}

class NavCompanionApp extends StatelessWidget {
  const NavCompanionApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'Nav Companion',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        brightness: Brightness.dark,
        colorSchemeSeed: const Color(0xFF57E3B4),
        useMaterial3: true,
        scaffoldBackgroundColor: const Color(0xFF0B0F14),
      ),
      routes: {
        '/': (c) => const HomeScreen(),
        '/nav': (c) => const NavScreen(),
        '/settings': (c) => const SettingsScreen(),
      },
    );
  }
}
