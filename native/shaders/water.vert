#version 320 es
#include "common.glsl"
uniform vec4 uLake;  // centre x, z, radius, level
out vec3 vP;
void main() {
  vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2. - 1.;
  vP = vec3(uLake.x + q.x * uLake.z, uLake.w, uLake.y + q.y * uLake.z);
  gl_Position = uViewProj * vec4(vP, 1.);
}
