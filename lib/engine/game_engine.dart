import 'dart:io';
import 'dart:isolate';
import 'dart:typed_data';

import 'package:flutter/services.dart';

import 'engine_bindings.dart';

/// Owns the native engine and the texture Flutter composites it through.
class GameEngine {
  GameEngine._(this.bindings, this.textureId);

  static const _host = MethodChannel('carrace/host');

  final EngineBindings bindings;
  final int textureId;

  Float32List get input => bindings.input;
  Float32List get telemetry => bindings.telemetry;

  static Future<GameEngine> start() async {
    if (!Platform.isLinux) {
      throw UnsupportedError(
        'The renderer is wired up for Linux desktop only. '
        'See docs/ARCHITECTURE.md for what another platform needs.',
      );
    }
    final assets =
        '${File(Platform.resolvedExecutable).parent.path}/data/carrace';
    final address = await Isolate.run(() => EngineBindings.create(assets));
    final bindings = EngineBindings.fromHandle(address);
    final id = await _host.invokeMethod<int>('createTexture');
    return GameEngine._(bindings, id!);
  }

  /// One-shot actions are press counters: the engine reacts to the change, so a
  /// press can never be missed between two simulation ticks.
  void pulse(int slot) => input[slot] = (input[slot] + 1) % 65536;

  void teleport(int spot) {
    input[In.teleportTarget] = spot.toDouble();
    pulse(In.teleport);
  }

  String screenshot() {
    final home = Platform.environment['HOME'] ?? Directory.systemTemp.path;
    final pictures = Directory('$home/Pictures');
    final dir = pictures.existsSync() ? pictures.path : home;
    final path = '$dir/carrace_${DateTime.now().millisecondsSinceEpoch}.png';
    bindings.screenshot(path);
    return path;
  }
}
