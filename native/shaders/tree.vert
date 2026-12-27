#version 320 es
#include "common.glsl"
layout(location = 0) in vec3 aP;
layout(location = 1) in vec4 aN;
layout(location = 2) in vec4 aT;  // uv, texture layer (255 = bark), sway
layout(location = 4) in vec4 iPos;
layout(location = 5) in vec4 iX;  // xyz scale | rot snow tint species
uniform mat4 uVP;
out vec3 vP, vN;
out vec3 vT;
out vec3 vI;
out vec4 vClip, vPrevClip;
vec3 sway(vec3 p, float w, float t, float ph) {
  float g = sin(t * 1.3 + ph) + .5 * sin(t * 2.9 + ph * 1.7), f = sin(t * 7. + p.x * 3. + p.z * 2. + ph);
  return vec3(uWind.x, 0., uWind.y) * (g * w * w * .16 + f * w * .012);
}
void main() {
  float c = cos(iX.x), s = sin(iX.x);
  mat3 R = mat3(c, 0, -s, 0, 1, 0, s, 0, c);
  vec3 p = R * aP * iPos.w + iPos.xyz;
  float ph = iPos.x * .13 + iPos.z * .17;
  vec3 q = p + sway(p, aT.w, uCam.w - uInfo.y, ph);
  p += sway(p, aT.w, uCam.w, ph);
  vP = p;
  vN = R * aN.xyz;
  vT = vec3(aT.xy, aT.z * 255.);
  vI = iX.yzw;
  gl_Position = uVP * vec4(p, 1.);
  vClip = uViewProjNJ * vec4(p, 1.);
  vPrevClip = uPrevViewProjNJ * vec4(q, 1.);
}
