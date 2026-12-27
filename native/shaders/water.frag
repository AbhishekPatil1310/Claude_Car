#version 320 es
#include "common.glsl"
uniform sampler2DArray uMatA, uMatB;
#include "lighting.glsl"
in vec3 vP;
out vec4 o;
uniform sampler2D uScene, uLin;
void main() {
  vec2 uv = gl_FragCoord.xy * uRes.zw;
  float zf = linDepth(gl_FragCoord.z), zs = texture(uLin, uv).r;
  if (zs < zf - .05) discard;
  vec3 V = normalize(uCam.xyz - vP);
  float t = uCam.w, dist = distance(vP, uCam.xyz);
  vec2 n = texture(uMatB, vec3(vP.xz / 7. + vec2(t * .021, t * .013), 3.)).xy +
           texture(uMatB, vec3(vP.zx / 4.1 - vec2(t * .027, t * .017), 3.)).xy +
           .6 * texture(uMatB, vec3(vP.xz / 23. - t * .008, 0.)).xy - 1.3;
  float amp = mix(.14, .5, sat(length(uWind.xy))) * mix(1., .35, sat(dist / 300.)) + uWeather.w * .25;
  vec3 N = normalize(vec3(n.x * amp, 1., n.y * amp));
  float depth = max(0., (zs - zf)) * max(V.y, .08);
  vec2 ruv = uv + N.xz * .05 * sat(depth);
  float zr = texture(uLin, ruv).r;
  if (zr < zf)
    ruv = uv;
  else
    depth = (zr - zf) * max(V.y, .08);
  vec3 T = exp(-vec3(.62, .20, .17) * depth * 2.1),
       body = vec3(.010, .035, .038) *
              (textureLod(uIrr, vec3(0, 1, 0), 0.).rgb + uSunCol.rgb * sat(uSunDir.y) * .3),
       c = textureLod(uScene, ruv, 0.).rgb * T + body * (1. - T);
  float nv = max(dot(N, V), .02), F = .02 + .98 * pow(1. - nv, 5.);
  vec3 R = reflect(-V, N);
  R.y = abs(R.y);
  vec3 e = textureLod(uEnv, R, .3).rgb;
  vec4 pl = planar(vP, N, uv, .04);
  e = mix(e, pl.rgb, pl.w);
  float nl;
  vec3 sp = brdf(N, V, uSunDir.xyz, vec3(0), vec3(.02), .09, nl) * nl * uSunCol.rgb * shadowHard(vP);
  float foam = smoothstep(.16, .02, depth) * (.4 + .6 * texture(uMatA, vec3(vP.xz / 1.7 + t * .03, 3.)).a);
  c = mix(c, e, F) + sp;
  c = mix(c, textureLod(uIrr, vec3(0, 1, 0), 0.).rgb * .7 + uSunCol.rgb * .12, foam * .35);
  o = vec4(applyFog(c, vP), 1.);
}
