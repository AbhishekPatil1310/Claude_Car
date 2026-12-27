#version 320 es
#include "common.glsl"
// Static world geometry: rails, posts, gates, tunnels, boulders. aM: material id, tint, emissive, sway
layout(location = 0) in vec3 aP;
layout(location = 1) in vec4 aN;
layout(location = 2) in vec4 aM;
#if defined(INSTANCED)
layout(location = 4) in vec4 iPos;
layout(location = 5) in vec4 iX;  // xyz scale | rot snow tint species
#endif
uniform mat4 uVP;
out vec3 vP, vN;
out vec4 vM;
out float vSnow;
out vec4 vClip, vPrevClip;
void main() {
  vP = aP;
  vN = aN.xyz;
  vM = aM;
  vSnow = 0.;
#if defined(INSTANCED)
  float c = cos(iX.x), s = sin(iX.x);
  mat3 R = mat3(c, 0, -s, 0, 1, 0, s, 0, c);
  vP = R * (aP * vec3(1., .8 + .4 * iX.z, 1.)) * iPos.w + iPos.xyz;
  vN = R * vN;
  vSnow = iX.y;
  vM.y = iX.z;
#endif
  gl_Position = uVP * vec4(vP, 1.);
  vClip = uViewProjNJ * vec4(vP, 1.);
  vPrevClip = uPrevViewProjNJ * vec4(vP, 1.);
}
