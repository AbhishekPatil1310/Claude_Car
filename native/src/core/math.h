// Minimal POD math. Right-handed, Y up. Vehicle space: +Z forward, +X left.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
namespace cr {
constexpr float kPi = 3.14159265358979f;
inline float clampf(float v, float a, float b) {
  return v < a ? a : (v > b ? b : v);
}
inline float sat(float v) {
  return clampf(v, 0.f, 1.f);
}
inline float mixf(float a, float b, float t) {
  return a + (b - a) * t;
}
inline float smooth(float a, float b, float v) {
  float t = sat((v - a) / (b - a));
  return t * t * (3 - 2 * t);
}
inline float signf(float v) {
  return v < 0 ? -1.f : 1.f;
}
/// Frame-rate independent exponential approach factor.
inline float damp(float rate, float dt) {
  return 1.f - std::exp(-rate * dt);
}

struct vec2 {
  float x = 0, y = 0;
};
inline vec2 operator+(vec2 a, vec2 b) {
  return {a.x + b.x, a.y + b.y};
}
inline vec2 operator-(vec2 a, vec2 b) {
  return {a.x - b.x, a.y - b.y};
}
inline vec2 operator*(vec2 a, float s) {
  return {a.x * s, a.y * s};
}
inline float dot(vec2 a, vec2 b) {
  return a.x * b.x + a.y * b.y;
}
inline float length(vec2 a) {
  return std::sqrt(dot(a, a));
}

struct vec3 {
  float x = 0, y = 0, z = 0;
  vec3& operator+=(vec3 b) {
    x += b.x;
    y += b.y;
    z += b.z;
    return *this;
  }
  vec3& operator-=(vec3 b) {
    x -= b.x;
    y -= b.y;
    z -= b.z;
    return *this;
  }
};
inline vec3 operator+(vec3 a, vec3 b) {
  return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline vec3 operator-(vec3 a, vec3 b) {
  return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline vec3 operator-(vec3 a) {
  return {-a.x, -a.y, -a.z};
}
inline vec3 operator*(vec3 a, float s) {
  return {a.x * s, a.y * s, a.z * s};
}
inline vec3 operator*(vec3 a, vec3 b) {
  return {a.x * b.x, a.y * b.y, a.z * b.z};
}
inline float dot(vec3 a, vec3 b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline vec3 cross(vec3 a, vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(vec3 a) {
  return std::sqrt(dot(a, a));
}
inline vec3 normalize(vec3 a) {
  float l = length(a);
  return l > 1e-8f ? a * (1.f / l) : vec3{0, 1, 0};
}
inline vec3 mix(vec3 a, vec3 b, float t) {
  return a + (b - a) * t;
}
struct vec4 {
  float x = 0, y = 0, z = 0, w = 0;
};

struct quat {
  float x = 0, y = 0, z = 0, w = 1;
};
inline quat operator*(quat a, quat b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline quat normalize(quat q) {
  float l = 1.f / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  return {q.x * l, q.y * l, q.z * l, q.w * l};
}
inline quat conj(quat q) {
  return {-q.x, -q.y, -q.z, q.w};
}
inline quat axisAngle(vec3 a, float r) {
  float s = std::sin(r * .5f);
  return {a.x * s, a.y * s, a.z * s, std::cos(r * .5f)};
}
inline vec3 rotate(quat q, vec3 v) {
  vec3 u{q.x, q.y, q.z};
  vec3 t = cross(u, v) * 2.f;
  return v + t * q.w + cross(u, t);
}
inline quat nlerp(quat a, quat b, float t) {
  float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
  float s = d < 0 ? -1.f : 1.f;
  return normalize(
      quat{mixf(a.x, b.x * s, t), mixf(a.y, b.y * s, t), mixf(a.z, b.z * s, t), mixf(a.w, b.w * s, t)});
}

struct mat4 {  // column major
  float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  float& at(int c, int r) { return m[c * 4 + r]; }
  float at(int c, int r) const { return m[c * 4 + r]; }
};
inline mat4 operator*(const mat4& a, const mat4& b) {
  mat4 o;
  for (int c = 0; c < 4; c++)
    for (int r = 0; r < 4; r++) {
      float s = 0;
      for (int k = 0; k < 4; k++) s += a.at(k, r) * b.at(c, k);
      o.at(c, r) = s;
    }
  return o;
}
inline vec4 operator*(const mat4& a, vec4 v) {
  return {a.m[0] * v.x + a.m[4] * v.y + a.m[8] * v.z + a.m[12] * v.w,
          a.m[1] * v.x + a.m[5] * v.y + a.m[9] * v.z + a.m[13] * v.w,
          a.m[2] * v.x + a.m[6] * v.y + a.m[10] * v.z + a.m[14] * v.w,
          a.m[3] * v.x + a.m[7] * v.y + a.m[11] * v.z + a.m[15] * v.w};
}
inline vec3 xformPoint(const mat4& a, vec3 p) {
  vec4 r = a * vec4{p.x, p.y, p.z, 1};
  return {r.x, r.y, r.z};
}
inline vec3 xformDir(const mat4& a, vec3 p) {
  vec4 r = a * vec4{p.x, p.y, p.z, 0};
  return {r.x, r.y, r.z};
}
inline mat4 trs(vec3 t, quat q, float s = 1.f) {
  mat4 o;
  vec3 x = rotate(q, {s, 0, 0}), y = rotate(q, {0, s, 0}), z = rotate(q, {0, 0, s});
  float v[16] = {x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, t.x, t.y, t.z, 1};
  std::memcpy(o.m, v, sizeof v);
  return o;
}
inline mat4 lookAt(vec3 e, vec3 f, vec3 up) {
  f = normalize(f);
  vec3 s = normalize(cross(f, up)), u = cross(s, f);
  mat4 o;
  float v[16] = {s.x, u.x, -f.x, 0, s.y,        u.y,        -f.y,      0,
                 s.z, u.z, -f.z, 0, -dot(s, e), -dot(u, e), dot(f, e), 1};
  std::memcpy(o.m, v, sizeof v);
  return o;
}
/// Infinite-far reversed-Z perspective, depth range [0,1]: near=1, infinity=0.
inline mat4 perspectiveRevZ(float fovY, float aspect, float zn) {
  float f = 1.f / std::tan(fovY * .5f);
  mat4 o;
  std::memset(o.m, 0, sizeof o.m);
  o.at(0, 0) = f / aspect;
  o.at(1, 1) = f;
  o.at(2, 3) = -1;
  o.at(3, 2) = zn;
  return o;
}
/// Ortho mapping to depth [0,1], near=0 far=1 (standard Z, used by shadow maps).
inline mat4 ortho01(float l, float r, float b, float t, float n, float f) {
  mat4 o;
  o.at(0, 0) = 2 / (r - l);
  o.at(1, 1) = 2 / (t - b);
  o.at(2, 2) = -1 / (f - n);
  o.at(3, 0) = -(r + l) / (r - l);
  o.at(3, 1) = -(t + b) / (t - b);
  o.at(3, 2) = -n / (f - n);
  return o;
}
inline mat4 inverse(const mat4& in) {
  const float* m = in.m;
  float inv[16];
  mat4 o;
  inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] +
           m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
  inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] -
           m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
  inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] +
           m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
  inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] -
            m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
  inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] -
           m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
  inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] +
           m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
  inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] -
           m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
  inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] +
            m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
  inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] +
           m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
  inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] -
           m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
  inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] +
            m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
  inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] -
            m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
  inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] -
           m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
  inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] +
           m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
  inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] -
            m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
  inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] +
            m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
  float d = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
  d = d != 0 ? 1.f / d : 0.f;
  for (int i = 0; i < 16; i++) o.m[i] = inv[i] * d;
  return o;
}
struct Frustum {
  vec4 p[5];
};  // left,right,bottom,top,near (far is infinite)
inline Frustum frustumOf(const mat4& vp) {
  Frustum f;
  auto row = [&](int r) { return vec4{vp.at(0, r), vp.at(1, r), vp.at(2, r), vp.at(3, r)}; };
  vec4 a = row(0), b = row(1), w = row(3), z = row(2);
  f.p[0] = {w.x + a.x, w.y + a.y, w.z + a.z, w.w + a.w};
  f.p[1] = {w.x - a.x, w.y - a.y, w.z - a.z, w.w - a.w};
  f.p[2] = {w.x + b.x, w.y + b.y, w.z + b.z, w.w + b.w};
  f.p[3] = {w.x - b.x, w.y - b.y, w.z - b.z, w.w - b.w};
  f.p[4] = {w.x - z.x, w.y - z.y, w.z - z.z, w.w - z.w};
  return f;
}
inline bool aabbVisible(const Frustum& f, vec3 lo, vec3 hi) {
  for (auto& p : f.p) {
    vec3 v{p.x > 0 ? hi.x : lo.x, p.y > 0 ? hi.y : lo.y, p.z > 0 ? hi.z : lo.z};
    if (p.x * v.x + p.y * v.y + p.z * v.z + p.w < 0) return false;
  }
  return true;
}
}  // namespace cr
