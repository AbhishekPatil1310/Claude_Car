#version 320 es
#include "common.glsl"
#include "surface.glsl"
in vec3 vP, vN;
in float vY, vT;
void main() {
#if !defined(DEPTH_ONLY)
  float macro = texture(uMatA, vec3(vP.xz / 190., M_SNOW)).a;
  Surface s = surf0();
  vec3 c = mix(vec3(.030, .042, .011), vec3(.17, .20, .058), vY);
  c = mix(c, vec3(.29, .235, .10) * (.35 + vY), smoothstep(.62, .95, vT) * .8);
  c *= mix(.7, 1.35, macro);
  c = mix(c, vec3(.82, .85, .9), uWeather.y * smoothstep(.3, .9, vY));
  s.albedo = c * mix(1., .75, uWeather.x);
  s.N = normalize(vN);
  s.rough = mix(.75, .45, uWeather.x);
  s.sss = .9 * vY;
  s.ao = mix(.35, 1., vY);
  emit(s, vP);
#endif
}
