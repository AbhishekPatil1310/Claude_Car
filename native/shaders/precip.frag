#version 320 es
#include "common.glsl"
#include "lighting.glsl"
in vec2 vQ;
in float vA, vZ;
out vec4 o;
uniform sampler2D uLin;
void main() {
  if (texture(uLin, gl_FragCoord.xy * uRes.zw).r < vZ) discard;
  vec3 P = worldFromDepth(gl_FragCoord.xy * uRes.zw, gl_FragCoord.z);
  if (skyVis(P, .3, 1) < .5) discard;
  float a = vA * smoothstep(1., .3, length(vQ * vec2(1., .9)));
  vec3 c = textureLod(uIrr, vec3(0, 1, 0), 0.).rgb * 1.1 + uSunCol.rgb * .1;
  vec3 D = P - uHeadPos[0].xyz;
  float d2 = dot(D, D);
  c += uHeadCol.rgb * uHeadCol.w * smoothstep(.85, .98, dot(D * inversesqrt(d2), uHeadDir.xyz)) / (d2 + 5.) *
       .012;
  o = vec4(c * a, a);
}
