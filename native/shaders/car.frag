#version 320 es
#include "common.glsl"
#include "surface.glsl"
in vec3 vP, vN, vL;
in vec4 vUV;
in float vDent;
#if defined(DEPTH_ONLY)
void main() {}
#else
uniform vec4 uBase;  // rgb base colour, w metallic
uniform vec4 uMat;   // roughness, clearcoat, emissive strength, subsurface (lenses)
uniform vec4 uUVX;   // normal-map uv scale xy, normal strength, base-map flag
uniform vec4 uStripe;  // twin racing stripes: centre offset, half width (0 = none)
uniform vec4 uKind;  // x paint, y tyre, z grime level, w snow grime
uniform sampler2D uBaseMap, uNormMap, uAoMap;
void main() {
  Surface s = surf0();
  vec3 N = normalize(vN), V = normalize(uCam.xyz - vP);
  bool lining = !gl_FrontFacing && uKind.x > .5;  // inside of a painted panel: trim, not paint
  if (!gl_FrontFacing) N = -N;
  s.albedo = uBase.rgb;
  s.metal = uBase.w;
  s.rough = uMat.x;
  s.coat = uMat.y;
  s.sss = uMat.w;
  if (lining) {
    s.albedo = vec3(.02);
    s.metal = s.coat = 0.;
    s.rough = .85;
  }
  s.ao = mix(1., texture(uAoMap, vUV.zw).r, .9);
  if (uUVX.w > .5) s.albedo *= texture(uBaseMap, vUV.xy * (uUVX.w > 1.5 ? vec2(20., 10.) : vec2(1.))).rgb;
  if (uUVX.z > 0.) {  // derivative TBN, so no tangent stream is needed
    vec2 uv = vUV.xy * uUVX.xy;
    vec3 dp1 = dFdx(vP), dp2 = dFdy(vP);
    vec2 d1 = dFdx(uv), d2 = dFdy(uv);
    vec3 a = cross(dp2, N), b = cross(N, dp1), T = a * d1.x + b * d2.x, Bt = a * d1.y + b * d2.y;
    float m = max(dot(T, T), dot(Bt, Bt));
    if (m > 1e-20) {
      vec3 t = texture(uNormMap, uv).xyz * 2. - 1.;
      float iv = inversesqrt(m);
      N = normalize(T * iv * t.x * uUVX.z + Bt * iv * t.y * uUVX.z + N * max(t.z, .2));
    }
  }
  if (uKind.x > .5 && uStripe.y > 0. && !lining) {
    // Painted over the top, nose and tail but not down the flanks.
    float side = abs((mat3(uCarInv) * N).x), e = fwidth(vL.x) + .001;
    float st = smoothstep(uStripe.y + e, uStripe.y - e, abs(abs(vL.x) - uStripe.x)) * smoothstep(.85, .7, side);
    s.albedo = mix(s.albedo, vec3(.80, .79, .76), st);
    s.metal *= 1. - st;
  }
  if (uKind.x > .5 && !lining) {  // two-tone metallic flake under a mirror clearcoat
    float f = pow(1. - sat(dot(N, V)), 2.5);
    s.albedo = mix(s.albedo, s.albedo * vec3(.45, .30, .62), f * .75);
    vec3 q = floor(vL * 1300.);
    vec2 h = hash22(q.xy + q.z * 7.13);
    float d = distance(vP, uCam.xyz), fl = smoothstep(9., 1.5, d);
    N = normalize(N + (vec3(h, hash12(q.zx)) - .5) * .055 * fl);
    float sc = smoothstep(.35, .8, vDent) * step(.5, vnoise(vL.xy * 60.) + .3 * vDent);
    s.albedo = mix(s.albedo, vec3(.32), sc * .8);
    s.coat *= 1. - sc;
    s.rough = mix(s.rough, .55, sc);
  }
  if (uKind.y > .5) {
    s.rough = mix(.86, .5, uWeather.x * .6);
    s.coat = 0.;
  }  // rubber never glazes over
  // Road grime climbs from the sills and behind the wheels.
  float g = uKind.z;
  if (g > .01) {
    float low = smoothstep(.85, .1, vL.y), n = fbm2(vL.zy * 7. + vL.x, 4);
    float m = sat((low * 1.1 + n - .75) * 2.2) * g;
    vec3 gc = mix(vec3(.10, .075, .05), vec3(.78, .81, .85), uKind.w);
    s.albedo = mix(s.albedo, gc, m * .85);
    s.rough = mix(s.rough, .9, m);
    s.coat *= 1. - m;
    s.metal *= 1. - m;
  }
  s.N = N;
  s.emit = uMat.z;
  if (uMat.z > 0.) s.albedo = uBase.rgb * (uUVX.w > .5 ? texture(uBaseMap, vUV.xy).rgb : vec3(1.));
  emit(s, vP);
}
#endif
