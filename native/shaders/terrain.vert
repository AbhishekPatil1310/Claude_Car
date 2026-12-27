#version 320 es
#include "common.glsl"
layout(location = 0) in vec2 aH;  // height, height on the parent lattice
layout(location = 1) in vec4 aN;  // snorm normal
layout(location = 2) in vec4 aW;  // snow, sand, rock, trail
layout(location = 3) in vec4 aX;  // baked AO, ice, forest, road shoulder
uniform vec4 uChunk;              // origin x, z, spacing, morph start distance
uniform mat4 uVP;
out vec3 vP;
out vec3 vN;
out vec4 vW, vX;
out vec4 vClip, vPrevClip;
void main() {
  const int S = 67;
  int i = gl_VertexID % S - 1, j = gl_VertexID / S - 1;
  vec2 g = clamp(vec2(i, j), 0., 64.);
  vec2 xz = uChunk.xy + g * uChunk.z;
  // Geomorph toward the coarser LOD before the quadtree swaps chunks.
  float d = distance(xz, uCam.xz), m = sat((d / uChunk.w - .72) * 5.);
  vP = vec3(xz.x, mix(aH.x, aH.y, m), xz.y);
  vN = aN.xyz;
  vW = aW;
  vX = aX;
  gl_Position = uVP * vec4(vP, 1.);
  vClip = uViewProjNJ * vec4(vP, 1.);
  vPrevClip = uPrevViewProjNJ * vec4(vP, 1.);
}
