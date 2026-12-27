import 'dart:math' as math;
import 'dart:typed_data';

import 'package:flutter/material.dart';

import '../engine/engine_bindings.dart';

/// Caches one laid-out glyph per character so numbers can change every frame
/// without text layout or string building.
class _Glyphs {
  _Glyphs(TextStyle style, String chars) {
    for (final c in chars.codeUnits) {
      final painter = TextPainter(
        text: TextSpan(text: String.fromCharCode(c), style: style),
        textDirection: TextDirection.ltr,
      )..layout();
      _map[c] = painter;
      if (c >= 48 && c <= 57) digit = math.max(digit, painter.width);
    }
  }

  final _map = <int, TextPainter>{};
  double digit = 0;

  double char(Canvas canvas, int code, double x, double y) {
    final p = _map[code]!;
    p.paint(canvas, Offset(x, y));
    return p.width;
  }

  /// Right-aligned integer; returns the left edge.
  double integer(
    Canvas canvas,
    int value,
    double right,
    double y, {
    int pad = 1,
  }) {
    var v = value, x = right, n = 0;
    do {
      x -= digit;
      final p = _map[48 + v % 10]!;
      p.paint(canvas, Offset(x + (digit - p.width) / 2, y));
      v ~/= 10;
      n++;
    } while (v > 0 || n < pad);
    return x;
  }

  /// m:ss.cc, right-aligned.
  void time(Canvas canvas, double seconds, double right, double y) {
    final cs = (seconds * 100).floor();
    var x = integer(canvas, cs % 100, right, y, pad: 2);
    x -= _map[46]!.width;
    char(canvas, 46, x, y);
    x = integer(canvas, (cs ~/ 100) % 60, x, y, pad: 2);
    x -= _map[58]!.width;
    char(canvas, 58, x, y);
    integer(canvas, cs ~/ 6000, x, y);
  }
}

/// Driving telemetry drawn straight from the engine's shared memory.
class HudPainter extends CustomPainter {
  HudPainter(this.t, {required super.repaint});

  final Float32List t;

  static const _ink = Color(0xFFF4F6F8), _dim = Color(0x99F4F6F8);
  static const _good = Color(0xFF7BE0C3), _warn = Color(0xFFFFB84D);
  static const _bad = Color(0xFFFF5A4F);
  static const _shadow = [Shadow(color: Color(0xCC000000), blurRadius: 6)];
  static const _surfaces = [
    'ASPHALT', 'SNOW', 'MUD', 'SAND', 'GRASS', 'ICE', 'ROCK', 'WATER', //
  ];

  static TextStyle _style(double size, FontWeight w, [Color c = _ink]) =>
      TextStyle(
        fontSize: size,
        fontWeight: w,
        color: c,
        height: 1,
        shadows: _shadow,
      );

  static final _speed = _Glyphs(_style(68, FontWeight.w300), '0123456789');
  static final _gear = _Glyphs(_style(30, FontWeight.w600), 'RN123456');
  static final _clock = _Glyphs(_style(22, FontWeight.w500), '0123456789:.');
  static final _small = _Glyphs(_style(13, FontWeight.w500), '0123456789:.');
  static final _labels = <String, TextPainter>{};

  static void _label(
    Canvas canvas,
    String s,
    double x,
    double y, {
    Color color = _dim,
    double align = 0,
  }) {
    // Bounded: every caller passes one of a fixed set of strings and colours.
    final p = _labels['$s${color.toARGB32()}'] ??= TextPainter(
      text: TextSpan(text: s, style: _style(12, FontWeight.w600, color)),
      textDirection: TextDirection.ltr,
    )..layout();
    p.paint(canvas, Offset(x - p.width * align, y));
  }

  static final _track = Paint()
    ..style = PaintingStyle.stroke
    ..strokeWidth = 7
    ..color = const Color(0x55101418);
  static final _arc = Paint()
    ..style = PaintingStyle.stroke
    ..strokeWidth = 7;
  static final _fill = Paint();
  static final _under = Paint()..color = const Color(0x66101418);

  void _bar(
    Canvas canvas,
    double x,
    double y,
    double w,
    double h,
    double v,
    Color c,
  ) {
    canvas.drawRect(Rect.fromLTWH(x, y, w, h), _under);
    canvas.drawRect(
      Rect.fromLTWH(x, y + h * (1 - v), w, h * v),
      _fill..color = c,
    );
  }

