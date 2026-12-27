#version 320 es
#include "common.glsl"
#include "surface.glsl"
in vec3 vP;
in vec3 vN;
in vec4 vW, vX;
#if defined(DEPTH_ONLY)
void main() {}
#else
struct Mat {
  vec3 c;
  float h;
  vec2 n;
  float r, a;
};
Mat layer(float l, vec2 uv) {
  vec4 A = texture(uMatA, vec3(uv, l)), B = texture(uMatB, vec3(uv, l));
  return Mat(A.rgb, A.a, B.xy * 2. - 1., B.z, B.w);
}
Mat mixM(Mat a, Mat b, float w) {  // height-aware blend: tall details poke through
  float t = smoothstep(.35, .65, w + (b.h - a.h) * .45 * (1. - abs(w * 2. - 1.)));
  return Mat(mix(a.c, b.c, t), mix(a.h, b.h, t), mix(a.n, b.n, t), mix(a.r, b.r, t), mix(a.a, b.a, t));
}
void main() {
  vec3 N = normalize(vN);
  vec2 xz = vP.xz;
  float dist = distance(vP, uCam.xyz), macro = texture(uMatA, vec3(xz / 190., M_SNOW)).a,
        macro2 = texture(uMatA, vec3(xz.yx / 47., M_MUD)).a;
  Rut rut = sampleRut(xz);
  vec2 uv = xz;
#if defined(GBUFFER)
  if (rut.press > .004) {
    vec3 V = normalize(uCam.xyz - vP);
    uv -= V.xz / max(V.y, .25) * rut.press;
  }  // parallax into the rut
#endif
  float snow = max(vW.x, uWeather.y * (1. - .4 * vW.y) * smoothstep(.45, .8, N.y));
  snow = sat(snow + (macro2 - .5) * .5 * (1. - abs(snow * 2. - 1.)));
  Mat m = layer(M_GRASS, uv / 2.7);
  m.c *= mix(.62, 1.45, macro) * mix(vec3(1.), vec3(1.16, 1.02, .72), smoothstep(.45, .65, macro2));
  if (vX.z > .02) m = mixM(m, layer(M_FOREST, uv / 2.3), sat(vX.z * 1.25));
  m.c = mix(m.c, vec3(.028, .042, .016),
            sat((dist - 900.) / 900.) * vX.z);  // canopy colour past the tree draw distance
  if (vW.y > .01) m = mixM(m, layer(M_SAND, uv / 2.2), vW.y);
  if (vX.w > .01) m = mixM(m, layer(M_GRAVEL, uv / 1.7), vX.w);
  float trail = vW.w;
  if (trail > .01) {
    Mat d = layer(M_MUD, uv / 2.1);
    float w = sat(.35 + uWeather.x);
    d.c *= mix(1., .55, w);
    d.r = mix(d.r, d.r * .62, w * smoothstep(.62, .35, d.h));
    m = mixM(m, d, trail);
  }
  if (vW.z > .01) {
    vec3 b = pow(abs(N), vec3(4.));
    b /= b.x + b.y + b.z;
    Mat ry = layer(M_ROCK, vP.xz / 5.3), rx = layer(M_ROCK, vP.zy / 5.3), rz = layer(M_ROCK, vP.xy / 5.3),
        r = ry;
    r.c = ry.c * b.y + rx.c * b.x + rz.c * b.z;
    r.h = ry.h * b.y + rx.h * b.x + rz.h * b.z;
    r.a = ry.a * b.y + rx.a * b.x + rz.a * b.z;
    r.n = ry.n * b.y + rx.n.yx * b.x + rz.n * b.z;
    // Two larger octaves keep cliffs detailed when the base tile has mipped away.
    vec2 q = b.x > b.z ? vP.zy : vP.xy;
    vec4 fa = texture(uMatA, vec3(q / 43., M_ROCK)), ga = texture(uMatA, vec3(q / 260., M_ROCK));
    vec2 fn = texture(uMatB, vec3(q / 43., M_ROCK)).xy * 2. - 1.,
         gn = texture(uMatB, vec3(q / 260., M_ROCK)).xy * 2. - 1.;
    float fw = sat(dist / 60.);
    r.n += (fn * .9 + gn * .9) * fw;
    r.c *= mix(.55, 1.4, fa.a) * mix(.7, 1.25, ga.a);
    m = mixM(m, r, vW.z);
  }
  if (dist > 150.)
    snow = sat(snow +
               (texture(uMatA, vec3(xz / 380., M_ROCK)).a - .5) * 1.1 * sat((dist - 150.) / 300.) *
                   step(.02, snow) -
               smoothstep(.86, .62, N.y) * .8 * sat((dist - 150.) / 300.));
  float soft = 0.;
  Mat sn;
  if (snow > .01) {
    sn = layer(M_SNOW, uv / 3.1);
    sn.h = 1. - m.h * .6;
    m = mixM(m, sn, snow);
    soft = snow;
  }
  float wet = uWeather.x * (1. - snow);
  vec3 c = m.c;
  float r = m.r, ao = m.a * vX.x, sss = snow * .55;
  vec2 n = m.n * mix(1., mix(.35, 1., vW.z), sat(dist / 260.));
  c *= mix(1., .55, wet);
  r = mix(r, r * .5, wet * .8);
  if (vX.y > .01) {  // glazed lake ice with wind-blown snow patches
    Mat ic = layer(M_ICE, xz / 9.);
    float drift = sat(smoothstep(.63, .75, macro + (macro2 - .5) * .35) + uWeather.y * .6);
    Mat s2 = layer(M_SNOW, xz / 3.1);
    // Rubber scuffs polish the glaze into bright scratches.
    vec3 icC = mix(ic.c, vec3(.75, .82, .86), rut.rubber * .4);
    c = mix(c, mix(icC, s2.c, drift), vX.y);
    r = mix(r, mix(ic.r, s2.r, drift), vX.y);
    n = mix(n, mix(ic.n * .16, s2.n * .5, drift), vX.y);
    sss = mix(sss, .15 + .4 * drift, vX.y);
    ao = mix(ao, 1., vX.y);
  }
  // Pressed-in ruts: tilt the normal, darken the floor, expose churned soil.
  float press = sat(rut.press / .07);
  n += -rut.grad * vec2(1.) * 1.0;
  ao *= 1. - .45 * press;
  vec3 pressed = mix(c * .62, c * .86, snow);
  c = mix(c, pressed, press);
  c = mix(c, vec3(.05, .034, .021), rut.churn * press * .6 * (1. - snow));
  r = mix(r, mix(r * .8, .38, soft), press * .8);
  if (vP.y < .5) {
    float w = smoothstep(.5, -.05, vP.y);
    c *= mix(1., .5, w);
    r = mix(r, .25, w);
  }  // damp shoreline
  Surface s = surf0();
  s.albedo = c;
  s.N = blendN(N, vec2(n.x, n.y));
  s.rough = clamp(r, .03, 1.);
  s.ao = ao;
  s.sss = sss;
  emit(s, vP);
}
#endif
