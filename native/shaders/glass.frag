#version 320 es
#include "common.glsl"
#include "lighting.glsl"
in vec3 vP, vN, vL;
in vec4 vUV;
in float vDent;
out vec4 o;
uniform float uInside;
void main() {
  vec3 V = normalize(uCam.xyz - vP), N = normalize(vN);
  if (dot(N, V) < 0.) N = -N;
  float nv = max(dot(N, V), .03), F = .04 + .96 * pow(1. - nv, 5.),
        sky = mix(skyVis(vP + vec3(0, .4, 0), .5, 4), 1., .06);
  vec3 R = reflect(-V, N), e = textureLod(uEnv, R, 0.).rgb * sky * mix(1., .25, sat(-R.y * 3.));
  float nl;
  vec3 s = brdf(N, V, uSunDir.xyz, vec3(0), vec3(.04), .05, nl) * nl * uSunCol.rgb * shadowHard(vP + N * .1);
  float drops = 0.;
  if (uWeather.w > .05) {
    vec2 q = vL.xz * 46., id = floor(q);
    float h = hash12(id + floor(uCam.w * .7 + hash12(id) * 9.) * 3.1);
    drops = step(1. - uWeather.w * .3, h) * smoothstep(.45, .3, length(fract(q) - .5));
  }
  float a = uInside > .5 ? .06 : .62;
  F = uInside > .5 ? F * .35 : F;
  o = vec4(e * F + s * (uInside > .5 ? .15 : 1.) + drops * textureLod(uEnv, -R, 2.).rgb * .22,
           a + (1. - a) * F + drops * .1);
}
