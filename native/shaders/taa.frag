#version 320 es
#include "common.glsl"
in vec2 vUV;
out vec4 o;
uniform sampler2D uCur, uHist, uVel, uDepth;
uniform float uReset;
vec3 tm(vec3 c) {
  return c / (1. + max(c.r, max(c.g, c.b)));
}
vec3 itm(vec3 c) {
  return c / max(1. - max(c.r, max(c.g, c.b)), 1e-3);
}
vec3 ycc(vec3 c) {
  return vec3(dot(c, vec3(.25, .5, .25)), dot(c, vec3(.5, 0, -.5)), dot(c, vec3(-.25, .5, -.25)));
}
vec3 rgb(vec3 c) {
  return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z);
}
vec3 hist(vec2 uv) {  // 5-tap Catmull-Rom keeps history sharp
  vec2 sz = uRes.xy, p = uv * sz, c = floor(p - .5) + .5, f = p - c, f2 = f * f, f3 = f2 * f,
       w0 = -.5 * f3 + f2 - .5 * f, w1 = 1.5 * f3 - 2.5 * f2 + 1., w3 = .5 * f3 - .5 * f2,
       w2 = 1. - w0 - w1 - w3, w12 = w1 + w2;
  vec2 t12 = (c + w2 / w12) * uRes.zw, t0 = (c - 1.) * uRes.zw, t3 = (c + 2.) * uRes.zw;
  vec4 s = vec4(textureLod(uHist, vec2(t12.x, t0.y), 0.).rgb, 1.) * w12.x * w0.y +
           vec4(textureLod(uHist, vec2(t0.x, t12.y), 0.).rgb, 1.) * w0.x * w12.y +
           vec4(textureLod(uHist, t12, 0.).rgb, 1.) * w12.x * w12.y +
           vec4(textureLod(uHist, vec2(t3.x, t12.y), 0.).rgb, 1.) * w3.x * w12.y +
           vec4(textureLod(uHist, vec2(t12.x, t3.y), 0.).rgb, 1.) * w12.x * w3.y;
  return max(s.rgb / s.a, 0.);
}
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy);
  vec3 m1 = vec3(0), m2 = vec3(0), cur = vec3(0);
  float best = -1.;
  ivec2 bp = p;
  for (int y = -1; y <= 1; y++)
    for (int x = -1; x <= 1; x++) {
      ivec2 q = clamp(p + ivec2(x, y), ivec2(0), ivec2(uRes.xy) - 1);
      vec3 c = ycc(tm(texelFetch(uCur, q, 0).rgb));
      if (x == 0 && y == 0) cur = c;
      m1 += c;
      m2 += c * c;
      float d = texelFetch(uDepth, q, 0).r;
      if (d > best) {
        best = d;
        bp = q;
      }
    }
  vec2 v;
  if (best <= 0.) {
    vec3 P = worldFromDepth(vUV, 1e-6);
    vec4 a = uViewProjNJ * vec4(P, 1.), b = uPrevViewProjNJ * vec4(P, 1.);
    v = (a.xy / a.w - b.xy / b.w) * .5;
  } else
    v = texelFetch(uVel, bp, 0).xy;
  vec2 h = vUV - v;
  m1 /= 9.;
  m2 /= 9.;
  vec3 sg = sqrt(max(m2 - m1 * m1, 0.));
  float sp = length(v * uRes.xy), g = mix(1.25, .9, sat(sp / 20.));
  vec3 H = ycc(tm(hist(h))), lo = m1 - sg * g, hi = m1 + sg * g, ce = .5 * (lo + hi),
       ex = .5 * (hi - lo) + 1e-4, dd = H - ce, u = abs(dd / ex);
  float mu = max(u.x, max(u.y, u.z));
  if (mu > 1.) H = ce + dd / mu;
  float a = mix(.07, .16, sat(sp / 30.));
  if (uReset > .5 || any(lessThan(h, vec2(0))) || any(greaterThan(h, vec2(1)))) a = 1.;
  o = vec4(itm(max(rgb(mix(H, cur, a)), 0.)), 1.);
}
