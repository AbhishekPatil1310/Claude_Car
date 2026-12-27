// Small allocation-free DSP blocks. All run on the audio thread.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "../core/math.h"
namespace cr {
constexpr float kRate = 48000, kTau = 6.28318530718f;
struct Noise {
  uint32_t s;
  explicit Noise(uint32_t seed = 1) : s(seed * 2654435761u | 1u) {}
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  float uni() { return float(next() >> 8) * (1.f / 16777216.f); }  // 0..1
  float bi() { return uni() * 2 - 1; }                             // -1..1
  float range(float a, float b) { return a + (b - a) * uni(); }
};
/// Smoothing coefficient for a time constant in seconds over n samples.
inline float slew(float seconds, float n = 1, float rate = kRate) {
  return 1 - std::exp(-n / (seconds * rate));
}
struct OnePole {
  float z = 0, k = .1f;
  void hz(float f, float rate = kRate) { k = 1 - std::exp(-kTau * f / rate); }
  float lp(float x) { return z += (x - z) * k; }
  float hp(float x) { return x - lp(x); }
};
/// Topology-preserving state-variable filter; safe to modulate.
struct Svf {
  float g = 0, k = 1, a = 1, s1 = 0, s2 = 0, low = 0, band = 0, high = 0;
  void set(float f, float q, float rate = kRate) {
    g = std::tan(kTau * .5f * std::min(f, rate * .45f) / rate);
    k = 1 / q;
    a = 1 / (1 + g * (g + k));
  }
  void run(float x) {
    high = (x - (g + k) * s1 - s2) * a;
    band = g * high + s1;
    s1 = g * high + band;
    low = g * band + s2;
    s2 = g * band + low;
  }
  float bp(float x) {  // unity gain at the centre
    run(x);
    return band * k;
  }
  float lp(float x) {
    run(x);
    return low;
  }
};
/// Decaying sine: one vibration mode of a struck object.
struct Mode {
  float re = 0, im = 0, c = 1, s = 0;
  void set(float f, float t60) {
    float r = std::exp(-6.91f / (t60 * kRate)), w = kTau * f / kRate;
    c = r * std::cos(w);
    s = r * std::sin(w);
  }
  void hit(float a) { re += a; }
  float run() {
    float x = re * c - im * s;
    im = re * s + im * c;
    re = x;
    return im;
  }
};
template <int N>  // power of two
struct Delay {
  float d[N] = {};
  int i = 0;
  void push(float x) {
    d[i & (N - 1)] = x;
    i++;
  }
  float at(int n) const { return d[(i - n) & (N - 1)]; }  // n >= 1 samples ago
};
}  // namespace cr
