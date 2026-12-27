#version 320 es
#include "common.glsl"
uniform float uSnowing;
uniform vec3 uCamVel;
out vec2 vQ;
out float vA;
out float vZ;
// Stateless precipitation: a hashed lattice wrapped around the camera.
void main() {
  int i = gl_InstanceID;
  vec3 h = vec3(hash12(vec2(i, 1.7)), hash12(vec2(i, 5.1)), hash12(vec2(i, 9.3)));
  float B = 22.;
  vec3 fall = uSnowing > .5 ? vec3(uWind.x * 2.2, -1.5 - h.x * .8, uWind.y * 2.2)
                            : vec3(uWind.x * 3., -9.5 - h.x * 2., uWind.y * 3.);
  vec3 p = h * B + fall * uCam.w;
  if (uSnowing > .5) p += vec3(sin(uCam.w * 1.7 + h.y * 40.), 0., cos(uCam.w * 1.3 + h.z * 40.)) * .25;
  p = uCam.xyz + mod(p - uCam.xyz, B) - B * .5;
  vec3 F = normalize(p - uCam.xyz), rel = fall - uCamVel, vv = rel - F * dot(rel, F);
  float sp = length(vv);
  vec3 up = vv / max(sp, .01), rt = normalize(cross(F, up));
  float w = uSnowing > .5 ? .010 + .012 * h.y : .0032, l = max(w, sp * (uSnowing > .5 ? .010 : .016));
  vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2. - 1.;
  p += rt * q.x * w + up * q.y * l;
  gl_Position = uViewProj * vec4(p, 1.);
  vQ = q;
  vZ = gl_Position.w;
  vA = (uSnowing > .5 ? .8 : .30) * smoothstep(B * .5, B * .3, vZ) * smoothstep(.4, 1.4, vZ);
}
