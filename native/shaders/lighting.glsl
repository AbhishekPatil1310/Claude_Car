// Shared direct/indirect lighting for the deferred, water and glass passes.
uniform sampler2DArrayShadow uShadowCmp;
uniform sampler2DArray uShadowRaw;
uniform samplerCube uEnv, uIrr;
uniform sampler2D uTopMap, uPlanar;
const float SHADOW_RANGE = 1200.;
int cascadeOf(vec3 P, out vec3 q, float jit) {
  for (int i = 0; i < 4; i++) {
    q = (uShadow[i] * vec4(P, 1.)).xyz;
    float m = .485 - jit * .03;
    if (all(lessThan(abs(q.xy - .5), vec2(m))) && q.z < 1.) return i;
  }
  return -1;
}
float shadowHard(vec3 P) {
  vec3 q;
  int c = cascadeOf(P, q, 0.);
  return c < 0 ? 1. : texture(uShadowCmp, vec4(q.xy, float(c), q.z - .0006));
}
/// Percentage-closer soft shadows: blocker search, then a penumbra that grows
/// with receiver-blocker distance and the sun's angular size.
float shadowPCSS(vec3 P, vec3 N, float rnd) {
  vec3 q;
  float nl = sat(dot(N, uSunDir.xyz));
  int c = cascadeOf(P, q, rnd);
  if (c < 0) return 1.;
  float texel = uCascadeSize[c] / float(textureSize(uShadowRaw, 0).x);
  q = (uShadow[c] * vec4(P + N * texel * (1.2 + 2.2 * (1. - nl)), 1.)).xyz;
  float bias = (texel * .7 + .004) / SHADOW_RANGE, phi = rnd * 6.2832, sz = uCascadeSize[c],
        search = max(uSunDir.w * 9., texel * 2.) / sz;
  int hi = uInfo.w > 1.5 ? 1 : 0;
  float bs = 0., bn = 0.;
  int nb = hi == 1 ? 10 : 6, nf = hi == 1 ? 16 : 9;
  for (int i = 0; i < nb; i++) {
    float z = textureLod(uShadowRaw, vec3(q.xy + vogel(i, nb, phi) * search, float(c)), 0.).r;
    if (z < q.z - bias) {
      bs += z;
      bn += 1.;
    }
  }
  if (bn < .5) return 1.;
  float pen = clamp((q.z - bs / bn) * SHADOW_RANGE * uSunDir.w * 2., texel * 1.1, 6.) / sz, s = 0.;
  float slope = bias * (1. + pen * sz / texel * .35);
  for (int i = 0; i < nf; i++)
    s += texture(uShadowCmp, vec4(q.xy + vogel(i, nf, phi + 1.) * pen, float(c), q.z - slope));
  return s / float(nf);
}
/// Overhead occlusion from a top-down depth map: darkens tunnels and forest floors.
float skyVis(vec3 P, float rnd, int n) {
  vec2 r = (P.xz - uTop.xy) / uTop.z;
  float e = max(abs(r.x), abs(r.y));
  if (e > .97) return 1.;
  float s = 0.;
  for (int i = 0; i < n; i++) {
    vec2 v = vogel(i, n, rnd * 6.2832);
    vec2 uv = r * .5 + .5 + v * 3.6 / (uTop.z * 2.);
    float top = uTop.w - textureLod(uTopMap, uv, 0.).r * 400.;
    s += smoothstep(1.3, .35, top - P.y);
  }
  return mix(s / float(n), 1., smoothstep(.85, .97, e));
}
vec3 envBRDF(vec3 F0, float r, float nv) {
  vec4 c0 = vec4(-1, -.0275, -.572, .022), c1 = vec4(1, .0425, 1.04, -.04), q = r * c0 + c1;
  float a = min(q.x * q.x, exp2(-9.28 * nv)) * q.x + q.y;
  vec2 ab = vec2(-1.04, 1.04) * a + q.zw;
  return F0 * ab.x + ab.y * sat(50. * F0.g);
}
float ggx(float nh, float a) {
  float d = nh * nh * (a * a - 1.) + 1.;
  return a * a / (PI * d * d + 1e-7);
}
vec3 brdf(vec3 N, vec3 V, vec3 L, vec3 alb, vec3 F0, float rough, out float nl) {
  nl = sat(dot(N, L));
  vec3 H = normalize(V + L);
  float nv = max(dot(N, V), .04), nh = sat(dot(N, H)), vh = sat(dot(V, H)), a = max(rough * rough, .0025),
        k = a * .5;
  vec3 F = F0 + (1. - F0) * pow(1. - vh, 5.);
  float G = 1. / ((nl * (1. - k) + k) * (nv * (1. - k) + k) * 4.);
  return alb / PI * (1. - F) + min(ggx(nh, a) * G, 400.) * F;
}
/// Mirror pass lookup; w = confidence that P lies on the reflection plane.
vec4 planar(vec3 P, vec3 N, vec2 uv, float rough) {
  if (uPlaneInfo.x < .5) return vec4(0);
  float h = abs(dot(uPlane.xyz, P) + uPlane.w), w = smoothstep(uPlaneInfo.y, uPlaneInfo.y * .35, h) *
                                                    smoothstep(.45, .25, rough) *
                                                    smoothstep(.75, .9, dot(N, uPlane.xyz));
  if (w <= 0.) return vec4(0);
  vec3 vN = mat3(uView) * (N - uPlane.xyz * dot(N, uPlane.xyz));
  vec2 o = vN.xy * vec2(.22, .30);
  return vec4(textureLod(uPlanar, clamp(uv + o, .002, .998), rough * 14.).rgb, w);
}
vec3 spot(vec3 P, vec3 N, vec3 V, vec3 alb, vec3 F0, float rough, float sss) {
  vec3 c = vec3(0);
  float nl;
  if (uHeadCol.w > .01)
    for (int i = 0; i < 2; i++) {
      vec3 L = uHeadPos[i].xyz - P;
      float d2 = dot(L, L);
      L *= inversesqrt(d2);
      float a = dot(-L, uHeadDir.xyz);
      if (a < .80) continue;
      vec3 up = vec3(0, 1, 0);
      float vert = -L.y - uHeadDir.y,
            cone = smoothstep(.80, .99, a) * mix(1., .18, smoothstep(.0, .05, vert));
      vec3 b = brdf(N, V, L, alb, F0, rough, nl);
      c += b * nl * cone * uHeadCol.rgb * uHeadCol.w / (d2 + 70.);
    }
  for (int i = 0; i < 2; i++) {
    vec3 L = uTailPos[i].xyz - P;
    float d2 = dot(L, L);
    if (d2 > 90. || uTailCol.w < .01) continue;
    L *= inversesqrt(d2);
    c += brdf(N, V, L, alb, F0, max(rough, .2), nl) * nl * uTailCol.rgb * uTailCol.w / (d2 + .4);
  }
  for (int i = 0; i < int(uLampCol.w); i++) {
    vec3 L = uLampPos[i].xyz - P;
    float d2 = dot(L, L);
    if (d2 > 700.) continue;
    float f = sq(sat(1. - d2 / 700.));
    L *= inversesqrt(d2);
    c += brdf(N, V, L, alb, F0, max(rough, .12), nl) * nl * uLampCol.rgb * f / (d2 + .5);
  }
  return c;
}
/// Exponential height fog with sun in-scatter; near-field shafts come from volumetric.frag.
vec3 applyFog(vec3 c, vec3 P) {
  vec3 d = P - uCam.xyz;
  float L = length(d);
  vec3 v = d / max(L, 1e-3);
  float H = mix(850., 90., sat(uWeather.z * 60.)), y0 = uCam.y - 20.,
        k = max(abs(v.y), 1e-4) * sign(v.y + 1e-6) / H;
  float od = uWeather.z * exp(-max(y0, 0.) / H) * (1. - exp(-clamp(L * k, -20., 20.))) / k;
  od = min(od, 12.);
  vec3 ext = exp(-od * vec3(.9, 1., 1.12));
  vec3 vh = normalize(vec3(v.x, max(v.y, .06), v.z));
  vec3 fc = textureLod(uEnv, vh, 4.).rgb * .92;
  float s = max(dot(v, uSunDir.xyz), 0.);
  fc += uSunCol.rgb * (pow(s, 24.) * .035 + pow(s, 5.) * .018) * smoothstep(120., 500., L);
  return c * ext + fc * (1. - ext);
}
