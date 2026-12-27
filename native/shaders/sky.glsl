// Physically based single-scattering atmosphere + procedural cloud deck.
// Together they form the HDR sky dome that also feeds image-based lighting.
uniform sampler2D uSkyLut;
const float Rg = 6360e3, Rt = 6420e3;
const vec3 bR = vec3(5.8e-6, 13.5e-6, 33.1e-6), bO = vec3(.65e-6, 1.88e-6, .085e-6);
const float bM = 4.0e-6;
float hgPhase(float c, float g) {
  return (1. - g * g) / (4. * PI * pow(1. + g * g - 2. * g * c, 1.5));
}
vec2 skyUV(vec3 d) {
  float el = asin(clamp(d.y, -1., 1.));
  return vec2(atan(d.x, d.z) / (2. * PI) + .5, .5 + .5 * sign(el) * sqrt(abs(el) / (PI * .5)));
}
vec3 skyDir(vec2 uv) {
  float a = (uv.x - .5) * 2. * PI, v = uv.y * 2. - 1., el = sign(v) * v * v * PI * .5;
  return vec3(sin(a) * cos(el), sin(el), cos(a) * cos(el));
}
float raySphere(vec3 o, vec3 d, float r) {
  float b = dot(o, d), c = dot(o, o) - r * r, h = b * b - c;
  return h < 0. ? -1. : -b + sqrt(h);
}
vec3 dens(float h) {
  return vec3(exp(-h / 8000.), exp(-h / 1200.), max(0., 1. - abs(h - 25000.) / 15000.));
}
vec3 atmosphere(vec3 dir, vec3 sun, vec3 E0) {
  vec3 o = vec3(0, Rg + 300., 0);
  dir.y = max(dir.y, -.02);
  dir = normalize(dir);
  float L = raySphere(o, dir, Rt), t = 0.;
  vec3 od = vec3(0), sR = vec3(0), sM = vec3(0);
  const int N = 28;
  for (int i = 0; i < N; i++) {
    float a = float(i) / float(N), b = float(i + 1) / float(N), t0 = L * a * a, t1 = L * b * b, dt = t1 - t0;
    vec3 p = o + dir * (t0 + dt * .5);
    float h = length(p) - Rg;
    vec3 d = dens(h) * dt;
    od += d;
    float Ls = raySphere(p, sun, Rt);
    vec3 os = vec3(0);
    bool hit = false;
    for (int j = 0; j < 6; j++) {
      float x = (float(j) + .5) / 6.;
      vec3 q = p + sun * Ls * x * x;
      float hh = length(q) - Rg;
      if (hh < -2000.) hit = true;
      os += dens(max(hh, 0.)) * Ls * 2. * x / 6.;
    }
    if (hit) continue;
    vec3 T = exp(-(bR * (od.x + os.x) + bM * 1.1 * (od.y + os.y) + bO * (od.z + os.z)));
    sR += d.x * T;
    sM += d.y * T;
  }
  float c = dot(dir, sun);
  vec3 s = E0 * (sR * bR * 3. / (16. * PI) * (1. + c * c) + sM * bM * hgPhase(c, .76));
  return s + E0 * sR * bR * .035;  // crude multiple scattering lift
}
vec3 skyBase(vec3 d) {
  return textureLod(uSkyLut, skyUV(d), 0.).rgb;
}
// The cloud threshold amplifies texel steps, so the base octave is sampled with
// a 4-tap cubic B-spline from a pre-blurred mip.
float cubicA(vec2 u, float l, float lod) {
  lod = max(lod, 2.);
  float s = exp2(10. - floor(lod));
  lod = floor(lod);
  vec2 p = u * s - .5, f = fract(p), i = p - f, f2 = f * f, f3 = f2 * f;
  vec2 w0 = (1. - 3. * f + 3. * f2 - f3) / 6., w1 = (4. - 6. * f2 + 3. * f3) / 6., w3 = f3 / 6.,
       w2 = 1. - w0 - w1 - w3, a = w0 + w1, b = w2 + w3;
  vec2 t0 = (i - .5 + w1 / a) / s, t1 = (i + 1.5 + w3 / b) / s;
  return (textureLod(uMatA, vec3(t0, l), lod).a * a.x + textureLod(uMatA, vec3(t1.x, t0.y, l), lod).a * b.x) *
             a.y +
         (textureLod(uMatA, vec3(t0.x, t1.y, l), lod).a * a.x + textureLod(uMatA, vec3(t1, l), lod).a * b.x) *
             b.y;
}
// Explicit LODs: implicit derivatives are undefined inside the march.
float cloudField(vec2 p, float h) {
  float lod = max(0., log2(length(p) * .00016));
  vec2 q = p / 9000. + vec2(uCam.w * .0006, uCam.w * .00025);
  float n = cubicA(q, 3., lod) * .62 + cubicA(q.yx * 3.3 + .3, 3., lod + 1.7) * .26 +
            textureLod(uMatA, vec3(q * 11.7 + .7, 1.), lod + 3.5).a * .12,
        cov = mix(.68, .33, uWind.z);
  return sat((n - cov - h * h * .10) * 8.);
}
/// Short ray march through a slab; returns premultiplied colour + transmittance.
vec4 clouds(vec3 d, int steps, float jitter, vec3 amb) {
  if (d.y < .015 || uWind.z < .02) return vec4(0, 0, 0, 1);
  float t0 = 1500. / (d.y + .04), t1 = 1580. / (d.y + .04), T = 1.;
  vec3 C = vec3(0), sun = uSunCol.rgb;
  float c = dot(d, uSunDir.xyz), ph = mix(hgPhase(c, .65), hgPhase(c, -.2), .35) + .06;
  for (int i = 0; i < steps; i++) {
    float h = (float(i) + jitter) / float(steps);
    vec3 p = d * mix(t0, t1, h);
    float dn = cloudField(p.xz, h);
    if (dn <= 0.) continue;
    float od = 0.;
    for (int j = 1; j <= 2; j++)
      od += cloudField(p.xz + uSunDir.xz * float(j) * 260., min(1., h + uSunDir.y * float(j) * .3));
    float L = exp(-od * 1.6) + .22 * exp(-od * .4), a = 1. - exp(-dn * 6.5 / float(steps));
    C += T * a * (sun * L * ph * 2.6 * (1. - exp(-dn * 5.)) + amb * mix(.55, 1.1, h));
    T *= 1. - a;
    if (T < .02) break;
  }
  float f = smoothstep(.015, .16, d.y);
  return vec4(C * f, mix(1., T, f));
}
vec3 skyColor(vec3 d, int steps, float jitter) {
  vec3 b = skyBase(d), amb = skyBase(normalize(vec3(d.x, .55, d.z))) * 1.3 + skyBase(vec3(0, 1, 0));
  float storm = uWind.w;
  b = mix(b, vec3(lum(amb)) * vec3(.42, .45, .50), storm * .85);
  float night = 1. - uSunCol.w;
  if (night > .5 && d.y > 0.) {
    vec2 g = d.xz / (1. + d.y) * 260., id = floor(g);
    float s = hash12(id);
    b += step(.9965, s) * smoothstep(.45, .1, length(fract(g) - .5)) * .035 * night * d.y *
         (.6 + .4 * sin(uCam.w * 3. + s * 900.));
  }
  float c = dot(d, uSunDir.xyz);
  b += uSunCol.rgb * smoothstep(.99996, .99999, c) * 260. * (1. - storm);
  vec4 cl = clouds(d, steps, jitter, amb * .8);
  vec3 r = b * cl.a + cl.rgb * mix(1., .75, storm);
  return d.y < 0. ? mix(r, vec3(lum(r)) * vec3(.55, .52, .45), sat(-d.y * 6.)) : r;
}
