#version 320 es
#include "common.glsl"
in vec2 vUV;
out vec4 o;
uniform sampler2D uTex, uPrev;
uniform float uReset;
// Centre-weighted log-average metering with asymmetric eye adaptation: fast
// when leaving a tunnel, slower when entering one.
void main() {
  float s = 0., w = 0.;
  for (int y = 0; y < 9; y++)
    for (int x = 0; x < 16; x++) {
      vec2 p = (vec2(x, y) + .5) / vec2(16, 9);
      float k = exp(-dot(p - vec2(.5, .45), p - vec2(.5, .45)) * 5.), l = lum(textureLod(uTex, p, 0.).rgb);
      s += clamp(log2(l + 1e-4), -9., 5.) * k;
      w += k;
    }
  float avg = exp2(s / w), key = .115 + .05 * sat(avg * .5), t = clamp(key / avg, .035, 14.);
  t = pow(t, .88) * .92;
  float p = texelFetch(uPrev, ivec2(0), 0).r;
  if (uReset > .5 || p <= 0. || isnan(p)) p = t;
  float rate = t < p ? 3.2 : 1.3;
  o = vec4(p * pow(t / p, 1. - exp(-rate * uInfo.y)), 0., 0., 1.);
}
