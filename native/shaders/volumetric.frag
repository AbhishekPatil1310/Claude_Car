#version 320 es
#include "common.glsl"
#include "lighting.glsl"
in vec2 vUV;
out vec4 o;
uniform sampler2D uLin;
uniform sampler2DArray uMatA;
float hg(float c, float g) {
  return (1. - g * g) / (4. * PI * pow(1. + g * g - 2. * g * c, 1.5));
}
// Marches shadowed sun shafts, headlight cones and tunnel lamps through fog.
void main() {
  float zs = texelFetch(uLin, ivec2(gl_FragCoord.xy) * 2, 0).r;
  vec3 F = worldFromDepth(vUV, .5), v = normalize(F - uCam.xyz);
  float cosv = dot(v, -vec3(uView[0].z, uView[1].z, uView[2].z)), L = min(zs / max(cosv, .1), 380.),
        rnd = ign(gl_FragCoord.xy);
  int n = uInfo.w > 1.5 ? 26 : 16;
  vec3 c = vec3(0);
  float T = 1., ph = hg(dot(v, uSunDir.xyz), .62) * .8 + .03, prev = 0.;
  for (int i = 0; i < n; i++) {
    float x = (float(i) + rnd) / float(n), t = L * x * x, dt = max(t - prev, L * .002);
    prev = t;
    vec3 P = uCam.xyz + v * t;
    float nz = texture(uMatA, vec3(P.xz / 60. + uCam.w * .01, 3.)).a,
          den = uWeather.z * (.35 + 1.3 * nz) * exp(-max(P.y - uCam.y + 8., 0.) / 60.) + .00035 +
                uWeather.w * uWeather.y * .003;
    vec3 l = uSunCol.rgb * ph * shadowHard(P);
    if (uHeadCol.w > .01)
      for (int k = 0; k < 2; k++) {
        vec3 D = P - uHeadPos[k].xyz;
        float d2 = dot(D, D);
        D *= inversesqrt(d2);
        float a = dot(D, uHeadDir.xyz);
        l += uHeadCol.rgb * uHeadCol.w * smoothstep(.93, .995, a) / (d2 + 6.) *
             (.0035 + .011 * hg(-dot(v, D), .3));
      }
    for (int k = 0; k < int(uLampCol.w); k++) {
      vec3 D = uLampPos[k].xyz - P;
      l += uLampCol.rgb * .006 / (dot(D, D) + 1.5) * step(dot(D, D), 500.);
    }
    float e = exp(-den * dt);
    c += T * l * (1. - e);
    T *= e;
  }
  o = vec4(c, 1.);
}
