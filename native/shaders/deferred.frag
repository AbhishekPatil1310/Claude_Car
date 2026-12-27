#version 320 es
#include "common.glsl"
uniform sampler2DArray uMatA;
#include "sky.glsl"
#include "lighting.glsl"
in vec2 vUV;
layout(location = 0) out vec4 oColor;
uniform sampler2D uG0, uG1, uG2, uDepth, uSsao;
void main() {
  float d = texelFetch(uDepth, ivec2(gl_FragCoord.xy), 0).r, rnd = ign(gl_FragCoord.xy);
  vec3 P = worldFromDepth(vUV, max(d, 1e-6)), V = normalize(uCam.xyz - P);
  if (d <= 0.) {
    vec3 v = -V;
    vec3 c = skyColor(v, 6, .5);
    float f = sat(uWeather.z * 55. / max(v.y + .05, .03));
    c = mix(c, textureLod(uEnv, normalize(vec3(v.x, max(v.y, .06), v.z)), 4.).rgb, min(f, .97));
    oColor = vec4(min(c, vec3(300.)), 1.);
    return;
  }
  vec4 g0 = texelFetch(uG0, ivec2(gl_FragCoord.xy), 0), g1 = texelFetch(uG1, ivec2(gl_FragCoord.xy), 0),
       g2 = texelFetch(uG2, ivec2(gl_FragCoord.xy), 0);
  vec3 alb = g0.rgb, N = octDec(unpack1212(g1.rgb));
  float rough = g1.a, metal = g2.r, coat = g2.g, sss = g2.b, emit = exp2(g2.a * 8.) - 1.;
  // Specular anti-aliasing: widen the lobe where normals vary between pixels.
  vec3 dn = fwidth(N);
  rough = sat(sqrt(rough * rough + min(dot(dn, dn) * .18, .12)));
  float nv = max(dot(N, V), .03);
  vec3 F0 = mix(vec3(.04), alb, metal), diff = alb * (1. - metal);
  float ss = texture(uSsao, vUV).r, sky = skyVis(P + N * .9, rnd, 8), ao = min(g0.a, ss) * mix(1., ss, .5);
  vec3 L = uSunDir.xyz;
  float nl, sh = shadowPCSS(P, N, rnd);
  vec3 c = vec3(0), b = brdf(N, V, L, diff, F0, rough, nl);
  c += b * nl * sh * uSunCol.rgb;
  if (sss > .01) {  // wrapped diffuse plus transmission of back light, tinted by the medium
    float w = sat((dot(N, L) + .5) / 2.25) - nl * .44, back = pow(sat(dot(-V, normalize(L + N * .35))), 5.),
          thru = sat(-dot(N, L)) * .55 + back * 1.3;
    vec3 tint = pow(max(diff, vec3(.001)), vec3(.62));
    float shs = mix(sh, 1., .12);
    c += uSunCol.rgb * shs * sss *
         (diff * max(w, 0.) / PI + tint * thru * .20 * (1. - .75 * step(.6, lum(diff))));
  }
  vec3 bounce =
      diff * .0 + vec3(.10, .095, .075) * mix(1., 5., uWeather.y) * uSunCol.rgb * max(L.y, 0.) * .12;
  vec3 irr = textureLod(uIrr, N, 0.).rgb + bounce * sat(.5 - .5 * N.y);
  vec3 msAo = ao / (1. - alb * (1. - ao) * .75);  // coloured multi-bounce AO
  c += diff * irr * msAo * sky;
  vec3 R = reflect(-V, N);
  float so = sat(pow(nv + ao, exp2(-16. * rough - 1.)) - 1. + ao) * mix(sky, 1., .06);
  float hor = sq(sat(1. + 1.2 * R.y));
  so *= mix(1., hor, step(.5, N.y));
  vec3 env = textureLod(uEnv, mix(R, N, rough * rough * .5), rough * 5.).rgb * so;
  vec4 pl = planar(P, N, vUV, rough);
  env = mix(env, pl.rgb, pl.w);
  c += env * envBRDF(F0, rough, nv);
  if (coat > .01) {  // clearcoat: second, mirror-smooth dielectric lobe
    float Fc = (.04 + .96 * pow(1. - nv, 5.)) * coat, n2;
    c *= 1. - Fc;
    vec3 bc = brdf(N, V, L, vec3(0), vec3(.04), .06, n2);
    c += bc * n2 * sh * uSunCol.rgb * coat;
    c += textureLod(uEnv, R, .35).rgb * Fc * mix(ao, 1., .3) * mix(sky, 1., .06) *
         mix(1., .25, sat(-R.y * 3.));
  }
  c += spot(P, N, V, diff, F0, rough, sss);
  if (emit > .01) c = alb * emit;
  oColor = vec4(min(applyFog(c, P), vec3(300.)), 1.);
}
