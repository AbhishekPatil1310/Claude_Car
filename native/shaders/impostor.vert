#version 320 es
#include "common.glsl"
layout(location = 4) in vec4 iPos;
layout(location = 5) in vec4 iX;
uniform mat4 uVP;
uniform vec4 uFacing;  // xyz view origin (perspective) or direction, w 1 = directional (shadow)
uniform vec4 uFade;    // near cut-in start, end
const vec2 SIZE[3] =
    vec2[](vec2(6.2, 14.2), vec2(6.6, 15.2), vec2(7.0, 11.2));  // keep in sync with vegetation.cpp
out vec2 vUV;
out vec3 vP;
out vec4 vI;
flat out vec2 vCell;
out vec4 vClip, vPrevClip;
void main() {
  int sp = int(iX.w + .5);
  vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1);
  gl_Position = vec4(2, 2, 2, 1);
  vUV = q;
  vCell = vec2(0);
  vI = vec4(0);
  vP = iPos.xyz;
  vClip = vPrevClip = vec4(1);
  if (sp > 2) return;
  float d = distance(iPos.xz, uCam.xz);
  if (d < uFade.x) return;
  vec3 dir = uFacing.w > .5 ? uFacing.xyz : uFacing.xyz - iPos.xyz;
  float yaw = atan(dir.x, dir.z);
  vec3 right = vec3(cos(yaw), 0., -sin(yaw));
  vec2 sz = SIZE[sp] * iPos.w;
  vP = iPos.xyz + right * (q.x - .5) * sz.x + vec3(0, q.y * sz.y, 0);
  float rel = fract((yaw - iX.x) / (2. * PI) + hash12(iPos.xz) * .08);
  vCell = vec2(floor(rel * 8. + .5), float(sp));
  if (vCell.x > 7.5) vCell.x = 0.;
  vI = vec4(iX.yzx, 0.);
  gl_Position = uVP * vec4(vP, 1.);
  vClip = uViewProjNJ * vec4(vP, 1.);
  vPrevClip = uPrevViewProjNJ * vec4(vP, 1.);
}
