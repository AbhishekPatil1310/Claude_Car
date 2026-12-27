#version 320 es
#include "common.glsl"
#include "surface.glsl"
in vec3 vP;
in vec3 vN;
in vec2 vUV;
in vec4 vX;  // vUV: lateral metres (+left), arc length
#if defined(DEPTH_ONLY)
void main() {}
#else
float line(float x, float c, float w) {
  float a = fwidth(x) + .004;
  return smoothstep(w + a, w - a, abs(x - c));
}
void main() {
  vec2 xz = vP.xz;
  vec3 N = normalize(vN);
  float hw = vX.y * 8., lat = vUV.x, s = vUV.y, al = abs(lat), inside = 1. - vX.w;
  vec4 A = texture(uMatA, vec3(xz / 1.35, M_ASPHALT)), B = texture(uMatB, vec3(xz / 1.35, M_ASPHALT));
  vec4 A2 = texture(uMatA, vec3(xz.yx / 7.7, M_ASPHALT));
  float macro = texture(uMatA, vec3(xz / 31., M_MUD)).a, fine = texture(uMatA, vec3(xz / 5.1, M_ROCK)).a;
  // Two worn wheel paths per lane, polished smoother and slightly paler.
  float lane = al - hw * .5, track = smoothstep(.42, .12, abs(abs(lane) - .8));
  vec3 c = A.rgb * mix(.78, 1.3, macro) * mix(.85, 1.15, A2.a);
  c = mix(c, c * 1.18 + .006, track * .7);
  float r = B.z - track * .10;
  vec2 n = (B.xy * 2. - 1.) * mix(1., .55, track);
  float oil = smoothstep(.35, .0, abs(lane)) * smoothstep(.45, .75, macro);
  c *= 1. - .3 * oil;
  // Cracks and tar-sealed repairs from ridged noise.
  float k = abs(vnoise(xz * .55 + 3. * vnoise(xz * .3)) - .5),
        crack = smoothstep(.012, .003, k) * smoothstep(.42, .62, macro + vX.z * .12);
  c = mix(c, vec3(.010), crack * .85);
  r = mix(r, .55, crack * .7);
  n *= 1. - crack * .5;
  float patchM =
      smoothstep(.72, .74, vnoise(vec2(floor(lat / 2.8), floor(s / 7.)) * 3.7)) * step(al, hw - .6);
  c = mix(c, c * .55, patchM * .8);
  // Paint: solid edges, dashed or double centre; abraded by the same grain.
  float edge = line(al, hw - .32, .065), dash = step(fract(s / 9.), .36),
        centre = vX.z > .5 ? line(al, .11, .05) : line(lat, 0., .065) * dash;
  float paint = max(edge, centre) * smoothstep(.18, .42, A.a + .30 - .35 * smoothstep(.45, .8, fine));
  vec3 pc = vX.z > .5 && centre > edge ? vec3(.62, .43, .06) : vec3(.62, .62, .58);
  c = mix(c, pc, paint);
  r = mix(r, .55, paint);
  n *= 1. - .6 * paint;
  Rut rut = sampleRut(xz);
  c = mix(c, vec3(.008), rut.rubber * .82 * (1. - .5 * A.a));
  r = mix(r, .62, rut.rubber * .6);  // rubber stays matte-ish, never mirror
  float edgeDirt = smoothstep(hw - .9, hw + .1, al + (fine - .5) * .8);
  c = mix(c, vec3(.085, .07, .05) * (.6 + fine), edgeDirt * .55);
  r = mix(r, .92, edgeDirt * .5);
  // Rain: darken, smooth, then pool where low-frequency height is lowest.
  float wet = uWeather.x * inside, snowV = max(vX.x, uWeather.y) * inside;
  wet = max(wet, snowV * .45);
  float low = texture(uMatA, vec3(xz / 17., M_SNOW)).a + .10 * track - .12 * smoothstep(1., .0, al),
        pud = smoothstep(.56, .63, low + (wet - 1.) * .55) * smoothstep(.35, .8, wet);
  c *= mix(1., .52, wet);
  r = mix(r, mix(r * .52, .30, A.a), wet);
  n *= 1. - .55 * wet;
  vec2 rip = vec2(0);
  if (uWeather.w > .05 && pud > .01) {
    vec2 q = xz * 5., id = floor(q);
    vec2 o = hash22(id);
    float t = fract(uCam.w * 1.3 + hash12(id + 9.)), d = length(fract(q) - .3 - .4 * o);
    rip = normalize(fract(q) - .3 - .4 * o + 1e-4) * sin(38. * (d - t * .5)) *
          smoothstep(.12, .0, abs(d - t * .5)) * (1. - t) * .22 * uWeather.w;
  }
  c *= 1. - .35 * pud;
  r = mix(r, .028, pud);
  n = mix(n, rip, pud);
  float ao = mix(B.w, 1., pud), sss = 0.;
  // Snow: ploughed wheel paths show tarmac, the rest packs down; ice glaze between.
  float cover = sat(snowV * (1.12 - .70 * track * (1. - .5 * uWeather.y)) + (macro - .5) * .55 * snowV);
  cover = smoothstep(.42, .62, cover + (.5 - A.a) * .25);
  if (snowV > .01) {
    vec4 SA = texture(uMatA, vec3(xz / 2.3, M_SNOW)), SB = texture(uMatB, vec3(xz / 2.3, M_SNOW));
    float glaze = smoothstep(.55, .72, texture(uMatA, vec3(xz / 11., M_ICE)).a * .2 + macro * .75) *
                  (1. - cover) * snowV;
    c = mix(c, c * .6 + vec3(.03, .045, .055), glaze);
    r = mix(r, .07, glaze);
    n *= 1. - .8 * glaze;
    c = mix(c, SA.rgb * mix(.80, .96, fine), cover);
    r = mix(r, SB.z, cover);
    n = mix(n, (SB.xy * 2. - 1.) * .8, cover);
    ao = mix(ao, 1., cover);
    sss = .4 * cover;
    float pr = sat(rut.press / .025) * cover;
    c *= 1. - .28 * pr;
    r = mix(r, .35, pr);
    n -= rut.grad * cover;
  }
  n *= mix(1., .3, sat(distance(vP, uCam.xyz) / 120.));
  if (al > hw) ao *= mix(1., .75, sat((al - hw) / .7));
  Surface o = surf0();
  o.albedo = c;
  o.N = blendN(N, n * .8);
  o.rough = clamp(r, .025, 1.);
  o.ao = ao;
  o.sss = sss;
  emit(o, vP);
}
#endif
