#version 320 es
#include "common.glsl"
in vec2 vUV;
out vec4 o;
uniform sampler2D uTex, uVel, uTile, uDepth, uShim;
uniform float uShutter;
vec2 velAt(vec2 uv, float d) {
  if (d <= 0.) {
    vec3 P = worldFromDepth(uv, 1e-6);
    vec4 a = uViewProjNJ * vec4(P, 1.), b = uPrevViewProjNJ * vec4(P, 1.);
    return (a.xy / a.w - b.xy / b.w) * .5 * uShutter;
  }
  return textureLod(uVel, uv, 0.).xy * uShutter;
}
// Reconstruction gather. A sample contributes only if it is moving far enough
// to reach this pixel, or if this pixel itself moves over it: so static cockpit
// gauges stay crisp while the road streaks behind them.
void main() {
  vec2 base = vUV + textureLod(uShim, vUV, 0.).xy * .035;
  vec3 c = textureLod(uTex, base, 0.).rgb;
  float d0 = textureLod(uDepth, vUV, 0.).r, z0 = min(linDepth(d0), 1e5), rnd = ign(gl_FragCoord.xy);
  vec2 vm = textureLod(uTile, vUV + (hash22(gl_FragCoord.xy) - .5) * 16. * uRes.zw, 0.).xy;
  float pm = length(vm * uRes.xy);
  if (pm < 1. || uShutter < .01) {
    o = vec4(c, 1.);
    return;
  }
  vec2 v0 = velAt(vUV, d0);
  float p0 = length(v0 * uRes.xy), w = 1.;
  vec3 s = c;
  const int N = 11;
  for (int i = 0; i < N; i++) {
    float t = (float(i) + rnd) / float(N) - .5;
    vec2 uv = base + vm * t;
    if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)))) continue;
    float d = textureLod(uDepth, uv, 0.).r, z = min(linDepth(d), 1e5), dist = abs(t) * pm,
          ps = length(velAt(uv, d) * uRes.xy);
    float front = sat(1. - (z - z0) / (.04 * min(z, z0) + .05)),
          back = sat(1. - (z0 - z) / (.04 * min(z, z0) + .05));
    float k =
        front * smoothstep(.0, 1.5, ps * .5 - dist + 1.) + back * smoothstep(.0, 1.5, p0 * .5 - dist + 1.);
    s += textureLod(uTex, uv, 0.).rgb * k;
    w += k;
  }
  o = vec4(s / w, 1.);
}
