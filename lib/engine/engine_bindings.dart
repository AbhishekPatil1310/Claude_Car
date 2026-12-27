import 'dart:ffi';
import 'dart:typed_data';

import 'package:ffi/ffi.dart';

/// Slot indices into `CrInput` (native/include/carrace_api.h). All float32.
abstract final class In {
  static const throttle = 0, brake = 1, steer = 2, handbrake = 3;
  static const shiftUp = 4, shiftDown = 5, reset = 6, repair = 7;
  static const abs = 8, tcs = 9, autoGearbox = 10, drivetrain = 11;
  static const camera = 12, lookX = 13, lookY = 14;
  static const photoDistance = 15, photoFov = 16, photoExposure = 17;
  static const paused = 18, timeOfDay = 19, timeSpeed = 20, weather = 21;
  static const headlights = 22, renderScale = 23, quality = 24, motionBlur = 25;
  static const paint = 26, teleport = 27, teleportTarget = 28, autopilot = 29;
  static const volume = 30, horn = 31, car = 32;
  static const length = 40;
}

/// Slot indices into `CrTelemetry`.
abstract final class Tel {
  static const speed = 0, rpm = 1, rpmMax = 2, gear = 3;
  static const throttle = 4, brake = 5, steer = 6, handbrake = 7;
  static const grip = 8, slip = 12, load = 16, travel = 20, surface = 24;
  static const absActive = 28, tcsActive = 29, gLong = 30, gLat = 31;
  static const x = 32, y = 33, z = 34, heading = 35;
  static const checkpoint = 36, checkpointCount = 37, lap = 38, lastLap = 39;
  static const bestLap = 40, checkpointDistance = 41, checkpointBearing = 42;
  static const damage = 43, timeOfDay = 44, fps = 45, gpuMs = 46, simUs = 47;
  static const ready = 48, streaming = 49, onRoad = 50;
  static const audio = 51;
  static const length = 56;
}

typedef _PtrFn = Pointer<Float> Function(Pointer<Void>);

/// Raw FFI surface. Per-frame data never goes through calls: [input] and
/// [telemetry] are views over memory the engine threads read and write.
class EngineBindings {
  EngineBindings._(this._lib, this.handle)
    : input = _lib
          .lookupFunction<_PtrFn, _PtrFn>('cr_input')(handle)
          .asTypedList(In.length),
      telemetry = _lib
          .lookupFunction<_PtrFn, _PtrFn>('cr_telemetry')(handle)
          .asTypedList(Tel.length);

  factory EngineBindings.fromHandle(int address, {String library = _name}) =>
      EngineBindings._(
        DynamicLibrary.open(library),
        Pointer.fromAddress(address),
      );

  static const _name = 'libcarrace_engine.so';

  /// Builds the world (about half a second); run it off the UI isolate.
  static int create(String assetDir, {String library = _name}) {
    final fn = DynamicLibrary.open(library)
        .lookupFunction<
          Pointer<Void> Function(Pointer<Utf8>),
          Pointer<Void> Function(Pointer<Utf8>)
        >('cr_create');
    return using((a) => fn(assetDir.toNativeUtf8(allocator: a)).address);
  }

  final DynamicLibrary _lib;
  final Pointer<Void> handle;
  final Float32List input;
  final Float32List telemetry;

  late final void Function(Pointer<Void>, int, int) _resize = _lib
      .lookupFunction<
        Void Function(Pointer<Void>, Int32, Int32),
        void Function(Pointer<Void>, int, int)
      >('cr_resize');
  late final void Function(Pointer<Void>, Pointer<Utf8>) _screenshot = _lib
      .lookupFunction<
        Void Function(Pointer<Void>, Pointer<Utf8>),
        void Function(Pointer<Void>, Pointer<Utf8>)
      >('cr_screenshot');
  late final void Function(Pointer<Void>) _reload = _lib
      .lookupFunction<
        Void Function(Pointer<Void>),
        void Function(Pointer<Void>)
      >('cr_reload_shaders');
  late final int Function(Pointer<Void>, Pointer<Utf8>, int) _lastError = _lib
      .lookupFunction<
        Int32 Function(Pointer<Void>, Pointer<Utf8>, Int32),
        int Function(Pointer<Void>, Pointer<Utf8>, int)
      >('cr_last_error');
  late final void Function(Pointer<Void>) _destroy = _lib
      .lookupFunction<
        Void Function(Pointer<Void>),
        void Function(Pointer<Void>)
      >('cr_destroy');

  void resize(int width, int height) => _resize(handle, width, height);
  void reloadShaders() => _reload(handle);
  void destroy() => _destroy(handle);
  void screenshot(String path) =>
      using((a) => _screenshot(handle, path.toNativeUtf8(allocator: a)));
  String lastError() => using((a) {
    final buffer = a<Uint8>(8192).cast<Utf8>();
    _lastError(handle, buffer, 8192);
    return buffer.toDartString();
  });
}
