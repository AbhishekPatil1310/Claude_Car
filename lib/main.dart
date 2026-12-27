import 'package:flutter/material.dart';

import 'engine/game_engine.dart';
import 'ui/game_screen.dart';

void main() => runApp(const CarraceApp());

class CarraceApp extends StatefulWidget {
  const CarraceApp({super.key});

  @override
  State<CarraceApp> createState() => _CarraceAppState();
}

class _CarraceAppState extends State<CarraceApp> {
  late final Future<GameEngine> _engine = GameEngine.start();

  @override
  Widget build(BuildContext context) => MaterialApp(
    title: 'Carrace',
    debugShowCheckedModeBanner: false,
    theme: ThemeData(
      colorScheme: ColorScheme.fromSeed(
        seedColor: const Color(0xFFC8372D),
        brightness: Brightness.dark,
      ),
    ),
    home: FutureBuilder(
      future: _engine,
      builder: (context, snapshot) => switch (snapshot) {
        AsyncSnapshot(:final data?) => GameScreen(engine: data),
        AsyncSnapshot(:final error?) => Scaffold(
          body: Center(child: Text('Could not start: $error')),
        ),
        _ => const Scaffold(body: Center(child: Text('Building the world…'))),
      },
    ),
  );
}
