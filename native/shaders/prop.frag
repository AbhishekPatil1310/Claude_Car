#version 320 es
#include "common.glsl"
#include "surface.glsl"
in vec3 vP, vN;
in vec4 vM;
in float vSnow;
#if defined(DEPTH_ONLY)
void main() {}
#else
void main() {
  Surface s = surf0();
  vec3 N = normalize(vN), b = pow(abs(N), vec3(4.));
  b /= b.x + b.y + b.z;
  int id = int(vM.x * 255. + .5);
  vec2 uv = b.y > .5 ? vP.xz : (b.x > b.z ? vP.zy : vP.xy);
  float grime = vnoise(uv * 1.3) * .6 + .4 * vnoise(uv * 9.);
  if (id == 0) {
    vec2 u = uv / 3.3;
    vec4 A = texture(uMatA, vec3(u, M_CONCRETE)), B = texture(uMatB, vec3(u, M_CONCRETE));
    s.albedo = A.rgb * mix(.7, 1.1, grime);
    s.rough = B.z;
    s.ao = B.w;
    N = blendN(N, (B.xy * 2. - 1.) * .6);
  } else if (id == 1) {
    s.albedo = mix(vec3(.50, .52, .54), vec3(.23, .13, .07), smoothstep(.62, .8, grime) * .7);
    s.metal = 1. - smoothstep(.62, .8, grime);
    s.rough = mix(.38, .8, grime);
  }  // galvanised steel, rust blooms
  else if (id == 2) {
    s.albedo = vec3(.72);
    s.rough = .5;
  }  // white post
  else if (id == 3) {
    s.albedo = vec3(.60, .03, .02);
    s.rough = .35;
    s.sss = .8;
  }  // red reflector
  else if (id == 4) {
    vec2 u = uv / 2.1;
    vec4 A = texture(uMatA, vec3(u, M_ROCK)), B = texture(uMatB, vec3(u, M_ROCK));
    s.albedo = A.rgb * mix(.7, 1.3, vM.y);
    s.rough = B.z;
    s.ao = B.w;
    N = blendN(N, (B.xy * 2. - 1.) * 1.0);
  } else if (id == 5) {
    s.albedo = vec3(1., .78, .50);
    s.emit = 26.;
  }  // tunnel lamp
  else if (id == 6) {
    s.albedo = vec3(.02);
    s.rough = .4;
  }  // black panel
  else if (id == 7) {
    s.albedo = vec3(1., .42, .04);
    s.emit = 3. + 12. * (1. - uSunCol.w);
  }  // checkpoint light
  else {
    s.albedo = vec3(.62, .05, .02);
    s.rough = .4;
    s.coat = .4;
  }  // painted sign
  if (s.emit <= 0.) {
    float sn = max(vSnow, uWeather.y) * smoothstep(.35, .8, N.y + (grime - .5) * .5) *
               (id == 4 || vSnow > 0. ? 1. : .9);
    s.albedo = mix(s.albedo, vec3(.86, .88, .92), sn);
    s.rough = mix(s.rough, .65, sn);
    s.metal *= 1. - sn;
    s.sss = max(s.sss, sn * .4);
    s.rough = mix(s.rough, s.rough * .5, uWeather.x * .7);
  }
  s.N = N;
  emit(s, vP);
}
#endif
