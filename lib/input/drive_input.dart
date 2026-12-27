import 'dart:typed_data';

import 'package:flutter/services.dart';

import '../engine/engine_bindings.dart';

/// Turns held keys into analogue targets. Smoothing happens in the 240 Hz
/// simulation, so this only writes on key events and costs nothing per frame.
class DriveInput {
  DriveInput(this._input);

  final Float32List _input;
  final _held = <LogicalKeyboardKey>{};

  static final _throttle = {
    LogicalKeyboardKey.keyW,
    LogicalKeyboardKey.arrowUp,
  };
  static final _brake = {LogicalKeyboardKey.keyS, LogicalKeyboardKey.arrowDown};
  static final _left = {LogicalKeyboardKey.keyA, LogicalKeyboardKey.arrowLeft};
  static final _right = {
    LogicalKeyboardKey.keyD,
    LogicalKeyboardKey.arrowRight,
  };
  static final _handbrake = {LogicalKeyboardKey.space};
  static final _horn = {LogicalKeyboardKey.keyB};
  static final _all = {
    ..._throttle,
    ..._brake,
    ..._left,
    ..._right,
    ..._handbrake,
    ..._horn,
  };

  /// Returns true when the event was a driving key.
  bool handle(KeyEvent event) {
    final key = event.logicalKey;
    if (!_all.contains(key)) return false;
    if (event is KeyUpEvent) {
      _held.remove(key);
    } else {
      _held.add(key);
    }
    _apply();
    return true;
  }

  /// Called when the window loses focus or a menu opens; key-up may never come.
  void release() {
    _held.clear();
    _apply();
  }

  double _axis(Set<LogicalKeyboardKey> keys) =>
      _held.any(keys.contains) ? 1 : 0;

  void _apply() {
    _input[In.throttle] = _axis(_throttle);
    _input[In.brake] = _axis(_brake);
    _input[In.steer] = _axis(_right) - _axis(_left);
    _input[In.handbrake] = _axis(_handbrake);
    _input[In.horn] = _axis(_horn);
  }
}
