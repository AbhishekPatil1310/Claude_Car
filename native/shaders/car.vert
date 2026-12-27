#version 320 es
#include "common.glsl"
layout(location = 0) in vec3 aP;
layout(location = 1) in vec3 aN;
layout(location = 2) in vec4 aUV;  // uv0, uv1
uniform mat4 uVP, uModel, uPrevModel;
uniform vec4 uDentP[8], uDentD[8];
uniform int uDents;
uniform float uBody;
out vec3 vP, vN, vL;
out vec4 vUV;
out vec4 vClip, vPrevClip;
out float vDent;
void main() {
  vec3 p = aP, n = aN;
  vDent = 0.;
  // Damage hook: up to eight dents push vertices inward with crumple noise.
  if (uBody > .5)
    for (int i = 0; i < uDents; i++) {
      vec3 d = p - uDentP[i].xyz;
      float R = uDentP[i].w, l = length(d);
      if (l > R) continue;
      float w = 1. - l / R;
      w *= w * (3. - 2. * w);
      float len = length(uDentD[i].xyz);
      float cr = sin(p.x * 31. + p.z * 17.) * sin(p.y * 29. + p.z * 23.);
      p += uDentD[i].xyz * w * (1. + .35 * cr);
      n = normalize(
          n + (vec3(cos(p.x * 31.), cos(p.y * 29.), cos(p.z * 23.)) * .5 * cr - normalize(d + 1e-4) * .8) *
                  w * min(1., len * 7.));
      vDent = max(vDent, w * min(1., len * 6.));
    }
  vL = p;
  vec4 w = uModel * vec4(p, 1.);
  vP = w.xyz;
  vN = mat3(uModel) * n;
  vUV = aUV;
  gl_Position = uVP * w;
  vClip = uViewProjNJ * w;
  vPrevClip = uPrevViewProjNJ * (uPrevModel * vec4(p, 1.));
}
