// Procedural trees, shrubs, boulders and grass; no external art is used.
#include "vegetation.h"
namespace cr {
namespace {
struct TV {
  float p[3];
  int8_t n[4];
  uint8_t t[4];
};  // uv, layer, sway
struct Builder {
  std::vector<TV> v;
  std::vector<uint32_t> i;
  uint32_t vert(vec3 p, vec3 n, float u, float w, int layer, float sway) {
    n = normalize(n);
    auto s = [](float f) { return int8_t(clampf(f, -1, 1) * 127); };
    auto b = [](float f) { return uint8_t(sat(f) * 255); };
    v.push_back({{p.x, p.y, p.z}, {s(n.x), s(n.y), s(n.z), 0}, {b(u), b(w), uint8_t(layer), b(sway)}});
    return uint32_t(v.size() - 1);
  }
  void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    for (uint32_t k : {a, b, c, a, c, d}) i.push_back(k);
  }
  void trunk(vec3 a, vec3 b, float ra, float rb, int sides, float sa, float sb) {
    vec3 d = normalize(b - a), x = normalize(cross(d, std::fabs(d.y) > .9f ? vec3{1, 0, 0} : vec3{0, 1, 0})),
         z = cross(d, x);
    uint32_t s0 = uint32_t(v.size());
    for (int k = 0; k <= sides; k++) {
      float t = k * 2 * kPi / sides;
      vec3 n = x * std::cos(t) + z * std::sin(t);
      vert(a + n * ra, n, 0, 0, 255, sa);
      vert(b + n * rb, n, 0, 0, 255, sb);
    }
    for (int k = 0; k < sides; k++) quad(s0 + k * 2, s0 + k * 2 + 1, s0 + k * 2 + 3, s0 + k * 2 + 2);
  }
  /// Bent foliage card from `a` along `dir`, drooping by `droop`, half width w.
  void card(vec3 a, vec3 dir, vec3 side, float len, float w, float droop, int layer, int seg, vec3 centre,
            float sway0) {
    uint32_t s0 = uint32_t(v.size());
    for (int k = 0; k <= seg; k++) {
      float t = float(k) / seg;
      vec3 c = a + dir * (len * t) + vec3{0, -droop * t * t * len, 0};
      for (int e = -1; e <= 1; e += 2) {
        vec3 p = c + side * (w * e);
        vec3 n = normalize(p - centre) + vec3{0, .55f, 0};
        vert(p, n, t, e * .5f + .5f, layer, sway0 + .25f * t);
      }
    }
    for (int k = 0; k < seg; k++) quad(s0 + k * 2, s0 + k * 2 + 2, s0 + k * 2 + 3, s0 + k * 2 + 1);
  }
  Mesh mesh() const {
    return makeMesh(
        v.data(), v.size() * sizeof(TV), sizeof(TV),
        {{0, 3, GL_FLOAT, false, 0}, {1, 4, GL_BYTE, true, 12}, {2, 4, GL_UNSIGNED_BYTE, true, 16}}, i);
  }
};
Builder spruce(int lod) {
  Builder b;
  Rng r(7);
  const float H = 14;
  b.trunk({0, -.3f, 0}, {0, H * .55f, 0}, .24f, .13f, lod ? 5 : 9, 0, .3f);
  b.trunk({0, H * .55f, 0}, {0, H - .3f, 0}, .13f, .02f, lod ? 4 : 7, .3f, .8f);
  int whorls = lod ? 13 : 24;
  for (int w = 0; w < whorls; w++) {
    float t = float(w) / (whorls - 1), y = mixf(.9f, H - .55f, std::pow(t, .92f)),
          R = 2.95f * std::pow(1 - t * .955f, .82f);
    int n = (lod ? 5 : 7) - int(t * 2.4f);
    float off = r.f() * 6.28f;
    for (int k = 0; k < n; k++) {
      float a = off + (k + r.range(-.3f, .3f)) * 6.2832f / n, l = R * r.range(.78f, 1.08f),
            tilt = mixf(-.10f, .45f, t * t);
      vec3 d = normalize(vec3{std::sin(a), tilt, std::cos(a)}), s = normalize(cross(d, {0, 1, 0})),
           u = cross(s, d), at{0, y + r.range(-.15f, .15f), 0}, c{0, y - .5f, 0};
      float wd = l * (lod ? .46f : .40f) + .12f;
      b.card(at, d, s, l, wd, .24f, 0, lod ? 1 : 2, c, t * .8f);
      if (!lod || k % 2 == 0)
        b.card(at, d, normalize(s * .45f + u * .9f), l * .92f, wd * .7f, .24f, 0, 1, c, t * .8f);
    }
  }
  b.card({0, H - 1.5f, 0}, {0, 1, 0}, {1, 0, 0}, 1.6f, .32f, 0, 0, 1, {0, H - 2, 0}, .8f);
  b.card({0, H - 1.5f, 0}, {0, 1, 0}, {0, 0, 1}, 1.6f, .32f, 0, 0, 1, {0, H - 2, 0}, .8f);
  return b;
}
Builder pine(int lod) {
  Builder b;
  Rng r(21);
  const float H = 15;
  vec3 bend{.35f, 0, -.2f};
  b.trunk({0, -.3f, 0}, vec3{0, 7.5f, 0} + bend * .4f, .25f, .18f, lod ? 5 : 9, 0, .3f);
  b.trunk(vec3{0, 7.5f, 0} + bend * .4f, vec3{0, H - 1, 0} + bend, .18f, .04f, lod ? 4 : 7, .3f, .75f);
  int br = lod ? 15 : 27;
  for (int k = 0; k < br; k++) {
    float t = (k + r.f()) / br, y = mixf(6.4f, H - .6f, t), a = k * 2.4f + r.range(-.4f, .4f),
          l = mixf(3.0f, 1.1f, t * t) * r.range(.65f, 1.05f);
    vec3 d = normalize(vec3{std::sin(a), mixf(.05f, .8f, t), std::cos(a)}),
         o = vec3{0, y, 0} + bend * (y / H), e = o + d * l;
    if (!lod) b.trunk(o, e, .045f, .015f, 3, t * .5f, .6f);
    int cl = lod ? 3 : 5;
    for (int c = 0; c < cl; c++) {
      float q = r.f() * 6.28f;
      vec3 p = o + d * (l * mixf(.45f, 1.f, float(c) / cl)),
           dd = normalize(vec3{std::sin(q), r.range(.05f, .7f), std::cos(q)}),
           s = normalize(cross(dd, vec3{r.range(-.4f, .4f), 1, r.range(-.4f, .4f)}));
      float sz = lod ? 1.65f : 1.25f;
      b.card(p - dd * (sz * .35f), dd, s, sz, sz * .5f, .1f, 1, 1, o + vec3{0, -.6f, 0}, .5f + t * .3f);
    }
  }
  return b;
}
Builder birch(int lod) {
  Builder b;
  Rng r(33);
  const float H = 11;
  b.trunk({0, -.3f, 0}, {.15f, 5, .1f}, .13f, .09f, lod ? 5 : 8, 0, .3f);
  b.trunk({.15f, 5, .1f}, {.1f, H - .7f, -.1f}, .09f, .02f, lod ? 4 : 6, .3f, .8f);
  int br = lod ? 13 : 24;
  for (int k = 0; k < br; k++) {
    float t = (k + r.f()) / br, y = mixf(2.6f, H - 1.2f, t), a = k * 2.4f + r.range(-.4f, .4f),
          l = 2.7f * std::sin(mixf(.55f, 2.95f, t)) * r.range(.7f, 1.1f) + .35f;
    vec3 d = normalize(vec3{std::sin(a), mixf(.5f, 1.2f, t), std::cos(a)}), o{.12f, y, 0}, e = o + d * l;
    if (!lod) b.trunk(o, e, .035f, .01f, 3, t * .5f, .65f);
    int cl = lod ? 4 : 7;
    for (int c = 0; c < cl; c++) {
      float q = r.f() * 6.28f;
      vec3 p = o + d * (l * mixf(.35f, 1.05f, float(c) / cl)),
           dd = normalize(vec3{std::sin(q), r.range(-.75f, .3f), std::cos(q)}),
           s = normalize(cross(dd, vec3{r.range(-.6f, .6f), 1, r.range(-.6f, .6f)}));
      float sz = (lod ? 1.7f : 1.2f) * r.range(.8f, 1.2f);
      b.card(p - dd * (sz * .3f), dd, s, sz, sz * .5f, .2f, 2, 1, {0, y - .8f, 0}, .55f + .3f * t);
    }
  }
  return b;
}
Builder bush(int lod) {
  Builder b;
  Rng r(55);
  int n = lod ? 9 : 22;
  for (int k = 0; k < n; k++) {
    float a = k * 2.4f, el = r.range(.15f, 1.3f);
    vec3 d{std::sin(a) * std::cos(el), std::sin(el), std::cos(a) * std::cos(el)},
        s = normalize(cross(d, vec3{r.range(-.5f, .5f), 1, r.range(-.5f, .5f)}));
    float sz = r.range(.65f, 1.05f);
    b.card(d * .06f, d, s, sz, sz * .5f, .15f, 3, 1, {0, -.2f, 0}, .5f);
  }
  return b;
}
struct PV {
  float p[3];
  int8_t n[4];
  uint8_t m[4];
};
Mesh boulder(int seed, int sub) {
  std::vector<vec3> p;
  std::vector<uint32_t> ix;
  float t = 1.618034f;
  for (vec3 q : {vec3{-1, t, 0},
                 {1, t, 0},
                 {-1, -t, 0},
                 {1, -t, 0},
                 {0, -1, t},
                 {0, 1, t},
                 {0, -1, -t},
                 {0, 1, -t},
                 {t, 0, -1},
                 {t, 0, 1},
                 {-t, 0, -1},
                 {-t, 0, 1}})
    p.push_back(normalize(q));
  ix = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4,  11, 10, 2,  10, 7, 6, 7, 1, 8,
        3, 9,  4, 3, 4, 2, 3, 2, 6, 3, 6, 8,  3, 8,  9,  4, 9, 5, 2, 4,  11, 6,  2,  10, 8,  6, 7, 9, 8, 1};
  for (int s = 0; s < sub; s++) {
    std::vector<uint32_t> o;
    std::unordered_map<uint64_t, uint32_t> mid;
    auto m = [&](uint32_t a, uint32_t b) {
      uint64_t k = (uint64_t(std::min(a, b)) << 32) | std::max(a, b);
      auto it = mid.find(k);
      if (it != mid.end()) return it->second;
      p.push_back(normalize(p[a] + p[b]));
      return mid[k] = uint32_t(p.size() - 1);
    };
    for (size_t k = 0; k < ix.size(); k += 3) {
      uint32_t a = ix[k], b = ix[k + 1], c = ix[k + 2], x = m(a, b), y = m(b, c), z = m(c, a);
      for (uint32_t q : {a, x, z, b, y, x, c, z, y, x, y, z}) o.push_back(q);
    }
    ix.swap(o);
  }
  Rng r(seed);
  vec3 pl[9];
  float pd[9];
  for (int k = 0; k < 9; k++) {
    pl[k] = normalize(vec3{r.range(-1, 1), r.range(-.6f, 1), r.range(-1, 1)});
    pd[k] = r.range(.62f, .92f);
  }
  std::vector<vec3> n(p.size());
  for (auto& q : p) {
    for (int k = 0; k < 9; k++) {
      float e = dot(q, pl[k]) - pd[k];
      if (e > 0) q -= pl[k] * (e * .92f);
    }
    float f = fbm(q.x * 2.1f + seed, q.z * 2.1f + q.y * 1.7f, 4, seed);
    q = q * (1 + .16f * f);
    q.y *= .74f;
  }
  for (size_t k = 0; k < ix.size(); k += 3) {
    vec3 c = cross(p[ix[k + 1]] - p[ix[k]], p[ix[k + 2]] - p[ix[k]]);
    for (int e = 0; e < 3; e++) n[ix[k + e]] += c;
  }
  std::vector<PV> v;
  for (size_t k = 0; k < p.size(); k++) {
    vec3 a = normalize(n[k]);
    v.push_back({{p[k].x, p[k].y, p[k].z},
                 {int8_t(a.x * 127), int8_t(a.y * 127), int8_t(a.z * 127), 0},
                 {4, 128, 0, 0}});
  }
  return makeMesh(v.data(), v.size() * sizeof(PV), sizeof(PV),
                  {{0, 3, GL_FLOAT, false, 0}, {1, 4, GL_BYTE, true, 12}, {2, 4, GL_UNSIGNED_BYTE, true, 16}},
                  ix);
}
/// Software splatter for foliage card textures.
struct Canvas {
  static constexpr int S = 512;
  std::vector<float> c = std::vector<float>(S * S * 4, 0.f);
  void line(vec2 a, vec2 b, float w0, float w1, vec3 col) {
    vec2 d = b - a;
    float l2 = std::max(1e-8f, dot(d, d)), pad = std::max(w0, w1) + 1.5f / S;
    int x0 = std::max(0, int((std::min(a.x, b.x) - pad) * S)),
        x1 = std::min(S - 1, int((std::max(a.x, b.x) + pad) * S)),
        y0 = std::max(0, int((std::min(a.y, b.y) - pad) * S)),
        y1 = std::min(S - 1, int((std::max(a.y, b.y) + pad) * S));
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        vec2 p{(x + .5f) / S, (y + .5f) / S};
        float t = sat(dot(p - a, d) / l2), w = mixf(w0, w1, t), r = length(p - a - d * t),
              k = sat((w - r) * S + .5f);
        if (k <= 0) continue;
        float* q = &c[(y * S + x) * 4];
        float sh = .72f + .28f * (1 - r / std::max(w, 1e-5f));
        q[0] = mixf(q[0], col.x * sh, k);
        q[1] = mixf(q[1], col.y * sh, k);
        q[2] = mixf(q[2], col.z * sh, k);
        q[3] = std::max(q[3], k);
      }
  }
  void leaf(vec2 p, float a, float l, vec3 col) {
    vec2 d{std::cos(a), std::sin(a)};
    vec2 m = p + d * (l * .5f);
    line(p, m, l * .06f, l * .30f, col);
    line(m, p + d * l, l * .30f, l * .02f, col);
    line(p, p + d * (l * .9f), l * .02f, l * .01f, col * 1.35f);
  }
  void upload(int layer) {  // bleed colour into empty texels so mips do not darken edges
    vec3 avg;
    float n = 0;
    for (int i = 0; i < S * S; i++)
      if (c[i * 4 + 3] > .5f) {
        avg += vec3{c[i * 4], c[i * 4 + 1], c[i * 4 + 2]};
        n++;
      }
    avg = avg * (1 / std::max(1.f, n));
    std::vector<uint8_t> o(S * S * 4);
    auto g = [](float f) { return uint8_t(sat(std::pow(std::max(f, 0.f), 1 / 2.2f)) * 255); };
    for (int i = 0; i < S * S; i++) {
      float a = c[i * 4 + 3];
      o[i * 4] = g(mixf(avg.x, c[i * 4], sat(a * 2)));
      o[i * 4 + 1] = g(mixf(avg.y, c[i * 4 + 1], sat(a * 2)));
      o[i * 4 + 2] = g(mixf(avg.z, c[i * 4 + 2], sat(a * 2)));
      o[i * 4 + 3] = uint8_t(a * 255);
    }
    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, S, S, 1, GL_RGBA, GL_UNSIGNED_BYTE, o.data());
  }
};
}  // namespace
void bindInstances(GLuint vbo, size_t off) {
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  for (int k = 0; k < 2; k++) {
    glEnableVertexAttribArray(4 + k);
    glVertexAttribPointer(4 + k, 4, GL_FLOAT, false, 32, (void*)(off + k * 16));
    glVertexAttribDivisor(4 + k, 1);
  }
}
void Vegetation::build() {
  for (int l = 0; l < 2; l++) {
    tree[0][l] = spruce(l).mesh();
    tree[1][l] = pine(l).mesh();
    tree[2][l] = birch(l).mesh();
    tree[3][l] = bush(l).mesh();
  }
  rock[0] = boulder(3, 4);
  rock[1] = boulder(3, 2);
  {
    Builder b;
    Rng r(9);
    for (int k = 0; k < 9; k++) {
      float a = k * 2.4f, d = .05f + .17f * r.f(), h = r.range(.55f, 1), ln = r.range(.1f, .38f),
            w = .011f + .008f * r.f();
      vec3 o{std::sin(a) * d, 0, std::cos(a) * d}, out = normalize(o), s{out.z, 0, -out.x};
      uint32_t s0 = uint32_t(b.v.size());
      for (int q = 0; q < 3; q++) {
        float t = q / 2.f;
        vec3 c = o + out * (ln * t * t) + vec3{0, h * t, 0};
        float ww = w * (1 - t * .55f);
        b.vert(c - s * ww, out + vec3{0, .4f, 0}, 0, 0, 0, 0);
        b.vert(c + s * ww, out + vec3{0, .4f, 0}, 0, 0, 0, 0);
      }
      uint32_t tip =
          b.vert(o + out * (ln * 1.35f) + vec3{0, h * 1.12f, 0}, out + vec3{0, .4f, 0}, 0, 0, 0, 0);
      b.quad(s0, s0 + 1, s0 + 3, s0 + 2);
      b.quad(s0 + 2, s0 + 3, s0 + 5, s0 + 4);
      for (uint32_t q : {s0 + 4, s0 + 5, tip}) b.i.push_back(q);
    }
    grass = b.mesh();
  }
  leaf =
      makeTex(GL_TEXTURE_2D_ARRAY, GL_SRGB8_ALPHA8, Canvas::S, Canvas::S, 4, 9, GL_LINEAR, GL_CLAMP_TO_EDGE);
  {
    Canvas c;
    Rng r(1);
    auto twig = [&](vec2 a, vec2 b, float nl) {
      c.line(a, b, .0045f, .002f, {.07f, .045f, .025f});
      vec2 d = b - a;
      float l = length(d);
      d = d * (1 / l);
      int n = int(l * 190);
      for (int k = 0; k < n; k++) {
        float t = float(k) / n;
        vec2 p = a + d * (l * t);
        for (int s = -1; s <= 1; s += 2) {
          float an = std::atan2(d.y, d.x) + s * r.range(.55f, 1.0f),
                q = nl * r.range(.7f, 1.1f) * (1 - t * .35f), g = r.range(.6f, 1.25f);
          c.line(p, p + vec2{std::cos(an), std::sin(an)} * q, .0030f, .0012f, vec3{.030f, .062f, .026f} * g);
        }
      }
    };
    for (int k = 0; k < 13; k++) {
      float t = .05f + .072f * k, l = .47f * std::pow(std::sin(kPi * mixf(.32f, .97f, t)), .8f);
      for (int s = -1; s <= 1; s += 2) {
        float a = s * r.range(.75f, 1.0f);
        twig({t, .5f}, {t + std::cos(a) * l * .8f, .5f + std::sin(a) * l}, .042f);
      }
    }
    twig({0, .5f}, {.985f, .5f}, .045f);
    c.upload(0);
  }
  {
    Canvas c;
    Rng r(2);
    for (int k = 0; k < 16; k++) {
      vec2 o{r.range(.18f, .82f), r.range(.18f, .82f)};
      c.line({.05f, .5f}, o, .006f, .003f, {.09f, .06f, .035f});
      for (int n = 0; n < 62; n++) {
        float a = r.f() * 6.28f, l = r.range(.09f, .17f), g = r.range(.6f, 1.3f);
        c.line(o, o + vec2{std::cos(a), std::sin(a)} * l, .0024f, .001f, vec3{.040f, .075f, .030f} * g);
      }
    }
    c.upload(1);
  }
  for (int q = 0; q < 2; q++) {
    Canvas c;
    Rng r(3 + q);
    for (int k = 0; k < 13; k++) {
      float a = r.range(-1.1f, 1.1f), l = r.range(.4f, .9f);
      vec2 e{.05f + std::cos(a) * l, .5f + std::sin(a) * l * .55f};
      c.line({.03f, .5f}, e, .005f, .002f, {.07f, .045f, .03f});
      for (int n = 0; n < (q ? 26 : 17); n++) {
        float t = r.range(.2f, 1);
        vec2 p{mixf(.03f, e.x, t), mixf(.5f, e.y, t)};
        float g = r.range(.65f, 1.35f);
        vec3 col = q ? vec3{.050f, .072f, .022f} : vec3{.085f, .120f, .028f};
        if (r.f() < .10f) col = {.19f, .15f, .03f};
        c.leaf(p, r.f() * 6.28f, q ? r.range(.03f, .055f) : r.range(.05f, .085f), col * g);
      }
    }
    c.upload(2 + q);
  }
  glBindTexture(GL_TEXTURE_2D_ARRAY, leaf);
  glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
  glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, 4);
}
void Vegetation::bakeImpostors(const Program& p) {
  const int C = 256, W = C * 8, H = C * 3;
  impA = makeTex(GL_TEXTURE_2D, GL_SRGB8_ALPHA8, W, H, 1, 6);
  impN = makeTex(GL_TEXTURE_2D, GL_RGBA8, W, H, 1, 6);
  GLuint dep = makeTex(GL_TEXTURE_2D, GL_DEPTH_COMPONENT24, W, H, 1, 1, GL_NEAREST),
         fb = makeFbo({impA, impN}, dep);
  glViewport(0, 0, W, H);
  // Clear to average foliage green so mip bleeding stays neutral.
  float a[4] = {.035f, .055f, .022f, 0}, n[4] = {.5f, .8f, .5f, 1}, one = 1;
  glDepthMask(1);
  glClearBufferfv(GL_COLOR, 0, a);
  glClearBufferfv(GL_COLOR, 1, n);
  glClearBufferfv(GL_DEPTH, 0, &one);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LESS);
  glDisable(GL_CULL_FACE);
  glDisable(GL_BLEND);
  p.use();
  bindTex(U_D, GL_TEXTURE_2D_ARRAY, leaf);
  for (int s = 0; s < 3; s++)
    for (int v = 0; v < 8; v++) {
      glViewport(v * C, s * C, C, C);
      float yaw = v * kPi / 4;
      vec3 d{std::sin(yaw), 0, std::cos(yaw)};
      vec2 z = kImpSize[s];
      p.m("uVP", ortho01(-z.x / 2, z.x / 2, 0, z.y, 0, 60) * lookAt(d * 30, -d, {0, 1, 0}));
      glBindVertexArray(tree[s][0].vao);
      glVertexAttrib4f(4, 0, 0, 0, 1);
      glVertexAttrib4f(5, 0, 0, .5f, float(s));
      glDrawElements(GL_TRIANGLES, tree[s][0].count, GL_UNSIGNED_INT, nullptr);
    }
  for (GLuint t : {impA, impN}) {
    glBindTexture(GL_TEXTURE_2D, t);
    glGenerateMipmap(GL_TEXTURE_2D);
  }
  glDeleteFramebuffers(1, &fb);
  glDeleteTextures(1, &dep);
}
}  // namespace cr
