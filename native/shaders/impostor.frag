#version 320 es
#include "common.glsl"
#include "surface.glsl"
in vec2 vUV;
in vec3 vP;
in vec4 vI;
flat in vec2 vCell;
uniform sampler2D uImpA, uImpN;
void main() {
  vec2 uv = (vCell + clamp(vUV, .004, .996)) / vec2(8., 3.);
  vec4 a = texture(uImpA, uv);
  if (a.a < .45) discard;
#if !defined(DEPTH_ONLY)
  vec4 n = texture(uImpN, uv);
  vec3 N = normalize(n.xyz * 2. - 1.);
  float c = cos(vI.z), s = sin(vI.z);
  N = mat3(c, 0, -s, 0, 1, 0, s, 0, c) * N;
  Surface o = surf0();
  vec3 col = a.rgb / max(a.a, .2) * mix(vec3(.72, .85, .75), vec3(1.25, 1.12, .8), vI.y);
  float sn = max(vI.x, uWeather.y) * smoothstep(.1, .65, N.y + (vnoise(vP.xz * 3. + vP.y * 2.) - .5) * .9);
  o.albedo = mix(col * .8, vec3(.84, .87, .92), sn * .92);
  o.N = N;
  o.rough = .7;
  o.sss = .5;
  o.ao = mix(.35, .9, vUV.y) * mix(.6, 1., n.w);
  emit(o, vP);
#endif
}
