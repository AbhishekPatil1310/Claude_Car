import 'package:flutter/gestures.dart';
import 'package:flutter/material.dart';
import 'package:flutter/scheduler.dart';
import 'package:flutter/services.dart';

import '../engine/engine_bindings.dart';
import '../engine/game_engine.dart';
import '../game/game_settings.dart';
import '../hud/hud_painter.dart';
import '../input/drive_input.dart';
import 'settings_panel.dart';

class GameScreen extends StatefulWidget {
  const GameScreen({super.key, required this.engine});

  final GameEngine engine;

  @override
  State<GameScreen> createState() => _GameScreenState();
}

class _Pulse extends ChangeNotifier {
  void fire() => notifyListeners();
}

class _GameScreenState extends State<GameScreen>
    with SingleTickerProviderStateMixin {
  late final GameSettings settings = GameSettings(widget.engine.input);
  late final DriveInput drive = DriveInput(widget.engine.input);
  final _pulse = _Pulse();
  final _ready = ValueNotifier<double>(0);
  final _focus = FocusNode();
  late final Ticker _ticker;
  late final AppLifecycleListener _lifecycle;
  bool _menu = false;
  Size _lastSize = Size.zero;

  GameEngine get engine => widget.engine;

  @override
  void initState() {
    super.initState();
    _ticker = createTicker((_) {
      _ready.value = engine.telemetry[Tel.ready];
      _pulse.fire();
    })..start();
    _lifecycle = AppLifecycleListener(onInactive: drive.release);
  }

  @override
  void dispose() {
    _ticker.dispose();
    _lifecycle.dispose();
    _focus.dispose();
    _pulse.dispose();
    _ready.dispose();
    settings.dispose();
    super.dispose();
  }

  void _setMenu(bool open) {
    drive.release();
    if (!settings.photoMode) engine.input[In.paused] = open ? 1 : 0;
    setState(() => _menu = open);
    if (!open) _focus.requestFocus();
  }

  void _capture() {
    final path = engine.screenshot();
    ScaffoldMessenger.of(context)
      ..clearSnackBars()
      ..showSnackBar(
        SnackBar(
          content: Text('Saved $path'),
          width: 520,
          behavior: SnackBarBehavior.floating,
        ),
      );
  }

  KeyEventResult _onKey(FocusNode node, KeyEvent event) {
    if (event is KeyDownEvent) {
      switch (event.logicalKey) {
        case LogicalKeyboardKey.escape:
          settings.photoMode ? settings.togglePhoto() : _setMenu(!_menu);
          return KeyEventResult.handled;
        case LogicalKeyboardKey.f5:
          engine.bindings.reloadShaders();
          return KeyEventResult.handled;
        case LogicalKeyboardKey.f12:
          _capture();
          return KeyEventResult.handled;
      }
      if (_menu) return KeyEventResult.ignored;
      switch (event.logicalKey) {
        case LogicalKeyboardKey.keyC:
          settings.nextCamera();
        case LogicalKeyboardKey.keyV:
          if (!settings.photoMode) {
            settings.selectCar(settings.index(In.car) + 1);
          }
        case LogicalKeyboardKey.keyP:
          drive.release();
          settings.togglePhoto();
        case LogicalKeyboardKey.keyE:
          engine.pulse(In.shiftUp);
        case LogicalKeyboardKey.keyQ:
          engine.pulse(In.shiftDown);
        case LogicalKeyboardKey.keyR:
          engine.pulse(In.reset);
        case LogicalKeyboardKey.keyT:
          engine.pulse(In.repair);
        case LogicalKeyboardKey.keyL:
          settings[In.headlights] = settings[In.headlights] == 1 ? 0 : 1;
        case LogicalKeyboardKey.keyG:
          settings.toggle(In.autopilot);
        case LogicalKeyboardKey.keyH:
          settings.toggleHud();
        case LogicalKeyboardKey.keyM:
          settings.toggleMute();
      }
    }
    if (_menu) return KeyEventResult.ignored;
    return drive.handle(event)
        ? KeyEventResult.handled
        : KeyEventResult.ignored;
  }

  void _look(DragUpdateDetails d) {
    final s = settings.photoMode ? 1.0 : -1.0, input = engine.input;
    input[In.lookX] -= d.delta.dx * .006 * s;
    input[In.lookY] = (input[In.lookY] + d.delta.dy * .005).clamp(-.35, 1.4);
  }

  @override
  Widget build(BuildContext context) {
    return Focus(
      focusNode: _focus,
      autofocus: true,
      onKeyEvent: _onKey,
      child: Scaffold(
        backgroundColor: Colors.black,
        body: LayoutBuilder(
          builder: (context, box) {
            final size = box.biggest * MediaQuery.devicePixelRatioOf(context);
            if (size != _lastSize) {
              _lastSize = size;
              engine.bindings.resize(size.width.round(), size.height.round());
            }
            return ListenableBuilder(
              listenable: Listenable.merge([settings, _ready]),
              builder: (context, _) => Stack(
                fit: StackFit.expand,
                children: [
                  Listener(
                    onPointerSignal: (e) {
                      if (e is PointerScrollEvent && settings.photoMode) {
                        settings[In.photoDistance] =
                            (settings[In.photoDistance] *
                                    (1 + e.scrollDelta.dy * .001))
                                .clamp(1.8, 40);
                      }
                    },
                    child: GestureDetector(
                      onTap: _focus.requestFocus,
                      onPanUpdate: _look,
                      onPanEnd: (_) {
                        if (settings.photoMode) return;
                        engine.input[In.lookX] = 0;
                        engine.input[In.lookY] = 0;
                      },
                      child: Texture(textureId: engine.textureId),
                    ),
                  ),
                  if (_ready.value < 0)
                    _Message(
                      'The renderer could not start.\n\n${engine.bindings.lastError()}',
                    )
                  else if (_ready.value < 1)
                    const _Message('Building the world…')
                  else if (!settings.photoMode && settings.hudVisible) ...[
                    IgnorePointer(
                      child: RepaintBoundary(
                        child: CustomPaint(
                          painter: HudPainter(
                            engine.telemetry,
                            repaint: _pulse,
                          ),
                        ),
                      ),
                    ),
                    const Positioned(
                      left: 0,
                      right: 0,
                      bottom: 16,
                      child: Text(
                        'WASD drive   Space handbrake   B horn   V car   C camera   P photo   R reset   M mute   Esc menu',
                        textAlign: TextAlign.center,
                        style: TextStyle(
                          fontSize: 12,
                          color: Color(0xAAF4F6F8),
                          shadows: [Shadow(blurRadius: 4)],
                        ),
                      ),
                    ),
                  ],
                  if (settings.photoMode && !_menu) _photoBar(),
                  if (_menu)
                    SettingsPanel(
                      engine: engine,
                      settings: settings,
                      onClose: () => _setMenu(false),
                    ),
                ],
              ),
            );
          },
        ),
      ),
    );
  }

  Widget _photoBar() => Align(
    alignment: Alignment.bottomCenter,
    child: Container(
      margin: const EdgeInsets.all(20),
      padding: const EdgeInsets.symmetric(horizontal: 20, vertical: 8),
      decoration: BoxDecoration(
        color: const Color(0xD914181C),
        borderRadius: BorderRadius.circular(8),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          const Text('Zoom'),
          SizedBox(
            width: 180,
            child: Slider(
              value: settings[In.photoFov].clamp(12, 95),
              min: 12,
              max: 95,
              onChanged: (v) => settings[In.photoFov] = v,
            ),
          ),
          const Text('Exposure'),
          SizedBox(
            width: 180,
            child: Slider(
              value: settings[In.photoExposure].clamp(-3, 3),
              min: -3,
              max: 3,
              onChanged: (v) => settings[In.photoExposure] = v,
            ),
          ),
          FilledButton(onPressed: _capture, child: const Text('Save photo')),
          const SizedBox(width: 8),
          TextButton(
            onPressed: settings.togglePhoto,
            child: const Text('Back to driving'),
          ),
        ],
      ),
    ),
  );
}

class _Message extends StatelessWidget {
  const _Message(this.text);

  final String text;

  @override
  Widget build(BuildContext context) => ColoredBox(
    color: const Color(0xFF14181C),
    child: Center(child: SelectableText(text, textAlign: TextAlign.center)),
  );
}
