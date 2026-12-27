#version 320 es
#include "common.glsl"
in vec2 vUV;
out vec4 o;
uniform sampler2D uVol, uLin;
void main() {
  float z = textureLod(uLin, vUV, 0.).r;
  vec2 t = 1. / vec2(textureSize(uVol, 0));
  vec3 s = vec3(0);
  float w = 0.;
  for (int y = -1; y <= 1; y++)
    for (int x = -1; x <= 1; x++) {
      vec2 q = vUV + vec2(x, y) * t;
      float k = exp(-abs(textureLod(uLin, q, 0.).r - z) / (z * .1 + .3)) + 1e-3;
      s += textureLod(uVol, q, 0.).rgb * k;
      w += k;
    }
  o = vec4(s / w, 0.);
}
