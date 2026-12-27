#version 320 es
#include "common.glsl"
in vec2 vUV;
out float o;
uniform sampler2D uDepth;
void main() {
  o = min(linDepth(texelFetch(uDepth, ivec2(gl_FragCoord.xy) * 2, 0).r), 60000.);
}
