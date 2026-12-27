// Shared by every program. The Frame block is the renderer-wide uniform
// contract: it must match struct FrameUBO in src/render/renderer.h.
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp sampler2DArray;
precision highp samplerCube;
precision highp sampler3D;
precision highp sampler2DArrayShadow;
layout(std140, binding = 0) uniform Frame {
  mat4 uView, uProj, uViewProj, uViewProjNJ, uPrevViewProjNJ, uInvViewProj;
  mat4 uShadow[4];
  mat4 uCarInv;
  vec4 uCascadeSize;  // world width covered by each cascade
  vec4 uCam;          // xyz eye, w time (s)
  vec4 uSunDir;       // xyz toward sun/moon, w tan(angular radius) for PCSS
  vec4 uSunCol;       // rgb illuminance, w daylight 0..1
  vec4 uWeather;      // wetness, snow cover, fog density (1/m), precipitation
  vec4 uWind;         // xz direction*strength, z cloud cover, w storminess
  vec4 uRes;          // internal w, h, 1/w, 1/h
  vec4 uInfo;         // frame index, dt, near plane, quality
  vec4 uRut;          // centre x, z, window size (m), 1/size
  vec4 uTop;          // sky-occlusion map: centre x, z, half extent, max height
  vec4 uPlane;        // planar reflection plane (n, d)
  vec4 uPlaneInfo;    // x enabled, y tolerance (m), z max mip
  vec4 uHeadPos[2];
  vec4 uHeadDir;
  vec4 uHeadCol;
  vec4 uTailPos[2];
  vec4 uTailCol;
  vec4 uLampPos[8];
  vec4 uLampCol;  // tunnel lamps, w of uLampCol = count
};
#define PI 3.14159265359
#define sat(x) clamp(x, 0.0, 1.0)
float sq(float x) {
  return x * x;
}
float lum(vec3 c) {
  return dot(c, vec3(.2126, .7152, .0722));
}
float hash12(vec2 p) {
  vec3 q = fract(vec3(p.xyx) * .1031);
  q += dot(q, q.yzx + 33.33);
  return fract((q.x + q.y) * q.z);
}
vec2 hash22(vec2 p) {
  vec3 q = fract(vec3(p.xyx) * vec3(.1031, .1030, .0973));
  q += dot(q, q.yzx + 33.33);
  return fract((q.xx + q.yz) * q.zy);
}
float vnoise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3. - 2. * f);
  return mix(mix(hash12(i), hash12(i + vec2(1, 0)), f.x),
             mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), f.x), f.y);
}
float fbm2(vec2 p, int o) {
  float s = 0., a = .5;
  for (int i = 0; i < o; i++) {
    s += a * vnoise(p);
    p = mat2(1.6, 1.2, -1.2, 1.6) * p + 17.3;
    a *= .5;
  }
  return s;
}
/// Interleaved gradient noise, rotated per frame so TAA integrates it.
float ign(vec2 p) {
  p += mod(uInfo.x, 64.) * 5.588238;
  return fract(52.9829189 * fract(dot(p, vec2(.06711056, .00583715))));
}
vec2 vogel(int i, int n, float phi) {
  float r = sqrt((float(i) + .5) / float(n)), t = float(i) * 2.39996323 + phi;
  return r * vec2(cos(t), sin(t));
}
vec2 octEnc(vec3 n) {
  n /= abs(n.x) + abs(n.y) + abs(n.z);
  vec2 e = n.y >= 0. ? n.xz : (1. - abs(n.zx)) * vec2(n.x >= 0. ? 1. : -1., n.z >= 0. ? 1. : -1.);
  return e * .5 + .5;
}
vec3 octDec(vec2 e) {
  e = e * 2. - 1.;
  vec3 n = vec3(e.x, 1. - abs(e.x) - abs(e.y), e.y);
  if (n.y < 0.) n.xz = (1. - abs(n.zx)) * vec2(n.x >= 0. ? 1. : -1., n.z >= 0. ? 1. : -1.);
  return normalize(n);
}
vec3 pack1212(vec2 e) {
  uvec2 u = uvec2(sat(e) * 4095. + .5);
  return vec3(u.x >> 4, ((u.x & 15u) << 4) | (u.y >> 8), u.y & 255u) / 255.;
}
vec2 unpack1212(vec3 c) {
  uvec3 u = uvec3(c * 255. + .5);
  return vec2((u.x << 4) | (u.y >> 4), ((u.y & 15u) << 8) | u.z) / 4095.;
}
vec3 worldFromDepth(vec2 uv, float d) {
  vec4 p = uInvViewProj * vec4(uv * 2. - 1., d, 1.);
  return p.xyz / p.w;
}
float linDepth(float d) {
  return uInfo.z / max(d, 1e-7);
}
/// Whiteout blend of a tangent-space (xz-plane) normal onto a base normal.
vec3 blendN(vec3 n, vec2 t) {
  vec3 u = normalize(vec3(n.y, -n.x, 0.)), v = cross(n, u);
  return normalize(n + u * t.x - v * t.y);
}
