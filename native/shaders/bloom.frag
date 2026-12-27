#version 320 es
#include "common.glsl"
in vec2 vUV;
out vec4 o;
uniform sampler2D uTex;
uniform int uMode;
uniform float uExpo;
vec3 S(vec2 p) {
  return min(textureLod(uTex, p, 0.).rgb, vec3(200.));
}
void main() {
  vec2 t = 1. / vec2(textureSize(uTex, 0));
  if (uMode == 0 || uMode == 1) {
    vec3 a = S(vUV) * 4.,
         b = S(vUV + t * vec2(-1, -1)) + S(vUV + t * vec2(1, -1)) + S(vUV + t * vec2(-1, 1)) + S(vUV + t);
    vec3 c = (a + b) / 8. * .5 + (S(vUV + t * vec2(2, 0)) + S(vUV - t * vec2(2, 0)) +
                                  S(vUV + t * vec2(0, 2)) + S(vUV - t * vec2(0, 2))) /
                                     8.;
    if (uMode == 0) c /= 1. + lum(c) * .02;
    o = vec4(c, 1.);
  } else {
    vec3 c = S(vUV) * 4. +
             (S(vUV + t * vec2(1, 0)) + S(vUV - t * vec2(1, 0)) + S(vUV + t * vec2(0, 1)) +
              S(vUV - t * vec2(0, 1))) *
                 2. +
             S(vUV + t) + S(vUV - t) + S(vUV + t * vec2(1, -1)) + S(vUV + t * vec2(-1, 1));
    o = vec4(c / 16. * uExpo, 1.);
  }
}
