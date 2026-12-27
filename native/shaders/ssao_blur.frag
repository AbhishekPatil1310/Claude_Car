#version 320 es
#include "common.glsl"
in vec2 vUV;
out float o;
uniform sampler2D uTex, uLin;
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy);
  float z = texelFetch(uLin, p, 0).r, s = 0., w = 0.;
  for (int y = -2; y <= 1; y++)
    for (int x = -2; x <= 1; x++) {
      ivec2 q = p + ivec2(x, y);
      float k = exp(-abs(texelFetch(uLin, q, 0).r - z) / (z * .02 + .02));
      s += texelFetch(uTex, q, 0).r * k;
      w += k;
    }
  o = w > 0. ? s / w : 1.;
}
