#version 320 es
#include "common.glsl"
#include "surface.glsl"
in vec3 vP, vN;
in vec3 vT;
in vec3 vI;
uniform sampler2DArray uLeaf;  // foliage cards: albedo, coverage
#if defined(IMPOSTOR_BAKE)
layout(location = 0) out vec4 oA;
layout(location = 1) out vec4 oN;
#endif
void main() {
  bool bark = vT.z > 100.;
  vec4 t = vec4(1);
  if (!bark) {
    t = texture(uLeaf, vec3(vT.xy, vT.z));
    vec2 d = vT.xy * vec2(textureSize(uLeaf, 0).xy);
    float lod = max(0., .5 * log2(max(dot(dFdx(d), dFdx(d)), dot(dFdy(d), dFdy(d)))));
    if (t.a * (1. + lod * .10) < .45) discard;
  }  // keep coverage constant across mips
#if !defined(DEPTH_ONLY)
  vec3 N = normalize(vN);
  if (!gl_FrontFacing && !bark) N = normalize(N * vec3(1, .6, 1));
  vec3 c;
  if (bark) {
    float v = vnoise(vec2(atan(N.x, N.z) * 5., vP.y * 2.2)),
          w = vnoise(vec2(atan(N.x, N.z) * 14., vP.y * 6.));
    bool birch = vI.z > 1.5 && vI.z < 2.5;
    c = birch ? mix(vec3(.62, .60, .55), vec3(.03),
                    smoothstep(.62, .72, vnoise(vec2(atan(N.x, N.z) * 1.5, vP.y * 9.))))
              : mix(vec3(.035, .024, .016), vec3(.14, .095, .062), v * .6 + w * .4);
  } else
    c = t.rgb * mix(vec3(.72, .85, .75), vec3(1.25, 1.12, .8), vI.y);
#if defined(IMPOSTOR_BAKE)
  oA = vec4(c, 1.);
  oN = vec4(N * .5 + .5, bark ? 0. : 1.);
#else
  Surface s = surf0();
  float sn = max(vI.x, uWeather.y) * smoothstep(.1, .65, N.y + (vnoise(vP.xz * 3. + vP.y * 2.) - .5) * .9);
  c = mix(c, vec3(.84, .87, .92), sn * .92);
  s.albedo = c;
  s.N = N;
  s.rough = mix(.72, .6, sn);
  s.sss = bark ? 0. : mix(.85, .5, sn);
  s.ao = bark ? .75 : mix(.45, 1., sat(length(vN.xz) * .5 + .5 * N.y + .15));
  emit(s, vP);
#endif
#endif
}
