#version 320 es
#include "common.glsl"
in vec2 vUV;
out vec2 o;
uniform sampler2D uTex, uDepth;
uniform int uPass;
uniform float uShutter;
// Pass 0: 16x16 tile maximum. Pass 1: 3x3 neighbourhood maximum.
void main() {
  vec2 m = vec2(0);
  float b = 0.;
  if (uPass == 0) {
    ivec2 p = ivec2(gl_FragCoord.xy) * 16;
    for (int y = 1; y < 16; y += 4)
      for (int x = 1; x < 16; x += 4) {
        ivec2 q = min(p + ivec2(x, y), ivec2(uRes.xy) - 1);
        vec2 v = texelFetch(uTex, q, 0).xy;
        if (texelFetch(uDepth, q, 0).r <= 0.) {
          vec3 P = worldFromDepth((vec2(q) + .5) * uRes.zw, 1e-6);
          vec4 a = uViewProjNJ * vec4(P, 1.), c = uPrevViewProjNJ * vec4(P, 1.);
          v = (a.xy / a.w - c.xy / c.w) * .5;
        }
        v *= uShutter;
        float l = dot(v, v);
        if (l > b) {
          b = l;
          m = v;
        }
      }
    float px = length(m * uRes.xy);
    if (px > 44.) m *= 44. / px;
  } else {
    ivec2 p = ivec2(gl_FragCoord.xy), s = textureSize(uTex, 0) - 1;
    for (int y = -1; y <= 1; y++)
      for (int x = -1; x <= 1; x++) {
        vec2 v = texelFetch(uTex, clamp(p + ivec2(x, y), ivec2(0), s), 0).xy;
        float l = dot(v, v);
        if (l > b) {
          b = l;
          m = v;
        }
      }
  }
  o = m;
}
