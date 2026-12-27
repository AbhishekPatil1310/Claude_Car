#version 320 es
#include "common.glsl"
uniform sampler2DArray uMatA;
#include "sky.glsl"
in vec2 vUV;
out vec4 o;
uniform mat4 uInvMirror;
uniform vec3 uMirrorEye;
void main() {
  vec4 p = uInvMirror * vec4(vUV * 2. - 1., .5, 1.);
  vec3 d = normalize(p.xyz / p.w - uMirrorEye);
  d.y = max(d.y, .002);
  o = vec4(min(skyColor(normalize(d), 5, .5), vec3(300.)), 1.);
}
