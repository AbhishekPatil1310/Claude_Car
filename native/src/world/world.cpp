#include "world.h"
namespace cr {
static constexpr float kCell = 32.f;

float World::rawHeight(float x, float z) const {
  float wx = x + 90 * gnoise(x / 700, z / 700, 11), wz = z + 90 * gnoise(x / 700, z / 700, 12);
  float mtn = smooth(-450, -2100, z + 260 * gnoise(x / 900, z / 900, 5));
  float sand = smooth(650, 1300, (x + z) * .7f + 200 * gnoise(x / 600, z / 600, 6)) * (1 - mtn);
  float hills = 17 + 26 * fbm(wx / 900, wz / 900, 3, 20) + 7 * fbm(wx / 210, wz / 210, 3, 24);
  float dn = 1 - std::fabs(gnoise(wx / 170, wz / 260, 30));
  dn = dn * dn;
  float dunes = 14 + 13 * dn + 9 * fbm(x / 500, z / 500, 2, 31);
  float h = mixf(hills, dunes, sand);
  if (mtn > 0) {
    float rd = ridged(wx / 1500, wz / 1500, 6, 40);
    h += mtn * (70 + 620 * rd * rd * smooth(0, .75f, mtn) + 55 * fbm(wx / 260, wz / 260, 4, 47));
  }
  h += fbm(x / 34, z / 34, 3, 60) * mixf(1.1f, .25f, sand);
  // Distant rim of peaks closes the horizon in every direction.
  float rim = smooth(3200, 6500, std::sqrt(x * x + (z + 500) * (z + 500)));
  if (rim > 0) h += rim * 900 * ridged(x / 2600, z / 2600, 5, 70);
  float ld = length(vec2{x, z} - kLake) / 400 + .16f * fbm(x / 230, z / 230, 3, 80);
  h = mixf(-11, std::max(h, 1.6f), smooth(.80f, 1.42f, ld));
  float id = length(vec2{x, z} - kIceLake) / 390 + .12f * fbm(x / 200, z / 200, 3, 90);
  h = mixf(kIceLevel, h, smooth(1.0f, 3.4f, id));
  return h;
}
static float iceMask(float x, float z) {
  float id = length(vec2{x, z} - kIceLake) / 390 + .12f * fbm(x / 200, z / 200, 3, 90);
  return smooth(1.03f, .99f, id);
}

static vec2 catmull(vec2 a, vec2 b, vec2 c, vec2 d, float t) {
  float t2 = t * t, t3 = t2 * t;
  return (b * 2.f + (c - a) * t + (a * 2.f - b * 5.f + c * 4.f - d) * t2 + (b * 3.f - a - c * 3.f + d) * t3) *
         .5f;
}

void World::addRoad(RoadType type, float hw, bool closed, std::vector<vec2> c) {
  Road r;
  r.type = type;
  r.halfWidth = hw;
  r.closed = closed;
  int n = int(c.size()), segs = closed ? n : n - 1;
  auto at = [&](int i) {
    return closed ? c[(i + n) % n] : (i < 0 ? c[0] * 2.f - c[1] : i >= n ? c[n - 1] * 2.f - c[n - 2] : c[i]);
  };
  // Dense evaluation, then uniform 2 m arc-length resampling.
  std::vector<vec2> dense;
  for (int i = 0; i < segs; i++)
    for (int k = 0; k < 200; k++) dense.push_back(catmull(at(i - 1), at(i), at(i + 1), at(i + 2), k / 200.f));
  dense.push_back(closed ? dense[0] : c[n - 1]);
  float total = 0;
  for (size_t i = 1; i < dense.size(); i++) total += length(dense[i] - dense[i - 1]);
  int count = std::max(8, int(total / 2.f));
  float step = total / count, acc = 0, want = 0;
  for (size_t i = 1; i < dense.size() && int(r.pts.size()) < count + (closed ? 0 : 1); i++) {
    float l = length(dense[i] - dense[i - 1]);
    while (want <= acc + l && int(r.pts.size()) < count + (closed ? 0 : 1)) {
      vec2 p = dense[i - 1] + (dense[i] - dense[i - 1]) * (l > 0 ? (want - acc) / l : 0);
      r.pts.push_back({{p.x, 0, p.y}, {}, want, 0, false, false, false});
      want += step;
    }
    acc += l;
  }
  r.length = total;
  int m = int(r.pts.size());
  auto idx = [&](int i) { return closed ? (i % m + m) % m : std::clamp(i, 0, m - 1); };
  for (int i = 0; i < m; i++) {
    vec3 d = r.pts[idx(i + 1)].p - r.pts[idx(i - 1)].p;
    float l = std::sqrt(d.x * d.x + d.z * d.z);
    r.pts[i].t = {d.x / l, d.z / l};
  }
  // Longitudinal profile: smoothed terrain with a grade limit.
  std::vector<float> h(m), g(m);
  float minH = kWaterLevel + (type == RoadType::Trail ? 1.0f : 1.9f);
  for (int i = 0; i < m; i++) h[i] = std::max(minH, rawHeight(r.pts[i].p.x, r.pts[i].p.z));
  int win = type == RoadType::Trail ? 6 : 16;
  float grade = (type == RoadType::Highway ? .06f : type == RoadType::Mountain ? .115f : .16f) * step;
  auto blur = [&](int w, int it) {
    for (int k = 0; k < it; k++) {
      for (int i = 0; i < m; i++) {
        float s = 0;
        for (int j = -w; j <= w; j++) s += h[idx(i + j)];
        g[i] = s / (2 * w + 1);
      }
      h.swap(g);
    }
  };
  blur(win, 3);
  // Open ends are pinned to the road they join; the grade envelope from both
  // pins guarantees the climb between them stays drivable.
  float pin[2] = {h[0], h[m - 1]};
  if (!closed)
    for (int e = 0; e < 2; e++) {
      int i = e ? m - 1 : 0;
      RoadHit j = road(r.pts[i].p.x, r.pts[i].p.z);
      if (j.road >= 0 && j.dist < 30) pin[e] = j.height;
    }
  for (int it = 0; it < 6; it++) {
    if (!closed) {
      h[0] = pin[0];
      h[m - 1] = pin[1];
    }
    for (int i = 1; i < m * (closed ? 2 : 1); i++) {
      int a = idx(i - 1), b = idx(i);
      h[b] = clampf(h[b], h[a] - grade, h[a] + grade);
    }
    if (!closed) h[m - 1] = pin[1];
    for (int i = m * (closed ? 2 : 1) - 2; i >= 0; i--) {
      int a = idx(i + 1), b = idx(i);
      h[b] = clampf(h[b], h[a] - grade, h[a] + grade);
    }
    blur(5, 1);
  }
  if (!closed) {
    for (int i = 0; i < m; i++)
      h[i] = clampf(h[i], std::max(pin[0] - grade * i, pin[1] - grade * (m - 1 - i)),
                    std::min(pin[0] + grade * i, pin[1] + grade * (m - 1 - i)));
    // Inside the junction, follow the surface of the road being joined.
    for (int e = 0; e < 2; e++)
      for (int k = 0; k < std::min(m / 3, 24); k++) {
        int i = e ? m - 1 - k : k;
        RoadHit q = road(r.pts[i].p.x, r.pts[i].p.z);
        if (q.road >= 0) h[i] = mixf(h[i], q.softHeight - .03f, smooth(22, 7, q.dist));
      }
    blur(2, 1);
    // Leave the junction at a drivable grade: clamp outward from its edge.
    for (int e = 0; e < 2; e++)
      for (int k = 5; k < m - 5; k++) {
        int i = e ? m - 1 - k : k, q = e ? i + 1 : i - 1;
        float c = clampf(h[i], h[q] - grade, h[q] + grade);
        if (k > 24 && c == h[i]) break;
        h[i] = c;
      }
  }
  for (int i = 0; i < m; i++) {
    r.pts[i].p.y = std::max(minH, h[i]);
    vec2 a = r.pts[idx(i - 4)].t, b = r.pts[idx(i + 4)].t;
    float curv = (a.x * b.y - a.y * b.x) / (8 * step);
    // Curvature > 0 turns toward -X-left (to the right); bank tilts into the turn.
    r.pts[i].bank = type == RoadType::Trail ? 0 : clampf(curv * 2.2f, -.055f, .055f);
  }
  for (int k = 0; k < 3; k++)
    for (int i = 0; i < m; i++)
      r.pts[i].bank = (r.pts[idx(i - 3)].bank + r.pts[i].bank + r.pts[idx(i + 3)].bank) / 3;
  int id = int(roads_.size());
  for (int i = 0; i < m; i++)
    grid_[key(int(std::floor(r.pts[i].p.x / kCell)), int(std::floor(r.pts[i].p.z / kCell)))].push_back(
        {uint16_t(id), uint16_t(i)});
  roads_.push_back(std::move(r));
}

void World::finishRoads() {
  const vec2 tunnels[2] = {{-1290, 270}, {1330, -640}};
  for (size_t ri = 0; ri < roads_.size(); ri++) {
    Road& r = roads_[ri];
    if (r.type == RoadType::Trail) continue;
    int m = int(r.pts.size());
    for (int i = 0; i < m; i++) {
      RoadSample& p = r.pts[i];
      for (auto& t : tunnels)
        if (length(vec2{p.p.x, p.p.z} - t) < 125) p.tunnel = true;
      vec2 left{p.t.y, -p.t.x};
      for (int side = 0; side < 2; side++) {
        float s = side ? -1.f : 1.f;
        bool drop = false, clear = true;
        for (float d : {9.f, 15.f, 21.f}) {
          vec2 q = vec2{p.p.x, p.p.z} + left * (s * (r.halfWidth + d));
          if (rawHeight(q.x, q.y) < p.p.y - (2.f + d * .12f)) drop = true;
        }
        vec2 q = vec2{p.p.x, p.p.z} + left * (s * (r.halfWidth + 1));
        for (size_t o = 0; o < roads_.size() && clear; o++)
          if (o != ri)
            for (size_t k = 0; k < roads_[o].pts.size(); k += 3)
              if (length(vec2{roads_[o].pts[k].p.x, roads_[o].pts[k].p.z} - q) < roads_[o].halfWidth + 9) {
                clear = false;
                break;
              }
        (side ? p.railR : p.railL) = drop && clear && !p.tunnel;
      }
    }
    // Remove isolated posts: a run must be at least 24 m.
    for (int side = 0; side < 2; side++) {
      auto f = [&](int i) -> bool& { return side ? r.pts[i].railR : r.pts[i].railL; };
      for (int i = 0; i < m;) {
        int j = i;
        while (j < m && f(j) == f(i)) j++;
        if (f(i) && j - i < 12)
          for (int k = i; k < j; k++) f(k) = false;
        i = j;
      }
    }
  }
}

World::World() {
  addRoad(RoadType::Highway, 5.6f, true,
          {{0, 0},
           {350, -60},
           {700, 40},
           {1050, 200},
           {1340, 520},
           {1300, 900},
           {950, 1150},
           {500, 1210},
           {50, 1090},
           {-300, 1010},
           {-640, 1110},
           {-1130, 960},
           {-1330, 520},
           {-1210, 60},
           {-820, -150},
           {-400, -90}});
  addRoad(RoadType::Mountain, 3.9f, false,
          {{352, -60},    {410, -190},  {330, -420},   {480, -560},   {620, -640},   {640, -740},
           {520, -800},   {300, -800},  {215, -860},   {290, -925},   {520, -930},   {625, -985},
           {560, -1055},  {320, -1060}, {225, -1125},  {300, -1195},  {540, -1200},  {640, -1270},
           {560, -1370},  {380, -1480}, {420, -1680},  {330, -1880},  {170, -2150},  {190, -2500},
           {430, -2850},  {850, -2930}, {1230, -2690}, {1310, -2280}, {1210, -1880}, {1330, -1500},
           {1230, -1150}, {1340, -800}, {1320, -480},  {1180, -180},  {1130, 60},    {1052, 201}});
  addRoad(RoadType::Trail, 2.6f, false,
          {{-400, -90},
           {-430, -260},
           {-620, -420},
           {-640, -640},
           {-460, -800},
           {-230, -740},
           {-140, -560},
           {-210, -380},
           {-90, -220},
           {0, 0}});
  addRoad(RoadType::Trail, 2.8f, false,
          {{950, 1150}, {1130, 1330}, {1480, 1340}, {1760, 1050}, {1700, 700}, {1520, 560}, {1338, 516}});
  addRoad(
      RoadType::Trail, 2.8f, false,
      {{190, -2500}, {250, -2440}, {290, -2340}, {390, -2300}, {500, -2330}});  // ramp onto the frozen lake
  finishRoads();
}

RoadHit World::road(float x, float z) const {
  RoadHit out;
  int cx = int(std::floor(x / kCell)), cz = int(std::floor(z / kCell));
  float sw = 0, sh = 0;
  float best = 1e18f;
  int br = -1, bi = 0;
  for (int a = -1; a <= 1; a++)
    for (int b = -1; b <= 1; b++) {
      auto it = grid_.find(key(cx + a, cz + b));
      if (it == grid_.end()) continue;
      for (Ref r : it->second) {
        const Road& rd = roads_[r.road];
        const RoadSample& p = rd.pts[r.seg];
        float dx = x - p.p.x, dz = z - p.p.z, d2 = dx * dx + dz * dz;
        float lat = clampf(dx * p.t.y - dz * p.t.x, -rd.halfWidth - 1, rd.halfWidth + 1);
        float w = 1.f / (d2 + .6f);
        w *= w;
        sw += w;
        sh += w * (p.p.y + lat * p.bank);
        if (d2 < best) {
          best = d2;
          br = r.road;
          bi = r.seg;
        }
        if (rd.type == RoadType::Trail && d2 < out.trailDist) {
          out.trailDist = d2;
          out.trailHalf = rd.halfWidth;
        }
      }
    }
  if (br < 0) return out;
  out.trailDist = out.trailDist < 1e8f ? std::sqrt(out.trailDist) : 1e9f;
  const Road& rd = roads_[br];
  int m = int(rd.pts.size());
  const RoadSample* p = &rd.pts[bi];
  float along = (x - p->p.x) * p->t.x + (z - p->p.z) * p->t.y;
  int bj = along >= 0 ? bi + 1 : bi - 1;
  if (rd.closed)
    bj = (bj + m) % m;
  else
    bj = std::clamp(bj, 0, m - 1);
  const RoadSample* q = &rd.pts[bj];
  float t =
      bj == bi ? 0 : sat(std::fabs(along) / std::max(.01f, length(vec2{q->p.x - p->p.x, q->p.z - p->p.z})));
  vec2 c{mixf(p->p.x, q->p.x, t), mixf(p->p.z, q->p.z, t)},
      tg{mixf(p->t.x, q->t.x, t), mixf(p->t.y, q->t.y, t)};
  float tl = length(tg);
  tg = tg * (1 / tl);
  out.road = br;
  out.seg = bi;
  out.tangent = tg;
  out.lateral = (x - c.x) * tg.y - (z - c.y) * tg.x;
  out.dist = length(vec2{x, z} - c);
  out.s = p->s + along;
  out.tunnel = p->tunnel;
  float lat = clampf(out.lateral, -rd.halfWidth - 1, rd.halfWidth + 1);
  out.height = mixf(p->p.y, q->p.y, t) + lat * mixf(p->bank, q->bank, t);
  out.softHeight = sh / sw;
  return out;
}
vec3 World::roadPoint(int ri, float s, vec2* tan) const {
  const Road& r = roads_[ri];
  int m = int(r.pts.size());
  float step = r.length / (r.closed ? m : m - 1), f = s / step;
  int i = int(std::floor(f));
  f -= i;
  auto ix = [&](int k) { return r.closed ? (k % m + m) % m : std::clamp(k, 0, m - 1); };
  const RoadSample &a = r.pts[ix(i)], &b = r.pts[ix(i + 1)];
  if (tan) *tan = a.t;
  return mix(a.p, b.p, f);
}

static float carve(const World& w, const RoadHit& r, float raw, float spacing) {
  if (r.road < 0) return raw;
  const Road& rd = w.roads()[r.road];
  float hw = rd.halfWidth, diff = std::fabs(raw - r.softHeight);
  float blend = clampf(7 + diff * 1.5f, 7, 24), t = smooth(hw + 1.2f, hw + 1.2f + blend, r.dist);
  float base = r.softHeight;
  if (rd.type != RoadType::Trail)
    base -= (.10f + .07f * (spacing - 1)) * smooth(hw + .9f + spacing, hw + .1f + spacing * .9f, r.dist);
  else {  // twin wheel paths with a grassy crown
    float a = std::fabs(r.lateral);
    base -= .07f * smooth(.55f, .15f, std::fabs(a - .95f));
  }
  return mixf(base, raw, t);
}
float World::terrainHeight(float x, float z, float spacing) const {
  return carve(*this, road(x, z), rawHeight(x, z), spacing);
}

float World::forest(float x, float z) const {
  return smooth(-.12f, .3f, fbm(x / 330, z / 330, 3, 100));
}

Biome World::biome(float x, float z, float h, float slope, const RoadHit& r) const {
  Biome b;
  float n = fbm(x / 60, z / 60, 3, 110), mtn = smooth(-450, -2100, z + 260 * gnoise(x / 900, z / 900, 5));
  b.ice = iceMask(x, z);
  b.snow = smooth(95, 150, h + n * 26 + mtn * 20) * smooth(1.25f, .7f, slope);
  b.sand = smooth(650, 1050, (x + z) * .7f + 200 * gnoise(x / 600, z / 600, 6) + n * 60) * (1 - mtn);
  b.sand = std::max(b.sand, smooth(1.5f, .5f, h + n * .6f) * (1 - mtn));  // beaches
  b.rock = smooth(.62f, .95f, slope + n * .12f) * (1 - b.sand * .8f);
  if (r.trailDist < 1e8f) b.trail = smooth(r.trailHalf + .9f, r.trailHalf - .5f, r.trailDist + n * .5f);
  b.forest = forest(x, z) * (1 - b.sand) * (1 - b.ice) * smooth(1.f, .7f, slope) * smooth(420, 300, h) *
             smooth(.8f, 2.4f, h);
  return b;
}

void World::buildChunk(float x0, float z0, float size, ChunkMesh& out) const {
  constexpr int A = 8, G = kChunkQuads + 1 + 2 * A;
  float sp = size / kChunkQuads;
  static thread_local std::vector<float> h;
  static thread_local std::vector<RoadHit> rh;
  h.resize(G * G);
  rh.resize(G * G);
  for (int j = 0; j < G; j++)
    for (int i = 0; i < G; i++) {
      float x = x0 + (i - A) * sp, z = z0 + (j - A) * sp;
      RoadHit r = road(x, z);
      rh[j * G + i] = r;
      h[j * G + i] = carve(*this, r, rawHeight(x, z), sp);
    }
  auto H = [&](int i, int j) { return h[(j + A) * G + i + A]; };
  out.v.resize(kChunkVerts * kChunkVerts);
  out.lo = 1e9f;
  out.hi = -1e9f;
  for (int j = -1; j <= kChunkQuads + 1; j++)
    for (int i = -1; i <= kChunkQuads + 1; i++) {
      int ci = std::clamp(i, 0, kChunkQuads), cj = std::clamp(j, 0, kChunkQuads);
      bool skirt = ci != i || cj != j;
      TerrainVertex& v = out.v[(j + 1) * kChunkVerts + i + 1];
      float y = H(ci, cj);
      float x = x0 + ci * sp, z = z0 + cj * sp, dx = (H(ci + 1, cj) - H(ci - 1, cj)) / (2 * sp),
            dz = (H(ci, cj + 1) - H(ci, cj - 1)) / (2 * sp);
      vec3 n = normalize(vec3{-dx, 1, -dz});
      float slope = std::sqrt(dx * dx + dz * dz);
      // Height this vertex has on the parent (2x coarser) lattice, for geomorphing.
      int oi = ci & 1, oj = cj & 1;
      float hm = oi && oj ? .5f * (H(ci - 1, cj + 1) + H(ci + 1, cj - 1))
                 : oi     ? .5f * (H(ci - 1, cj) + H(ci + 1, cj))
                 : oj     ? .5f * (H(ci, cj - 1) + H(ci, cj + 1))
                          : y;
      // Baked horizon AO from the height field itself.
      float occ = 0;
      static const int D[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
      for (auto& d : D) {
        float m = 0;
        for (int k : {2, 5, 8}) {
          float l = k * sp * (d[0] && d[1] ? 1.414f : 1.f);
          m = std::max(m, (H(ci + d[0] * k, cj + d[1] * k) - y) / l);
        }
        occ += m / std::sqrt(1 + m * m);
      }
      float ao = clampf(1 - occ / 8 * 1.15f, 0, 1);
      const RoadHit& r = rh[(cj + A) * G + ci + A];
      Biome b = biome(x, z, y, slope, r);
      float drop = skirt ? 2.f + sp * 1.2f : 0;
      v.h = y - drop;
      v.hMorph = hm - drop;
      v.n[0] = int8_t(n.x * 127);
      v.n[1] = int8_t(n.y * 127);
      v.n[2] = int8_t(n.z * 127);
      v.n[3] = 0;
      auto u8 = [](float f) { return uint8_t(sat(f) * 255 + .5f); };
      v.w[0] = u8(b.snow);
      v.w[1] = u8(b.sand);
      v.w[2] = u8(b.rock);
      v.w[3] = u8(b.trail);
      float shoulder = r.road >= 0 && roads_[r.road].type != RoadType::Trail
                           ? smooth(roads_[r.road].halfWidth + 3.2f, roads_[r.road].halfWidth + .6f, r.dist)
                           : 0;
      v.x[0] = u8(ao);
      v.x[1] = u8(b.ice);
      v.x[2] = u8(b.forest);
      v.x[3] = u8(shoulder);
      out.lo = std::min(out.lo, y - drop);
      out.hi = std::max(out.hi, y);
    }
}

void World::scatterTile(int tx, int tz, std::vector<Scatter>& out) const {
  out.clear();
  constexpr int N = 22;
  const float cell = kScatterTile / N;
  Rng rng(hash2(tx, tz, 777));
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      float x = tx * kScatterTile + (i + rng.f()) * cell, z = tz * kScatterTile + (j + rng.f()) * cell,
            roll = rng.f(), pick = rng.f(), sz = rng.f(), rot = rng.f(), tint = rng.f();
      RoadHit r = road(x, z);
      float clear = r.road >= 0 ? r.dist - roads_[r.road].halfWidth : 99;
      if (clear < 2.6f) continue;
      float h = carve(*this, r, rawHeight(x, z), 1);
      if (h < .7f) continue;
      float hx = terrainHeight(x + 1.5f, z), hz = terrainHeight(x, z + 1.5f),
            slope = std::sqrt((hx - h) * (hx - h) + (hz - h) * (hz - h)) / 1.5f;
      Biome b = biome(x, z, h, slope, r);
      if (b.ice > .01f) continue;
      float dens = .03f + .62f * b.forest * b.forest;
      dens *= 1 - .97f * b.sand;
      dens *= smooth(1.6f, 6.f, clear);
      if (roll < dens && slope < .85f) {
        Species sp = Spruce;
        float s;
        if (h < 60 && pick < .30f) {
          sp = Birch;
          s = mixf(.75f, 1.25f, sz);
        } else if (h < 90 && pick < .52f) {
          sp = Pine;
          s = mixf(.8f, 1.3f, sz);
        } else
          s = mixf(.5f, 1.35f, sz) * mixf(1, .7f, smooth(200, 400, h));
        if (sp == Birch && clear > 40 && b.forest > .8f) sp = Spruce;
        out.push_back({x, h - .15f, z, s, rot * 6.2832f, b.snow, tint, float(sp)});
      } else if (roll > .93f && clear > 2.8f && slope < 1.1f) {
        bool rocky = pick < .35f + b.rock * .5f + b.snow * .3f + b.sand * .4f;
        if (rocky && sz < .55f) {
          float s = .25f + 1.5f * std::pow(tint, 4.f) + b.rock;
          if (clear < 7) s = std::min(s, .4f);
          out.push_back({x, h - s * .25f, z, s, rot * 6.2832f, b.snow, tint, float(Rock0)});
        } else if (!rocky && b.snow < .6f)
          out.push_back({x, h - .05f, z, mixf(.6f, 1.4f, sz) * (1 - .4f * b.sand), rot * 6.2832f, b.snow,
                         tint, float(Bush)});
      }
    }
}

void World::grassTile(int tx, int tz, std::vector<GrassInst>& out) const {
  out.clear();
  constexpr int kTry = 8500;
  Rng rng(hash2(tx, tz, 4242));
  constexpr int G = 9;
  float hs[G * G];
  RoadHit rs[G * G];
  Biome bs[G * G];
  // Heights come from the 1 m lattice so blades sit on the drawn mesh.
  constexpr int L = int(kGrassTile) + 1;
  static thread_local float hh[L * L];
  for (int j = 0; j < L; j++)
    for (int i = 0; i < L; i++) hh[j * L + i] = terrainHeight(tx * kGrassTile + i, tz * kGrassTile + j);
  for (int j = 0; j < G; j++)
    for (int i = 0; i < G; i++) {
      float x = tx * kGrassTile + i * 4.f, z = tz * kGrassTile + j * 4.f;
      int a = std::min(i * 4, L - 2), b = std::min(j * 4, L - 2);
      hs[j * G + i] = hh[std::min(j * 4, L - 1) * L + std::min(i * 4, L - 1)];
      float dx = hh[b * L + a + 1] - hh[b * L + a], dz = hh[(b + 1) * L + a] - hh[b * L + a];
      rs[j * G + i] = road(x, z);
      bs[j * G + i] = biome(x, z, hs[j * G + i], std::sqrt(dx * dx + dz * dz), rs[j * G + i]);
    }
  for (int k = 0; k < kTry; k++) {
    float u = rng.f() * (L - 1.001f), v = rng.f() * (L - 1.001f), pr = rng.f(), sc = rng.f(), rot = rng.f();
    int i = int(u), j = int(v);
    float fu = u - i, fv = v - j;
    int gi = std::min(int(u / 4 + .5f), G - 1), gj = std::min(int(v / 4 + .5f), G - 1);
    const Biome& b = bs[gj * G + gi];
    float x = tx * kGrassTile + u, z = tz * kGrassTile + v;
    float d = (1 - b.sand * .96f) * (1 - b.rock) * (1 - b.ice) * smooth(.75f, .25f, b.snow) *
              mixf(1.f, .42f, b.forest);
    if (pr > d) continue;
    const RoadHit& rr = rs[gj * G + gi];
    if (rr.road >= 0 && rr.dist < 16) {
      RoadHit r = road(x, z);
      if (r.road >= 0) {
        float e = r.dist - roads_[r.road].halfWidth;
        bool tr = roads_[r.road].type == RoadType::Trail;
        if (e < (tr ? .1f : .75f) + sc * .5f) {
          if (!(tr && std::fabs(r.lateral) < .38f)) continue;
          sc *= .3f;
        } else if (e < 3)
          sc *= .6f;
      }
    }
    float h = fu + fv < 1
                  ? hh[j * L + i] + fu * (hh[j * L + i + 1] - hh[j * L + i]) +
                        fv * (hh[(j + 1) * L + i] - hh[j * L + i])
                  : hh[(j + 1) * L + i + 1] + (1 - fu) * (hh[(j + 1) * L + i] - hh[(j + 1) * L + i + 1]) +
                        (1 - fv) * (hh[j * L + i + 1] - hh[(j + 1) * L + i + 1]);
    if (h < .35f) continue;
    float tall = .5f + .5f * gnoise(x / 9, z / 9, 130);
    out.push_back({x, h, z, clampf(.28f + sc * .4f + tall * .25f, .05f, .98f) + std::floor(rot * 63)});
  }
}

const GroundSampler::Tile& GroundSampler::tile(int tx, int tz) {
  uint64_t k = (uint64_t(uint32_t(tx)) << 32) | uint32_t(tz);
  if (k == lastKey_) return *last_;
  auto it = tiles_.find(k);
  if (it == tiles_.end()) {
    if (tiles_.size() > 256) tiles_.clear();
    Tile t;
    t.anyRoad = false;
    for (int j = 0; j <= N; j++)
      for (int i = 0; i <= N; i++)
        t.h[j * (N + 1) + i] = w_.terrainHeight(float(tx * N + i), float(tz * N + j));
    for (int j = 0; j <= 4 && !t.anyRoad; j++)
      for (int i = 0; i <= 4; i++)
        if (w_.road(tx * N + i * 8.f, tz * N + j * 8.f).dist < 18) {
          t.anyRoad = true;
          break;
        }
    it = tiles_.emplace(k, t).first;
  }
  lastKey_ = k;
  last_ = &it->second;
  return *last_;
}
float GroundSampler::height(float x, float z, vec3* n) {
  int tx = int(std::floor(x / N)), tz = int(std::floor(z / N));
  const Tile& t = tile(tx, tz);
  float u = x - tx * N, v = z - tz * N;
  int i = std::min(int(u), N - 1), j = std::min(int(v), N - 1);
  u -= i;
  v -= j;
  float a = t.h[j * (N + 1) + i], b = t.h[j * (N + 1) + i + 1], c = t.h[(j + 1) * (N + 1) + i],
        d = t.h[(j + 1) * (N + 1) + i + 1], h, dx, dz;
  if (u + v < 1) {
    dx = b - a;
    dz = c - a;
    h = a + u * dx + v * dz;
  } else {
    dx = d - c;
    dz = d - b;
    h = d + (1 - u) * -dx + (1 - v) * -dz;
  }
  if (t.anyRoad) {
    RoadHit r = w_.road(x, z);
    if (r.road >= 0) {
      const Road& rd = w_.roads()[r.road];
      if (rd.type != RoadType::Trail && r.dist < rd.halfWidth + .9f) {
        float w = smooth(rd.halfWidth + .9f, rd.halfWidth, r.dist);
        h = mixf(h, r.height, w);
        float gx = (w_.road(x + .5f, z).height - w_.road(x - .5f, z).height),
              gz = (w_.road(x, z + .5f).height - w_.road(x, z - .5f).height);
        dx = mixf(dx, gx, w);
        dz = mixf(dz, gz, w);
      }
    }
  }
  if (n) *n = normalize(vec3{-dx, 1, -dz});
  return h;
}
const std::vector<Scatter>& GroundSampler::props(int tx, int tz) {
  uint64_t k = (uint64_t(uint32_t(tx)) << 32) | uint32_t(tz);
  auto it = props_.find(k);
  if (it == props_.end()) {
    if (props_.size() > 64) props_.clear();
    it = props_.emplace(k, std::vector<Scatter>{}).first;
    w_.scatterTile(tx, tz, it->second);
  }
  return it->second;
}
Surface GroundSampler::surface(float x, float z, const Weather& we) {
  vec3 n;
  float h = height(x, z, &n), slope = std::sqrt(n.x * n.x + n.z * n.z) / std::max(.05f, n.y);
  RoadHit r = w_.road(x, z);
  Biome b = w_.biome(x, z, h, slope, r);
  Surface s;
  auto set = [&](Surf k, float mu, float peak, float fall, float roll, float sink) {
    s = {k, mu, peak, fall, roll, sink, 0};
  };
  const Road* rd = r.road >= 0 ? &w_.roads()[r.road] : nullptr;
  float snow = std::max(b.snow, we.snow * (1 - b.sand * .5f));
  if (b.ice > .5f)
    set(Surf::Ice, we.snow > .5f ? .26f : .17f, .06f, 1.25f, .010f, 0);
  else if (rd && rd->type != RoadType::Trail && r.dist < rd->halfWidth + .25f) {
    // Two cleared wheel tracks per lane; the crown and shoulders stay snowy.
    float lane = std::fabs(r.lateral) - rd->halfWidth * .5f,
          clear = smooth(1.35f, .75f, std::fabs(std::fabs(lane) - .8f) + .5f);
    float cover = r.tunnel ? 0 : sat(snow * (1.05f - .6f * clear)),
          wet = r.tunnel ? 0 : std::max(we.wet, snow * .5f);
    set(Surf::Asphalt, 1.08f - .3f * wet, .095f, 1.55f, .012f, 0);
    if (cover > .45f) {
      float t = smooth(.45f, .9f, cover);
      s.mu = mixf(s.mu, .40f, t);
      s.peakSlip = mixf(.095f, .17f, t);
      s.falloff = mixf(1.55f, 1.2f, t);
      s.rolling = mixf(.012f, .03f, t);
      s.sink = .02f * t;
      if (t > .4f) s.kind = Surf::Snow;
    }
  } else if (snow > .5f)
    set(Surf::Snow, .36f, .20f, 1.15f, .055f, .10f);
  else if (b.trail > .4f) {
    float w = sat(.45f + we.wet);
    set(Surf::Mud, mixf(.70f, .46f, w), .20f, 1.15f, mixf(.035f, .075f, w), mixf(.035f, .08f, w));
  } else if (b.sand > .5f)
    set(Surf::Sand, .52f, .24f, 1.12f, .085f, .09f);
  else if (b.rock > .5f)
    set(Surf::Rock, .80f, .13f, 1.4f, .03f, 0);
  else
    set(Surf::Grass, .58f - .16f * we.wet, .17f, 1.2f, .040f, .02f + .02f * we.wet);
  if (h < kWaterLevel) s.waterDepth = kWaterLevel - h;
  return s;
}
}  // namespace cr
