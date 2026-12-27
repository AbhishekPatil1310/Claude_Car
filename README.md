# Carrace

An open-world driving game: a Flutter app on top of a native C++17 engine with a
deferred OpenGL ES 3.2 renderer and a 240 Hz vehicle simulation. The world is
procedural: a forest highway with tunnels, a mountain pass with switchbacks, a
mud trail, dunes and a frozen lake.

**Runs on Linux desktop only.** The Android, iOS, macOS, Windows and web folders
are untouched Flutter scaffolding. To play on a Windows laptop, see
[WINDOWS.md](WINDOWS.md).

## Run

Needs Flutter with Linux desktop support, a C++17 compiler, CMake, and a driver
with OpenGL ES 3.2 and `GL_EXT_clip_control`. Developed on Ubuntu 22.04 with
Intel Iris Xe (Mesa 23.2).

```sh
flutter run -d linux --release
```

At 1280x720 on that machine, default settings (medium quality, 0.6 render scale)
hold 60 fps. Larger windows cost more; lower the render scale or quality in the
Esc menu.

## Controls

| Key | Action | Key | Action |
|---|---|---|---|
| W A S D / arrows | Drive | C | Next camera |
| Space | Handbrake | P | Photo mode |
| Q / E | Shift down / up | L | Lights |
| R | Reset to road | G | Autopilot |
| T | Repair | H | Hide HUD |
| B | Horn (hold) | M | Mute |
| V | Next car | | |
| Esc | Menu: volume, weather, time, drivetrain, ABS/TCS, graphics | F12 | Screenshot |
| F5 | Reload shaders | | |

## Cars

| Car | Engine | Drive | Best at |
|---|---|---|---|
| Concept | V10, 8200 rpm | AWD | Tarmac |
| Desert racer | Flat-plane V8, 8500 rpm | AWD | Sand, mud, snow |
| Muscle | Cross-plane big-block V8, 6000 rpm, four-speed | RWD | Straights, sliding |

## Test

```sh
cmake -S native -B build/native -DCMAKE_BUILD_TYPE=Release
cmake --build build/native -j
ctest --test-dir build/native -j5 --output-on-failure   # physics, world and audio
flutter analyze
flutter test                                            # needs build/native
```

## Layout

```
lib/engine/     FFI bindings and engine lifecycle
lib/game/       settings model
lib/input/      keyboard to analogue input
lib/hud/        HUD painter
lib/ui/         game screen and settings menu
linux/runner/   GTK host; exposes the engine's frame as a Flutter texture
native/include/ C ABI
native/src/     core, world, sim, render, audio, engine.cpp
native/shaders/ GLSL ES
native/tests/   physics and audio tests
native/tools/   headless renderer, sound renderer
assets/models/  car models and the Concept's licence
tools/models/   Blender scripts that build the other two cars
docs/           ARCHITECTURE.md, RENDERING.md, AUDIO.md
```

## Developing the sound

All sound is synthesised; there are no audio files. `sound_render` writes a
scripted drive to a WAV without a sound card:

```sh
build/native/sound_render out.wav scene=drive camera=3 wet=1 precip=1 sec=10
```

Scenes: `drive` (autopilot), `launch`, `rev`, `brake`, `skid`, `crash`, `idle`.
See [docs/AUDIO.md](docs/AUDIO.md).

## Developing the renderer

`headless` renders a scene to PNG without a window:

```sh
mkdir -p build/assets
ln -sfn "$PWD/native/shaders" build/assets/shaders
ln -sfn "$PWD/assets/models" build/assets/models
build/native/headless build/assets out.png spot=3 weather=0 time_of_day=17 w=1280 h=720
```

Options are `key=value`: `spot`, `camera`, `weather`, `time_of_day`, `quality`,
`render_scale`, `autopilot`, `warm` (seconds simulated first), `bench` (frames
to time), `debug=1` (GL debug output).

| Environment variable | Effect |
|---|---|
| `CR_FPS=1` | Log fps, GPU time and simulation cost (app only) |
| `CR_PROFILE=1` | Log GPU cost per pass; slows rendering |
| `CR_TIME_SHADERS=1` | Log compile time per shader |

## Credits

- Car model: "Car Concept" from the Khronos glTF Sample Assets, CC BY 4.0. See
  [the licence file](assets/models/CarConcept.LICENSE.md). Attribution must stay
  with any distribution. The licence excludes the Khronos logos. The licence-plate
  logo is not loaded, but the tyre texture still shows "KHRONOS" lettering;
  remove it before distributing the game.
- Desert racer and Muscle: original models made for this project, without
  manufacturer badges.
- [miniaudio](https://miniaud.io) (public domain / MIT-0).
- [cgltf](https://github.com/jkuhlmann/cgltf) (MIT) and
  [stb](https://github.com/nothings/stb) (MIT / public domain).
