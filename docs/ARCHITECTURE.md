# Architecture

## Threads

| Thread | Work |
|---|---|
| Flutter UI / raster | Menu, HUD, input. Composites the engine's texture. |
| Simulation | Fixed 240 Hz ticks; publishes a snapshot for the renderer. |
| Render | Owns a GL context that shares textures with Flutter's. Interpolates snapshots, draws into one of three RGBA8 textures, publishes it after a fence. Capped near 60 fps. |
| Audio callback | Synthesises 48 kHz stereo from the latest physics tick. Never blocks or allocates. See [AUDIO.md](AUDIO.md). |
| Streaming workers | Build terrain chunks and scatter on the CPU. They never call GL; the render thread uploads. |

Physics never waits for rendering, and neither waits for Dart.

## Dart to native

[`carrace_api.h`](../native/include/carrace_api.h) is the whole interface.
`CrInput` (40 floats) and `CrTelemetry` (56 floats) are plain structs that Dart
views as `Float32List`, so per-frame traffic makes no calls and no copies. Slot
order is mirrored in `lib/engine/engine_bindings.dart`; change both together.

One-shot actions (shift, reset, repair, teleport) are counters that Dart
increments, so a press is not lost between ticks.

Startup: Dart calls `cr_create`, then asks the runner for a texture over the
`carrace/host` channel. The first time Flutter draws that texture, the runner
calls `cr_attach_current_context`, which creates the shared context and starts
the threads. `CrTelemetry.ready` becomes 1 when rendering works, or -1 on
failure, with the reason in `cr_last_error`.

## Simulation

Entities are ids with plain-data components
([`components.h`](../native/src/sim/components.h)): `RigidBody`, `Controls`,
`Drivetrain`, `Wheel`, `Damage`, `Checkpoint`, `RaceTimer`. Systems in `sim.cpp`
run over them every tick. Each wheel is its own entity with its own suspension,
spin, and combined-slip magic-formula tyre; grip comes from the surface under
that wheel. Weight transfer is not scripted: it follows from the suspension
forces.

Extension points:

- **Cars:** add a row to `vehicle()` in
  [`vehicle.h`](../native/src/sim/vehicle.h) (physics, collision box, cameras,
  lights, model), an engine in `engineSpec()` in `audio/engine_voice.cpp`, and an
  entry in `kCars` in `lib/game/game_settings.dart`. Raise `kVehicles`.
- **Car models:** `tools/models/*.py` build a GLB in Blender 4.2:
  `blender -b --python tools/models/muscle.py -- assets/models/Muscle.glb`.
  Parts are nodes named `Part:Body`, `Part:Steering`, `Part:WheelL`, `Part:BrakeL`
  and so on. Material names choose the shading (see `car_model.cpp`).
- **Damage:** `cr_deform` dents the body at a vehicle-space point. Collisions
  use the same path. The shader applies up to eight dents.
- **Surfaces:** add to the `Surf` enum and its grip values in `world`.
- **Scenic jumps:** `kSpots` in `engine.cpp`, mirrored in
  `lib/game/game_settings.dart`.

## World

`World` is a pure function of position: height, biome weights, roads, tunnels
and scatter. Physics and rendering sample the same functions, so wheels touch
the ground that is drawn. Terrain streams in chunks whose vertices morph to the
coarser level before a switch, which avoids popping and seams.

## Porting to another platform

The engine needs OpenGL ES 3.2 and a host that can share a GL texture with
Flutter.

- **Android:** closest fit. Build `native/` with the NDK, load the assets from a
  real directory (or change the loader to read the APK), render to a
  `SurfaceTexture` from Flutter's texture registry, and add touch controls.
- **Windows:** create a native OpenGL context (WGL) instead of EGL, and copy or
  share each frame with Flutter as a D3D texture. ANGLE is unlikely to work: it
  would have to provide ES 3.2.
- **macOS / iOS:** need a Metal or Vulkan (MoltenVK) backend; Apple's GL stops
  short of what the shaders use.
- **Web:** `dart:ffi` is unavailable, and WebGL 2 is below ES 3.2.

On each, implement the host side of `carrace_api.h` (attach, acquire frame) and
lift the platform check in `lib/engine/game_engine.dart`.
