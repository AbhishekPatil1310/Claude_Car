#version 320 es
#include "common.glsl"
in vec2 vUV;
out float o;
uniform sampler2D uDepth, uG1;
// Half-resolution hemisphere AO in world space: contact darkening in wheel
// wells, suspension gaps, under the car and between rocks.
void main() {
  float d = texture(uDepth, vUV).r;
  if (d <= 0.) {
    o = 1.;
    return;
  }
  float z = linDepth(d);
  if (z > 160.) {
    o = 1.;
    return;
  }
  vec3 P = worldFromDepth(vUV, d), N = octDec(unpack1212(texelFetch(uG1, ivec2(gl_FragCoord.xy) * 2, 0).rgb));
  P += N * (.004 + z * .0008);
  float rnd = ign(gl_FragCoord.xy), R = clamp(z * .11, .28, 1.6), occ = 0.;
  int n = uInfo.w > 1.5 ? 14 : 8;
  for (int i = 0; i < n; i++) {
    float u = (float(i) + .5) / float(n), t = float(i) * 2.39996 + rnd * 6.2832, y = 1. - 1.75 * u;
    vec3 s = vec3(cos(t) * sqrt(max(0., 1. - y * y)), y, sin(t) * sqrt(max(0., 1. - y * y)));
    s = normalize(s + N * 1.02);
    float rr = R * mix(.12, 1., sq(fract(u * 7.13 + rnd)));
    vec3 q = P + s * rr;
    vec4 c = uViewProj * vec4(q, 1.);
    vec2 uv = c.xy / c.w * .5 + .5;
    float zs = linDepth(textureLod(uDepth, uv, 0.).r), dz = c.w - zs;
    occ += step(.0, dz) * smoothstep(1., .2, dz / (R * 1.6)) * sat(dot(s, N) * 1.5);
  }
  o = pow(sat(1. - occ / float(n) * 1.35), 1.5);
}
