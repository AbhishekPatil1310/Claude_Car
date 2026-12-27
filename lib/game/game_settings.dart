import 'package:flutter/foundation.dart';

import '../engine/engine_bindings.dart';

/// Jump targets. Order mirrors kSpots in native/src/engine.cpp.
const kSpots = [
  'Forest highway',
  'Lakeside tunnel',
  'Mountain switchbacks',
  'Frozen lake',
  'Mud trail',
  'Dune track',
  'Pass descent',
  'Snow pass',
  'Lake shore',
];
const kCameras = ['Chase', 'Hood', 'Wheel', 'Cockpit'];
const kWeathers = ['Clear', 'Overcast', 'Rain', 'Snow', 'Fog'];
const kDrivetrains = ['AWD', 'RWD', 'FWD'];

/// Selectable cars, in the order of native/src/sim/vehicle.h, each with the
/// drivetrain and paint it is meant to have.
const kCars = [
  (name: 'Concept', drive: 0, paint: 0),
  (name: 'Desert racer', drive: 0, paint: 0),
  (name: 'Muscle', drive: 1, paint: 3),
];
const kPaints = ['Carmine', 'Pearl', 'Graphite', 'Blue'];
const kQualities = ['Low', 'Medium', 'High'];
const kHeadlights = ['Off', 'On', 'Auto'];
const kPhotoCamera = 4;

/// Typed, notifying view over the engine's input block. The shared memory is
/// the single source of truth, so there is no second copy to fall out of sync.
class GameSettings extends ChangeNotifier {
  GameSettings(this._input) {
    _input[In.autoGearbox] = 1;
    _input[In.abs] = 1;
    _input[In.tcs] = 1;
    _input[In.renderScale] = 0.6;
    _input[In.quality] = 1;
    _input[In.motionBlur] = 0.5;
    _input[In.volume] = 0.8;
  }

  final Float32List _input;
  bool _hud = true;
  int _driveCamera = 0;
  double _unmuted = 0.8;

  double operator [](int slot) => _input[slot];
  void operator []=(int slot, double value) {
    if (_input[slot] == value) return;
    _input[slot] = value;
    notifyListeners();
  }

  int index(int slot) => _input[slot].round();
  bool flag(int slot) => _input[slot] > 0.5;
  void toggle(int slot) => this[slot] = flag(slot) ? 0 : 1;

  bool get hudVisible => _hud;
  void toggleHud() {
    _hud = !_hud;
    notifyListeners();
  }

  /// Swaps the car where it stands and gives it its own drivetrain and paint.
  void selectCar(int i) {
    final c = kCars[i % kCars.length];
    _input[In.drivetrain] = c.drive.toDouble();
    _input[In.paint] = c.paint.toDouble();
    _input[In.car] = (i % kCars.length).toDouble();
    notifyListeners();
  }

  /// Silences the game, or restores the level it had before.
  void toggleMute() {
    final v = _input[In.volume];
    if (v > 0) _unmuted = v;
    this[In.volume] = v > 0 ? 0 : _unmuted;
  }

  bool get photoMode => index(In.camera) == kPhotoCamera;

  void nextCamera() {
    if (photoMode) return;
    _input[In.lookX] = 0;
    _input[In.lookY] = 0;
    this[In.camera] = ((index(In.camera) + 1) % kCameras.length).toDouble();
  }

  /// Freezes the simulation and hands the camera to the mouse.
  void togglePhoto() {
    if (photoMode) {
      _input[In.paused] = 0;
      _input[In.lookX] = 0;
      _input[In.lookY] = 0;
      _input[In.photoExposure] = 0;
      _input[In.camera] = _driveCamera.toDouble();
    } else {
      _driveCamera = index(In.camera);
      _input[In.paused] = 1;
      _input[In.lookX] = 0.7;
      _input[In.lookY] = 0.18;
      _input[In.photoDistance] = 6;
      _input[In.photoFov] = 42;
      _input[In.camera] = kPhotoCamera.toDouble();
    }
    notifyListeners();
  }
}
