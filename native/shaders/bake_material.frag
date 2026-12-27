#version 320 es
#include "common.glsl"
// Bakes one tileable PBR layer from multi-octave noise. Height drives the
// normal, AO and part of the roughness so all maps stay consistent.
// Compiled once per LAYER; HEIGHT_PASS writes the height field that the second
// pass differentiates, which keeps every program small and quick to compile.
in vec2 vUV;
const float uLayer = float(LAYER);
#if defined(HEIGHT_PASS)
layout(location = 0) out float oH;
#else
layout(location = 0) out vec4 oA;
layout(location = 1) out vec4 oB;
uniform sampler2D uTex;
#endif
float h1(vec2 i, float p) {
  return hash12(mod(i, p) + uLayer * 37.);
}
vec2 h2(vec2 i, float p) {
  return hash22(mod(i, p) + uLayer * 53.);
}
float tn(vec2 u, float p) {
  u *= p;
  vec2 i = floor(u), f = fract(u);
  f = f * f * f * (f * (f * 6. - 15.) + 10.);
  return mix(mix(h1(i, p), h1(i + vec2(1, 0), p), f.x), mix(h1(i + vec2(0, 1), p), h1(i + 1., p), f.x), f.y);
}
float tf(vec2 u, float p, int o) {
  float s = 0., a = .5, n = 0.;
  for (int k = 0; k < o; k++) {
    s += a * tn(u, p);
    n += a;
    a *= .5;
    p *= 2.;
  }
  return s / n;
}
float ridge(vec2 u, float p, int o) {
  float s = 0., a = .5, n = 0.;
  for (int k = 0; k < o; k++) {
    s += a * (1. - abs(tn(u, p) * 2. - 1.));
    n += a;
    a *= .5;
    p *= 2.;
  }
  return s / n;
}
vec3 cell(vec2 u, float p) {
  u *= p;
  vec2 i = floor(u), f = fract(u);
  float a = 9., b = 9., id = 0.;
  for (int y = -1; y <= 1; y++)
    for (int x = -1; x <= 1; x++) {
      vec2 g = vec2(x, y);
      float d = length(g + h2(i + g, p) - f);
      if (d < a) {
        b = a;
        a = d;
        id = h1(i + g + 7., p);
      } else if (d < b)
        b = d;
    }
  return vec3(a, b, id);
}
float stones(vec2 u, float p) {
  vec3 c = cell(u, p);
  return smoothstep(.0, .35, c.y - c.x) * (.55 + .45 * c.z) * (1. - c.x * .5);
}
float height(vec2 u) {
#if LAYER == 0
  return .55 * tf(u, 6., 6) + .3 * ridge(u, 48., 4) + .15 * tn(u, 180.);
#elif LAYER == 1
  {
    vec3 c = cell(u + .03 * vec2(tn(u, 9.), tn(u + .4, 9.)), 26.);
    return .62 * tf(u, 5., 7) + .22 * smoothstep(.0, .5, c.y - c.x) +
           .16 * smoothstep(.62, .8, tf(u + .3, 40., 3));
  }
#elif LAYER == 2
  {
    float r = ridge(u + .06 * vec2(tf(u, 4., 4), tf(u + .5, 4., 4)), 5., 7);
    vec3 c = cell(u + .05 * tf(u, 6., 3), 7.);
    return .55 * r + .25 * smoothstep(.0, .12, c.y - c.x) + .2 * tf(u, 20., 5);
  }
#elif LAYER == 3
  return .72 * tf(u, 4., 5) + .2 * tf(u, 40., 3) + .08 * tn(u, 256.);
#elif LAYER == 4
  {
    float w = tf(u, 5., 4), s = sin((u.y * 22. + w * 3.2) * 2. * PI);
    return .5 + .22 * (1. - pow(.5 + .5 * s, 1.4)) + .2 * w + .06 * tn(u, 300.);
  }
#elif LAYER == 5
  {
    float a = stones(u, 90.), b = stones(u + .37, 150.);
    return .62 * max(a, b * .9) + .16 * tf(u, 200., 2) + .22 * tf(u, 5., 5);
  }
#elif LAYER == 6
  {
    vec3 c = cell(u + .08 * vec2(tf(u, 5., 4), tf(u + .3, 5., 4)), 5.);
    float cr = smoothstep(.0, .025, c.y - c.x);
    return .8 + .06 * tf(u, 6., 5) - .10 * (1. - cr) - .03 * smoothstep(.55, .8, tf(u, 30., 4));
  }
#elif LAYER == 7
  return .7 + .14 * tf(u, 8., 6) - .2 * smoothstep(.70, .8, tn(u, 70.)) + .05 * tn(u, 260.);
#elif LAYER == 8
  return .4 * tf(u, 7., 5) + .35 * ridge(u * vec2(1.), 70., 3) +
         .25 * smoothstep(.0, .3, cell(u, 34.).y - cell(u, 34.).x);
#else
  return .75 * max(stones(u, 34.), stones(u + .23, 60.) * .7) + .25 * tf(u, 8., 5);
#endif
}
#if defined(HEIGHT_PASS)
void main() {
  oH = height(vUV);
}
#else
float hgt(vec2 u) {
  return textureLod(uTex, u, 0.).r;
}
void main() {
  const int L = LAYER;
  vec2 u = vUV;
  float e = 1. / 1024., h = hgt(u), hx = hgt(u + vec2(e, 0)), hy = hgt(u + vec2(0, e));
  float k[10] = float[](9., 12., 26., 5., 6., 7., 3.5, 4.5, 11., 15.);
  vec2 g = (vec2(hx, hy) - h) * k[L] * 5.;
  vec3 n = normalize(vec3(-g, 1.));
  float hb = .25 * (hgt(u + 9. * e) + hgt(u - 9. * e) + hgt(u + 9. * e * vec2(1, -1)) +
                    hgt(u + 9. * e * vec2(-1, 1))),
        ao = sat(1. - max(0., hb - h) * 2.6);
  float v = tf(u + .17, 7., 6), f = tn(u, 230.);
  vec3 c;
  float r;
#if LAYER == 0
  {
    c = mix(vec3(.050, .062, .018), vec3(.125, .135, .042), h);
    c = mix(c, vec3(.16, .13, .065), smoothstep(.5, .72, v) * .55);
    r = .92;
  }
#elif LAYER == 1
  {
    c = mix(vec3(.055, .036, .022), vec3(.17, .12, .078), h * .8 + .2 * f);
    r = mix(.62, .93, h);
  }
#elif LAYER == 2
  {
    c = mix(vec3(.085, .080, .076), vec3(.27, .255, .235), h);
    c = mix(c, vec3(.17, .12, .075), smoothstep(.55, .75, v) * .45);
    c = mix(c, vec3(.09, .10, .05), smoothstep(.66, .8, tf(u, 16., 4)) * .5);
    r = .84 - .1 * f;
  }
#elif LAYER == 3
  {
    c = mix(vec3(.72, .77, .84), vec3(.90, .91, .93), h);
    r = .62 - .22 * step(.93, f);
  }
#elif LAYER == 4
  {
    c = mix(vec3(.38, .27, .155), vec3(.56, .42, .255), h) * (.92 + .16 * f);
    r = .88;
  }
#elif LAYER == 5
  {
    vec3 a = mix(vec3(.022), vec3(.115, .112, .106), h * (.55 + .45 * cell(u, 90.).z));
    c = mix(a, a * 1.35, smoothstep(.45, .7, v));
    r = mix(.93, .74, h) + .05 * f;
  }
#elif LAYER == 6
  {
    float cr = 1. - smoothstep(.0, .03,
                               cell(u + .08 * vec2(tf(u, 5., 4), tf(u + .3, 5., 4)), 5.).y -
                                   cell(u + .08 * vec2(tf(u, 5., 4), tf(u + .3, 5., 4)), 5.).x);
    c = mix(vec3(.055, .125, .165), vec3(.20, .32, .38), v);
    c = mix(c, vec3(.60, .70, .75), cr * .75 + .3 * smoothstep(.55, .75, tf(u + .6, 9., 6)));
    r = .045 + .10 * smoothstep(.45, .7, v) + .3 * cr;
  }
#elif LAYER == 7
  {
    c = mix(vec3(.21, .205, .195), vec3(.35, .34, .325), h * .6 + v * .4);
    c *= mix(1., .6, smoothstep(.58, .8, tf(u * vec2(1., 1.) + .3, 6., 5)));
    r = .84;
  }
#elif LAYER == 8
  {
    c = mix(vec3(.036, .024, .013), vec3(.145, .092, .046), h);
    c = mix(c, vec3(.05, .07, .022), smoothstep(.55, .7, v) * .7);
    r = .93;
  }
#else
  {
    c = mix(vec3(.09, .083, .075), vec3(.30, .28, .25), h * (.6 + .4 * f));
    r = .88;
  }
#endif
  oA = vec4(c, h);
  oB = vec4(n.xy * .5 + .5, r, ao);
}
#endif
