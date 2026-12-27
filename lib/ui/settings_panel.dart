import 'package:flutter/material.dart';

import '../engine/engine_bindings.dart';
import '../engine/game_engine.dart';
import '../game/game_settings.dart';

class SettingsPanel extends StatelessWidget {
  const SettingsPanel({
    super.key,
    required this.engine,
    required this.settings,
    required this.onClose,
  });

  final GameEngine engine;
  final GameSettings settings;
  final VoidCallback onClose;

  @override
  Widget build(BuildContext context) {
    return Align(
      alignment: Alignment.centerRight,
      child: Material(
        color: const Color(0xF014181C),
        child: SizedBox(
          width: 380,
          child: ListenableBuilder(
            listenable: settings,
            builder: (context, _) => ListView(
              padding: const EdgeInsets.fromLTRB(24, 16, 24, 32),
              children: [
                Row(
                  children: [
                    Expanded(
                      child: Text(
                        'Paused',
                        style: Theme.of(context).textTheme.headlineSmall,
                      ),
                    ),
                    FilledButton(
                      onPressed: onClose,
                      child: const Text('Drive'),
                    ),
                  ],
                ),
                _heading(context, 'Go to'),
                Wrap(
                  spacing: 8,
                  runSpacing: 8,
                  children: [
                    for (final (i, name) in kSpots.indexed)
                      ActionChip(
                        label: Text(name),
                        onPressed: () {
                          engine.teleport(i);
                          onClose();
                        },
                      ),
                  ],
                ),
                _heading(context, 'Sound'),
                if (engine.telemetry[Tel.audio] < 0)
                  Text(
                    'No sound output found. Connect one and restart the game.',
                    style: Theme.of(context).textTheme.bodySmall,
                  )
                else
                  _slider(
                    context,
                    'Volume',
                    In.volume,
                    0,
                    1,
                    (v) => v == 0 ? 'muted' : '${(v * 100).round()}%',
                  ),
                _heading(context, 'World'),
                _choice(context, 'Weather', In.weather, kWeathers),
                _slider(context, 'Time of day', In.timeOfDay, 0, 24, _hours),
                _slider(
                  context,
                  'Day speed',
                  In.timeSpeed,
                  0,
                  0.2,
                  (v) => v == 0
                      ? 'stopped'
                      : '${(v * 60).toStringAsFixed(1)} h/min',
                ),
                _heading(context, 'Car'),
                _choice(context, 'Model', In.car, [
                  for (final c in kCars) c.name,
                ], onSelected: settings.selectCar),
                _choice(context, 'Drive', In.drivetrain, kDrivetrains),
                _choice(context, 'Paint', In.paint, kPaints),
                _choice(context, 'Headlights', In.headlights, kHeadlights),
                _toggle('ABS', In.abs),
                _toggle('Traction control', In.tcs),
                _toggle('Automatic gearbox', In.autoGearbox),
                _toggle('Autopilot', In.autopilot),
                _heading(context, 'Graphics'),
                Text(
                  '${engine.telemetry[Tel.fps].round()} fps, '
                  'GPU ${engine.telemetry[Tel.gpuMs].toStringAsFixed(1)} ms',
                  style: Theme.of(context).textTheme.bodySmall,
                ),
                _choice(context, 'Quality', In.quality, kQualities),
                _slider(
                  context,
                  'Render scale',
                  In.renderScale,
                  0.4,
                  1,
                  (v) => '${(v * 100).round()}%',
                ),
                _slider(
                  context,
                  'Motion blur',
                  In.motionBlur,
                  0,
                  1,
                  (v) => '${(v * 100).round()}%',
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }

  static String _hours(double v) {
    final m = (v * 60).round() % 1440;
    return '${m ~/ 60}:${(m % 60).toString().padLeft(2, '0')}';
  }

  Widget _heading(BuildContext context, String text) => Padding(
    padding: const EdgeInsets.only(top: 24, bottom: 8),
    child: Text(text, style: Theme.of(context).textTheme.titleMedium),
  );

  Widget _choice(
    BuildContext context,
    String label,
    int slot,
    List<String> names, {
    void Function(int)? onSelected,
  }) => Padding(
    padding: const EdgeInsets.symmetric(vertical: 6),
    child: Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(label, style: Theme.of(context).textTheme.bodySmall),
        const SizedBox(height: 4),
        Wrap(
          spacing: 6,
          runSpacing: 6,
          children: [
            for (final (i, name) in names.indexed)
              ChoiceChip(
                label: Text(name),
                showCheckmark: false,
                selected: settings.index(slot) == i,
                onSelected: (_) => onSelected != null
                    ? onSelected(i)
                    : settings[slot] = i.toDouble(),
              ),
          ],
        ),
      ],
    ),
  );

  Widget _toggle(String label, int slot) => SwitchListTile(
    contentPadding: EdgeInsets.zero,
    dense: true,
    title: Text(label),
    value: settings.flag(slot),
    onChanged: (_) => settings.toggle(slot),
  );

  Widget _slider(
    BuildContext context,
    String label,
    int slot,
    double min,
    double max,
    String Function(double) format,
  ) {
    final value = settings[slot].clamp(min, max);
    return Column(
      children: [
        Row(
          mainAxisAlignment: MainAxisAlignment.spaceBetween,
          children: [
            Text(label, style: Theme.of(context).textTheme.bodySmall),
            Text(format(value), style: Theme.of(context).textTheme.bodySmall),
          ],
        ),
        Slider(
          value: value,
          min: min,
          max: max,
          onChanged: (v) => settings[slot] = v,
        ),
      ],
    );
  }
}
