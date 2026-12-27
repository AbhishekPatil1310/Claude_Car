# Task: port Carrace to run natively on Windows

You are working in an already cloned copy of
<https://github.com/AbhishekPatil1310/Claude_Car> on a Windows laptop. Make the
game build and run natively on Windows. Do not use WSL, a virtual machine or
Ubuntu.

## Before changing anything

1. Read `README.md`, `WINDOWS.md` and `docs/`. `WINDOWS.md` describes the Ubuntu
   route, which I am not using.
2. Check this laptop's GPU, driver and installed tools. Ask me before installing
   anything.
3. Work on a new branch named `windows-port`.

## The project

It is a Flutter app (`lib/`) on a C++17 engine (`native/`) with an OpenGL ES 3.2
deferred renderer, using EGL. It was developed with Flutter 3.47.1. Only Linux
works today; `windows/` is an unused Flutter template.

## Known work (you may find more)

- **Graphics.** Flutter on Windows renders through ANGLE, whose Direct3D 11
  backend does not provide full OpenGL ES 3.2. Check what the engine actually
  needs, including `GL_EXT_clip_control`. Compare the options, such as adapting to
  ES 3.1 or using a desktop OpenGL 4.5 context with adapted shaders, and how each
  would get frames into a Flutter texture. Tell me your choice and why before the
  full port.
- **Prove it early.** First show one engine-rendered frame in the Flutter window
  on this laptop.
- **Flutter host.** Write a Windows equivalent of
  `linux/runner/engine_texture.cc`.
- **Linux assumptions.** Fix `libcarrace_engine.so` and `Platform.isLinux` in
  `lib/engine/`, `HOME` paths, `__attribute__` symbol exports, and the compiler
  flags and linked libraries in `native/CMakeLists.txt`.
- **Data files.** Bundle `native/shaders` and `assets/models` with the Windows
  build, as `linux/CMakeLists.txt` does.

## Rules

- Keep the Linux build working.
- Keep the physics and car handling unchanged.
- Do not reduce visual quality to make it run without telling me.
- Do not push anything unless I ask.

## Done when

- `flutter build windows --release` succeeds.
- The game starts, all three cars can be driven, and sound works.
- The native tests and `flutter test` pass, or you explain each failure.
- You report the frame rate on this laptop and any difference from the Linux
  version described in the docs.
- You give me a zip of the release folder that runs on another Windows laptop
  without development tools.
- `WINDOWS.md` and `README.md` describe how to build and play on Windows.

If something cannot be done on this laptop, stop and tell me what blocks it and
what my options are.
