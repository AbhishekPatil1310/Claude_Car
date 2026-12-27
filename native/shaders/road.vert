#version 320 es
#include "common.glsl"
layout(location = 0) in vec3 aP;
layout(location = 1) in vec4 aN;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aX;  // snow, half width/8, mountain, tunnel
uniform mat4 uVP;
out vec3 vP;
out vec3 vN;
out vec2 vUV;
out vec4 vX;
out vec4 vClip, vPrevClip;
void main() {
  vP = aP;
  vN = aN.xyz;
  vUV = aUV;
  vX = aX;
  gl_Position = uVP * vec4(vP, 1.);
  vClip = uViewProjNJ * vec4(vP, 1.);
  vPrevClip = uPrevViewProjNJ * vec4(vP, 1.);
}
