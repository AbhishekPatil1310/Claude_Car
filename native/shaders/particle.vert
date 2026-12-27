#version 320 es
#include "common.glsl"
#include "lighting.glsl"
layout(location = 0) in vec4 iP;
layout(location = 1) in vec4 iV;
layout(location = 2) in vec4 iC;  // pos size | vel kind | colour alpha
out vec2 vQ;
out vec4 vC;
out float vK, vZ;
out vec3 vLit;
flat out float vSeed;
void main() {
  vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2. - 1.;
  float kind = floor(iV.w), seed = fract(iV.w);
  vec3 P = iP.xyz, F = normalize(P - uCam.xyz), rel = iV.xyz;
  vec3 up = vec3(uView[0].y, uView[1].y, uView[2].y), rt = vec3(uView[0].x, uView[1].x, uView[2].x);
  float len = iP.w, a = seed * 6.28 + uCam.w * (seed - .5) * 1.4;
  // Velocity-aligned billboards: streaks stretch along motion as seen by the eye.
  if (kind >= 3.) {
    vec3 vv = rel - F * dot(rel, F);
    float sp = length(vv);
    if (sp > .05) {
      up = vv / sp;
      rt = normalize(cross(F, up));
      len = iP.w + sp * (kind < 3.5 ? .022 : .016);
    }
  } else {
    vec3 r2 = rt * cos(a) + up * sin(a);
    up = -rt * sin(a) + up * cos(a);
    rt = r2;
  }
  P += rt * q.x * iP.w + up * q.y * len;
  gl_Position = uViewProj * vec4(P, 1.);
  vQ = q;
  vC = iC;
  vK = kind;
  vZ = gl_Position.w;
  vSeed = seed;
  float sh = shadowHard(iP.xyz + vec3(0, .15, 0)), c = dot(F, uSunDir.xyz);
  float phase = .5 + 1.9 * pow(max(c, 0.), 6.);
  vLit = textureLod(uIrr, vec3(0, 1, 0), 0.).rgb * .9 + uSunCol.rgb * sh * phase * .26;
  vec3 D = iP.xyz - uHeadPos[0].xyz;
  float d2 = dot(D, D);
  vLit += uHeadCol.rgb * uHeadCol.w * smoothstep(.8, .97, dot(D * inversesqrt(d2), uHeadDir.xyz)) /
          (d2 + 4.) * .016;
  D = iP.xyz - uTailPos[0].xyz;
  vLit += uTailCol.rgb * uTailCol.w * .25 / (dot(D, D) + .8);
}
