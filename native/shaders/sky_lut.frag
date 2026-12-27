#version 320 es
#include "common.glsl"
uniform sampler2DArray uMatA;
#include "sky.glsl"
in vec2 vUV;
out vec4 o;
uniform vec3 uE0, uTrueSun;
void main() {
  vec3 d = skyDir(vUV);
  o = vec4(atmosphere(d, uTrueSun, uE0) + vec3(.0022, .0032, .0065) * (1.2 - .6 * sat(d.y)), 1.);
}
