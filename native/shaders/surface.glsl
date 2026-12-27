// Material contract. Every opaque material fills a Surface and calls emit().
//   GBUFFER    : writes the four G-buffer targets
//   REFLECTION : shades immediately with a cheap forward model (planar pass)
//   DEPTH_ONLY : alpha test only
struct Surface {
  vec3 albedo;
  float ao;
  vec3 N;
  float rough;
  float metal;
  float coat;
  float sss;
  float emit;
};
Surface surf0() {
  return Surface(vec3(.5), 1., vec3(0, 1, 0), .8, 0., 0., 0., 0.);
}
#if defined(GBUFFER)
layout(location = 0) out vec4 oAlbedo;    // sRGB albedo (or emissive colour), baked AO
layout(location = 1) out vec4 oNormal;    // octahedral 12+12 bit normal, roughness
layout(location = 2) out vec4 oParams;    // metal, clearcoat, subsurface, log emissive
layout(location = 3) out vec2 oVelocity;  // uv-space motion since last frame, unjittered
in vec4 vClip, vPrevClip;
void emit(Surface s, vec3 P) {
  oAlbedo = vec4(s.albedo, s.ao);
  oNormal = vec4(pack1212(octEnc(normalize(s.N))), s.rough);
  oParams = vec4(s.metal, s.coat, s.sss, log2(1. + s.emit) / 8.);
  oVelocity = (vClip.xy / vClip.w - vPrevClip.xy / vPrevClip.w) * .5;
}
#elif defined(REFLECTION)
layout(location = 0) out vec4 oColor;
uniform samplerCube uEnv, uIrr;
uniform sampler2DArrayShadow uShadowCmp;
void emit(Surface s, vec3 P) {
  if (dot(uPlane.xyz, P) + uPlane.w < .02) discard;
  vec3 V = normalize(uCam.xyz - P), N = normalize(s.N);
  float sh = 1.;
  for (int i = 1; i < 4; i++) {
    vec3 q = (uShadow[i] * vec4(P + N * .15, 1.)).xyz;
    if (all(lessThan(abs(q - .5), vec3(.49)))) {
      sh = texture(uShadowCmp, vec4(q.xy, float(i), q.z - .0008));
      break;
    }
  }
  float nl = sat(dot(N, uSunDir.xyz));
  vec3 R = reflect(-V, N), F0 = mix(vec3(.04), s.albedo, s.metal),
       F = F0 + (1. - F0) * pow(1. - sat(dot(N, V)), 5.) * (1. - s.rough);
  vec3 c = s.albedo * (1. - s.metal) *
           (uSunCol.rgb * sh * (nl + s.sss * .3) / PI + textureLod(uIrr, N, 0.).rgb * s.ao);
  c += textureLod(uEnv, R, s.rough * 5.).rgb * max(F, vec3(.04) * s.coat) * s.ao;
  if (s.emit > 0.) c = s.albedo * s.emit;
  oColor = vec4(c, 1.);
}
#else
void emit(Surface s, vec3 P) {}
#endif
#if !defined(DEPTH_ONLY)
uniform sampler2DArray uMatA, uMatB;  // baked: albedo+height / normal.xy, rough, ao
uniform sampler2D uRutMap;            // press depth, berm height, rubber, churn
const float M_GRASS = 0., M_MUD = 1., M_ROCK = 2., M_SNOW = 3., M_SAND = 4., M_ASPHALT = 5., M_ICE = 6.,
            M_CONCRETE = 7., M_FOREST = 8., M_GRAVEL = 9.;
struct Rut {
  float press, berm, rubber, churn;
  vec2 grad;
};
/// Height-to-normal conversion of the live tyre-track map around P.
Rut sampleRut(vec2 xz) {
  Rut r = Rut(0., 0., 0., 0., vec2(0));
  vec2 q = abs(xz - uRut.xy) * uRut.w;
  float edge = max(q.x, q.y);
  if (edge > .49) return r;
  vec2 uv = xz * uRut.w;
  float t = 1. / float(textureSize(uRutMap, 0).x);
  vec4 c = texture(uRutMap, uv);
  if (c.x + c.y + c.z < .0005 && texture(uRutMap, uv + vec2(t * 3., 0)).x < .0005) return r;
#define H(o) dot(textureLod(uRutMap, uv + (o) * t, 0.).xy, vec2(-1., 1.))
  float s = uRut.z * t * 2., f = smoothstep(.49, .42, edge);
  r.grad = vec2(H(vec2(1, 0)) - H(vec2(-1, 0)), H(vec2(0, 1)) - H(vec2(0, -1))) / s * f;
  r.press = c.x * f;
  r.berm = c.y * f;
  r.rubber = c.z * f;
  r.churn = c.w * f;
  return r;
}
#endif
