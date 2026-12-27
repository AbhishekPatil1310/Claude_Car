// Deterministic multi-octave gradient noise shared by terrain, roads and scatter.
#pragma once
#include "math.h"
namespace cr {
inline uint32_t hash2(int x, int y, uint32_t seed = 0) {
  uint32_t h = uint32_t(x) * 0x8da6b343u ^ uint32_t(y) * 0xd8163841u ^ seed * 0xcb1ab31fu;
  h ^= h >> 13;
  h *= 0x5bd1e995u;
  h ^= h >> 15;
  h *= 0x27d4eb2du;
  h ^= h >> 14;
  return h;
}
inline float hash01(int x, int y, uint32_t seed = 0) {
  return float(hash2(x, y, seed) & 0xffffff) / float(0x1000000);
}
struct Rng {  // xorshift, for deterministic scatter
  uint32_t s;
  explicit Rng(uint32_t seed) : s(seed ? seed : 1u) {}
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  float f() { return float(next() & 0xffffff) / float(0x1000000); }
  float range(float a, float b) { return a + (b - a) * f(); }
};
/// Gradient noise in roughly [-1, 1].
inline float gnoise(float x, float y, uint32_t seed = 0) {
  float fx = std::floor(x), fy = std::floor(y);
  int ix = int(fx), iy = int(fy);
  fx = x - fx;
  fy = y - fy;
  auto g = [&](int cx, int cy, float dx, float dy) {
    static const float t[8][2] = {{1, 0},
                                  {-1, 0},
                                  {0, 1},
                                  {0, -1},
                                  {.7071f, .7071f},
                                  {-.7071f, .7071f},
                                  {.7071f, -.7071f},
                                  {-.7071f, -.7071f}};
    const float* q = t[hash2(cx, cy, seed) >> 29];
    return q[0] * dx + q[1] * dy;
  };
  float u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
  float a = mixf(g(ix, iy, fx, fy), g(ix + 1, iy, fx - 1, fy), u);
  float b = mixf(g(ix, iy + 1, fx, fy - 1), g(ix + 1, iy + 1, fx - 1, fy - 1), u);
  return mixf(a, b, v) * 1.5f;
}
inline float fbm(float x, float y, int oct, uint32_t seed = 0, float gain = .5f) {
  float s = 0, a = 1, n = 0;
  for (int i = 0; i < oct; i++) {
    s += a * gnoise(x, y, seed + i);
    n += a;
    a *= gain;
    float t = x * 1.6f - y * 1.2f;
    y = x * 1.2f + y * 1.6f;
    x = t;
  }
  return s / n;
}
/// Ridged multifractal in [0,1]; sharp crests for mountains.
inline float ridged(float x, float y, int oct, uint32_t seed = 0) {
  float s = 0, a = .5f, prev = 1;
  for (int i = 0; i < oct; i++) {
    float n = 1.f - std::fabs(gnoise(x, y, seed + i));
    n *= n;
    s += n * a * prev;
    prev = n;
    a *= .5f;
    float t = x * 1.6f - y * 1.2f;
    y = x * 1.2f + y * 1.6f;
    x = t;
  }
  return sat(s * 1.15f);
}
}  // namespace cr
