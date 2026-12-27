import 'dart:io';
import 'dart:typed_data';

import 'package:carrace/engine/engine_bindings.dart';
import 'package:carrace/game/game_settings.dart';
import 'package:carrace/hud/hud_painter.dart';
import 'package:carrace/input/drive_input.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  const library = 'build/native/libcarrace_engine.so';

  test(
    'Dart slots match the native struct layout',
    () {
      final e = EngineBindings.fromHandle(
        EngineBindings.create('unused', library: library),
        library: library,
      );
      // Defaults set by cr_create land in the slots Dart expects.
      expect(e.input[In.timeOfDay], 9);
      expect(e.input[In.headlights], 2);
      expect(e.input[In.renderScale], .75);
      expect(e.input[In.photoFov], 45);
      expect(e.input[In.autopilot], 0);
      expect(e.input[In.volume], closeTo(.8, 1e-6));
      expect(e.input[In.horn], 0);
      expect(e.input[In.car], 0);
      expect(e.telemetry[Tel.ready], 0);
      e.destroy();
    },
    skip: File(library).existsSync()
        ? false
        : 'build native/ first (see README)',
  );

  test('photo mode pauses and restores the previous camera', () {
    final input = Float32List(In.length);
    final s = GameSettings(input)..nextCamera();
    s.togglePhoto();
    expect((s.photoMode, input[In.paused]), (true, 1));
    s.togglePhoto();
    expect((s.index(In.camera), input[In.paused]), (1, 0));
  });

  test('choosing a car brings its own drivetrain and paint', () {
    final input = Float32List(In.length);
    final s = GameSettings(input)..selectCar(2);
    expect((input[In.car], input[In.drivetrain], input[In.paint]), (2, 1, 3));
    s.selectCar(3); // wraps
    expect((input[In.car], input[In.drivetrain]), (0, 0));
  });

  test('mute restores the previous volume', () {
    final input = Float32List(In.length);
    final s = GameSettings(input)..[In.volume] = .5;
    s.toggleMute();
    expect(input[In.volume], 0);
    s.toggleMute();
    expect(input[In.volume], .5);
  });

  test('releasing keys centres every axis', () {
    final input = Float32List(In.length);
    final d = DriveInput(input);
    KeyDownEvent down(LogicalKeyboardKey k) => KeyDownEvent(
      logicalKey: k,
      physicalKey: PhysicalKeyboardKey.keyA,
      timeStamp: Duration.zero,
    );
    d.handle(down(LogicalKeyboardKey.keyW));
    d.handle(down(LogicalKeyboardKey.arrowRight));
    expect(input.sublist(0, 4), [1, 0, 1, 0]);
    d.handle(down(LogicalKeyboardKey.keyB));
    expect(input[In.horn], 1);
    d.release();
    expect(input[In.horn], 0);
    expect(input.sublist(0, 4), [0, 0, 0, 0]);
  });

  testWidgets('HUD paints extreme telemetry without throwing', (tester) async {
    final t = Float32List(Tel.length)
      ..[Tel.ready] = 1
      ..[Tel.speed] = 312
      ..[Tel.rpm] = 9000
      ..[Tel.rpmMax] = 8200
      ..[Tel.gear] = -1
      ..[Tel.lap] = 754.32
      ..[Tel.surface] = 7;
    await tester.pumpWidget(
      Center(
        child: CustomPaint(
          size: const Size(800, 600),
          painter: HudPainter(t, repaint: null),
        ),
      ),
    );
    expect(tester.takeException(), isNull);
  });
}