  @override
  void paint(Canvas canvas, Size size) {
    if (t[Tel.ready] < 1) return;
    _tachometer(canvas, size);
    _tyres(canvas, size);
    _race(canvas, size);
  }

  void _tachometer(Canvas canvas, Size size) {
    const start = math.pi * 0.75, sweep = math.pi * 1.25;
    final cx = size.width - 150, cy = size.height - 128;
    final rect = Rect.fromCircle(center: Offset(cx, cy), radius: 104);
    final rpm = (t[Tel.rpm] / t[Tel.rpmMax]).clamp(0.0, 1.0);
    canvas.drawArc(rect, start, sweep, false, _track);
    canvas.drawArc(
      rect,
      start + sweep * .88,
      sweep * .12,
      false,
      _arc..color = const Color(0x88FF5A4F),
    );
    canvas.drawArc(
      rect,
      start,
      sweep * rpm,
      false,
      _arc..color = rpm > .88 ? _bad : _ink,
    );
    _speed.integer(canvas, t[Tel.speed].round(), cx + 58, cy - 42);
    _label(canvas, 'km/h', cx + 58, cy + 28, align: 1);
    final gear = t[Tel.gear].round();
    _gear.char(
      canvas,
      gear < 0
          ? 82
          : gear == 0
          ? 78
          : 48 + gear,
      cx - 54,
      cy + 24,
    );
    _bar(
      canvas,
      cx + 72,
      cy - 34,
      5,
      68,
      t[Tel.throttle].clamp(0.0, 1.0),
      _good,
    );
    _bar(canvas, cx + 81, cy - 34, 5, 68, t[Tel.brake].clamp(0.0, 1.0), _bad);
    _label(
      canvas,
      'ABS',
      cx - 62,
      cy + 62,
      color: t[Tel.absActive] > .5 ? _warn : const Color(0x55F4F6F8),
    );
    _label(
      canvas,
      'TCS',
      cx - 26,
      cy + 62,
      color: t[Tel.tcsActive] > .5 ? _warn : const Color(0x55F4F6F8),
    );
  }

  /// Bar height is load, colour is how much of the available grip is in use.
  void _tyres(Canvas canvas, Size size) {
    const x0 = 34.0;
    final y0 = size.height - 164;
    for (var i = 0; i < 4; i++) {
      final slip = t[Tel.slip + i],
          x = x0 + (i & 1) * 62,
          y = y0 + (i >> 1) * 62;
      final c = slip > 1.4
          ? _bad
          : slip > .85
          ? _warn
          : _good;
      _bar(canvas, x, y, 16, 48, (t[Tel.load + i] / 9000).clamp(0.03, 1.0), c);
      _bar(canvas, x + 20, y, 4, 48, t[Tel.travel + i].clamp(0.0, 1.0), _dim);
    }
    final surface = t[Tel.surface].round().clamp(0, _surfaces.length - 1);
    _label(canvas, _surfaces[surface], x0, y0 + 124);
    _label(canvas, 'GRIP', x0 + 74, y0 + 124);
    _small.integer(
      canvas,
      ((t[Tel.grip] + t[Tel.grip + 1]) * 50).round(),
      x0 + 134,
      y0 + 123,
    );
  }

  void _race(Canvas canvas, Size size) {
    const x = 34.0;
    _clock.time(canvas, t[Tel.lap], x + 96, 30);
    _label(canvas, 'BEST', x, 60);
    _small.time(canvas, t[Tel.bestLap], x + 96, 59);
    _label(canvas, 'GATE', x, 80);
    _small.integer(canvas, t[Tel.checkpoint].round() + 1, x + 96, 79);
    // Arrow toward the next checkpoint.
    final d = t[Tel.checkpointDistance], cx = size.width / 2;
    canvas.save();
    canvas.translate(cx, 40);
    canvas.rotate(t[Tel.checkpointBearing]);
    canvas.drawPath(_arrow, _fill..color = _ink);
    canvas.restore();
    final left = _small.integer(canvas, d.round(), cx + 10, 62);
    _label(canvas, 'm', cx + 14, 63);
    assert(left < cx + 10);
  }

  static final _arrow = Path()
    ..moveTo(0, -13)
    ..lineTo(9, 10)
    ..lineTo(0, 5)
    ..lineTo(-9, 10)
    ..close();

  @override
  bool shouldRepaint(HudPainter old) => !identical(old.t, t);
}
