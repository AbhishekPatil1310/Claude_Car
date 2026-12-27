#include "streaming.h"
namespace cr {
static constexpr int kTop = 6;
static constexpr float kBase = 64;  // level 0 = 64 m chunks, level 6 = 4096 m
static float boxDist(vec3 e, float x, float z, float s) {
  float dx = std::max({x - e.x, 0.f, e.x - x - s}), dz = std::max({z - e.z, 0.f, e.z - z - s});
  return std::sqrt(dx * dx + dz * dz);
}
Streamer::Streamer(const World& w, int threads) : w_(w), pool_(std::make_unique<JobPool>(threads)) {}
Streamer::~Streamer() {
  pool_.reset();
}  // join workers before the queues die

struct SV {
  float p[3];
  int8_t n[4];
  float uv[2];
  uint8_t x[4];
};  // road
struct PV {
  float p[3];
  int8_t n[4];
  uint8_t m[4];
};  // prop
static int8_t s8(float f) {
  return int8_t(clampf(f, -1, 1) * 127);
}
namespace {
struct PB {
  std::vector<PV> v;
  std::vector<uint32_t> i;
  void quad(vec3 a, vec3 b, vec3 c, vec3 d, int id) {
    vec3 n = normalize(cross(b - a, d - a));
    uint32_t s = uint32_t(v.size());
    for (vec3 p : {a, b, c, d})
      v.push_back({{p.x, p.y, p.z}, {s8(n.x), s8(n.y), s8(n.z), 0}, {uint8_t(id), 128, 0, 0}});
    for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) i.push_back(s + k);
  }
  void box(vec3 c, vec3 x, vec3 y, vec3 z, int id) {
    for (int k = 0; k < 3; k++)
      for (int s = -1; s <= 1; s += 2) {
        vec3 n = (k == 0   ? x
                  : k == 1 ? y
                           : z) *
                 float(s),
             u = k == 0   ? y
                 : k == 1 ? z
                          : x,
             w = (k == 0   ? z
                  : k == 1 ? x
                           : y) *
                 float(s);
        quad(c + n - u - w, c + n + u - w, c + n + u + w, c + n - u + w, id);
      }
  }
};
}  // namespace
void Streamer::buildStatic() {
  constexpr int kSpan = 64;  // samples (128 m) per draw
  for (size_t ri = 0; ri < w_.roads().size(); ri++) {
    const Road& r = w_.roads()[ri];
    if (r.type == RoadType::Trail) continue;
    int m = int(r.pts.size()), segs = r.closed ? m : m - 1;
    float hw = r.halfWidth;
    auto P = [&](int i) -> const RoadSample& { return r.pts[r.closed ? i % m : std::min(i, m - 1)]; };
    auto at = [&](int i, float lat, float y) {
      const RoadSample& p = P(i);
      return vec3{p.p.x + p.t.y * lat, p.p.y + clampf(lat, -hw, hw) * p.bank + y, p.p.z - p.t.x * lat};
    };
    const float L[9] = {-hw - .8f, -hw - .25f, -hw, -hw * .5f, 0, hw * .5f, hw, hw + .25f, hw + .8f},
                Y[9] = {-.42f, -.03f, 0, 0, 0, 0, 0, -.03f, -.42f};
    for (int s0 = 0; s0 < segs; s0 += kSpan) {
      int n = std::min(kSpan, segs - s0);
      std::vector<SV> v;
      std::vector<uint32_t> ix;
      PB b;
      vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
      for (int i = 0; i <= n; i++) {
        const RoadSample& p = P(s0 + i);
        vec3 f = at(s0 + i + 1, 0, 0) - at(s0 + std::max(i - 1, 0), 0, 0),
             side = at(s0 + i, 1, 0) - at(s0 + i, -1, 0),
             nr = normalize(cross(normalize(f), normalize(side)));
        if (nr.y < 0) nr = -nr;
        for (int k = 0; k < 9; k++) {
          vec3 q = at(s0 + i, L[k], Y[k]), nn = k == 0   ? normalize(nr - normalize(side) * .8f)
                                                : k == 8 ? normalize(nr + normalize(side) * .8f)
                                                         : nr;
          Biome bi = w_.biome(q.x, q.z, q.y, 0, w_.road(q.x, q.z));
          v.push_back({{q.x, q.y, q.z},
                       {s8(nn.x), s8(nn.y), s8(nn.z), 0},
                       {L[k], (s0 + i) * 2.f},
                       {uint8_t(sat(bi.snow) * 255), uint8_t(hw / 8 * 255 + .5f),
                        uint8_t(r.type == RoadType::Mountain ? 255 : 0), uint8_t(p.tunnel ? 255 : 0)}});
          lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)};
          hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)};
        }
        if (i < n)
          for (int k = 0; k < 8; k++) {
            uint32_t a = i * 9 + k;
            for (uint32_t q : {a, a + 9, a + 10, a, a + 10, a + 1}) ix.push_back(q);
          }
      }
      roads.push_back({makeMesh(v.data(), v.size() * sizeof(SV), sizeof(SV),
                                {{0, 3, GL_FLOAT, false, 0},
                                 {1, 4, GL_BYTE, true, 12},
                                 {2, 2, GL_FLOAT, false, 16},
                                 {3, 4, GL_UNSIGNED_BYTE, true, 24}},
                                ix),
                       lo, hi});
      for (int i = 0; i < n; i++) {
        int g = s0 + i;
        const RoadSample &p = P(g), &q = P(g + 1);
        vec3 t{p.t.x, 0, p.t.y}, l{p.t.y, 0, -p.t.x}, up{0, 1, 0};
        for (int sd = -1; sd <= 1; sd += 2) {
          bool rail = sd > 0 ? p.railL : p.railR, next = sd > 0 ? q.railL : q.railR;
          float o = sd * (hw + .75f);
          if (rail && next) {
            static const float pr[6][2] = {{.02f, .50f},  {-.05f, .56f}, {-.05f, .62f},
                                           {.02f, .675f}, {-.05f, .73f}, {-.05f, .79f}};
            for (int k = 0; k < 5; k++) {
              vec3 a = at(g, o + sd * pr[k][0], pr[k][1]), b2 = at(g + 1, o + sd * pr[k][0], pr[k][1]),
                   c = at(g + 1, o + sd * pr[k + 1][0], pr[k + 1][1]),
                   d = at(g, o + sd * pr[k + 1][0], pr[k + 1][1]);
              if (sd > 0)
                b.quad(b2, a, d, c, 1);
              else
                b.quad(a, b2, c, d, 1);
            }
            if (g % 2 == 0) b.box(at(g, o + sd * .10f, .25f), l * .05f, up * .55f, t * .035f, 1);
          }
          if (g % 20 == 7 && !rail && !p.tunnel) {
            vec3 c = at(g, sd * (hw + 1.05f), .30f);
            b.box(c, l * .05f, up * .62f, t * .02f, 2);
            b.box(c + up * .42f - t * .022f, l * .032f, up * .07f, t * .004f, 3);
            b.box(c + up * .42f + t * .022f, l * .032f, up * .07f, t * .004f, 3);
          }
        }
        if (p.tunnel) {  // cut-and-cover gallery: inner lining, outer shell, portals, lamps
          float W = hw + .95f;
          const float in[6][2] = {{-W, -.6f},       {-W, 3.7f}, {-W + 1.5f, 5.1f},
                                  {W - 1.5f, 5.1f}, {W, 3.7f},  {W, -.6f}},
                      ou[6][2] = {{-W - .6f, -2.5f}, {-W - .6f, 4.0f}, {-W + 1.2f, 5.75f},
                                  {W - 1.2f, 5.75f}, {W + .6f, 4.0f},  {W + .6f, -2.5f}};
          bool first = !P(g + m - 1).tunnel && g > 0, last = !q.tunnel;
          for (int k = 0; k < 5; k++) {
            vec3 a = at(g, in[k][0], in[k][1]), b2 = at(g + 1, in[k][0], in[k][1]),
                 c = at(g + 1, in[k + 1][0], in[k + 1][1]), d = at(g, in[k + 1][0], in[k + 1][1]);
            b.quad(b2, a, d, c, 0);
            a = at(g, ou[k][0], ou[k][1]);
            b2 = at(g + 1, ou[k][0], ou[k][1]);
            c = at(g + 1, ou[k + 1][0], ou[k + 1][1]);
            d = at(g, ou[k + 1][0], ou[k + 1][1]);
            b.quad(a, b2, c, d, 0);
            if (first)
              b.quad(at(g, in[k][0], in[k][1]), at(g, in[k + 1][0], in[k + 1][1]),
                     at(g, ou[k + 1][0], ou[k + 1][1]), at(g, ou[k][0], ou[k][1]), 0);
            if (last)
              b.quad(at(g + 1, ou[k][0], ou[k][1]), at(g + 1, ou[k + 1][0], ou[k + 1][1]),
                     at(g + 1, in[k + 1][0], in[k + 1][1]), at(g + 1, in[k][0], in[k][1]), 0);
          }
          if (g % 8 == 0) {
            vec3 c = at(g, 0, 5.02f);
            b.box(c, l * .16f, up * .05f, t * .75f, 5);
            b.box(c + up * .05f, l * .24f, up * .04f, t * .85f, 6);
            lamps.push_back(c - up * .3f);
          }
        }
      }
      if (ri == 0) {
        int cp = int(r.length / 560);
        for (int k = 0; k < cp; k++) {
          int g = int((k + .35f) * r.length / cp / (r.length / m)) % m;
          if (g < s0 || g >= s0 + n || r.pts[g].tunnel) continue;
          const RoadSample& p = r.pts[g];
          vec3 t{p.t.x, 0, p.t.y}, l{p.t.y, 0, -p.t.x}, up{0, 1, 0};
          for (int sd = -1; sd <= 1; sd += 2) {
            b.box(at(g, sd * (hw + 1.5f), 2.6f), l * .14f, up * 3.4f, t * .14f, 6);
            b.box(at(g, sd * (hw + 1.33f), 2.9f), l * .02f, up * 2.4f, t * .05f, 7);
          }
          b.box(at(g, 0, 6.1f), l * (hw + 1.6f), up * .28f, t * .16f, 6);
          b.box(at(g, 0, 5.79f), l * (hw + 1.1f), up * .03f, t * .06f, 7);
        }
      }
      if (!b.v.empty()) {
        vec3 a{1e9f, 1e9f, 1e9f}, c{-1e9f, -1e9f, -1e9f};
        for (auto& q : b.v) {
          a = {std::min(a.x, q.p[0]), std::min(a.y, q.p[1]), std::min(a.z, q.p[2])};
          c = {std::max(c.x, q.p[0]), std::max(c.y, q.p[1]), std::max(c.z, q.p[2])};
        }
        props.push_back(
            {makeMesh(
                 b.v.data(), b.v.size() * sizeof(PV), sizeof(PV),
                 {{0, 3, GL_FLOAT, false, 0}, {1, 4, GL_BYTE, true, 12}, {2, 4, GL_UNSIGNED_BYTE, true, 16}},
                 b.i),
             a, c});
      }
    }
  }
}
void Streamer::initGL() {
  std::vector<uint32_t> ix;
  for (int j = 0; j < kChunkVerts - 1; j++)
    for (int i = 0; i < kChunkVerts - 1; i++) {
      uint32_t a = j * kChunkVerts + i;
      for (uint32_t q : {a, a + kChunkVerts, a + 1, a + 1, a + uint32_t(kChunkVerts), a + kChunkVerts + 1})
        ix.push_back(q);
    }
  terrainIndexCount = int(ix.size());
  glBindVertexArray(0);
  glGenBuffers(1, &terrainIbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, terrainIbo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, ix.size() * 4, ix.data(), GL_STATIC_DRAW);
  std::vector<uint32_t> g{0}, lo;
  for (uint32_t i = 1; i <= kChunkQuads + 1; i += 2) g.push_back(i);
  g.push_back(kChunkVerts - 1);
  for (size_t j = 0; j + 1 < g.size(); j++)
    for (size_t i = 0; i + 1 < g.size(); i++) {
      uint32_t a = g[j] * kChunkVerts + g[i], b = g[j] * kChunkVerts + g[i + 1],
               c = g[j + 1] * kChunkVerts + g[i], d = g[j + 1] * kChunkVerts + g[i + 1];
      for (uint32_t q : {a, c, b, b, c, d}) lo.push_back(q);
    }
  terrainLoCount = int(lo.size());
  glGenBuffers(1, &terrainLoIbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, terrainLoIbo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, lo.size() * 4, lo.data(), GL_STATIC_DRAW);
  buildStatic();
}
bool Streamer::visit(int l, int x, int z, vec3 eye) {  // returns false if this node has no data yet
  float s = kBase * (1 << l), wx = x * s, wz = z * s, d = boxDist(eye, wx, wz, s);
  auto& slot = chunks_[key(l, x, z)];
  if (!slot) {
    slot = std::make_unique<Chunk>();
    uint64_t k = key(l, x, z);
    pool_->push([this, k, wx, wz, s] {
      DoneChunk r;
      r.k = k;
      w_.buildChunk(wx, wz, s, r.m);
      std::lock_guard<std::mutex> g(m_);
      dc_.push_back(std::move(r));
    });
  }
  slot->used = frame_;
  if (!slot->state) {
    pending++;
    return false;
  }
  Chunk* self = slot.get();
  if (l > 0 && d < s * lod_) {
    size_t mark = cut_.size();
    bool ok = true;
    for (int k = 0; k < 4; k++) ok &= visit(l - 1, x * 2 + (k & 1), z * 2 + (k >> 1), eye);
    if (ok) return true;
    cut_.resize(mark);
  }  // draw the parent until all four children exist
  cut_.push_back({self, wx, wz, s, s * 2 * lod_});
  return true;
}
void Streamer::update(vec3 eye, float viewRange, float lod, float treeR, float grassR, int budget) {
  frame_++;
  range_ = viewRange;
  lod_ = lod;
  pending = 0;
  std::vector<DoneChunk> dc;
  std::vector<DoneScatter> ds;
  std::vector<DoneGrass> dg;
  {
    std::lock_guard<std::mutex> g(m_);
    auto take = [&](auto& a, auto& b, int n) {
      while (!a.empty() && n-- > 0) {
        b.push_back(std::move(a.back()));
        a.pop_back();
      }
    };
    take(dc_, dc, budget);
    take(ds_, ds, budget);
    take(dg_, dg, budget);
  }
  for (auto& r : dc) {
    auto it = chunks_.find(r.k);
    if (it == chunks_.end()) continue;
    Chunk& c = *it->second;
    c.lo = r.m.lo;
    c.hi = r.m.hi;
    c.state = 1;
    glGenVertexArrays(1, &c.vao);
    glBindVertexArray(c.vao);
    glGenBuffers(1, &c.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, c.vbo);
    glBufferData(GL_ARRAY_BUFFER, r.m.v.size() * sizeof(TerrainVertex), r.m.v.data(), GL_STATIC_DRAW);
    for (int k = 0; k < 4; k++) glEnableVertexAttribArray(k);
    glVertexAttribPointer(0, 2, GL_FLOAT, false, 20, nullptr);
    glVertexAttribPointer(1, 4, GL_BYTE, true, 20, (void*)8);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, true, 20, (void*)12);
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, true, 20, (void*)16);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, terrainIbo);
  }
  glBindVertexArray(0);
  auto up = [](GLuint& b, const void* p, size_t n) {
    if (!n) return;
    glGenBuffers(1, &b);
    glBindBuffer(GL_ARRAY_BUFFER, b);
    glBufferData(GL_ARRAY_BUFFER, n, p, GL_STATIC_DRAW);
  };
  for (auto& r : ds) {
    auto it = scatter_.find(r.k);
    if (it == scatter_.end()) continue;
    ScatterTile& t = *it->second;
    t.state = 1;
    t.items = std::move(r.v);
    t.count = int(t.items.size());
    t.lo = 1e9f;
    t.hi = -1e9f;
    for (auto& s : t.items) {
      t.lo = std::min(t.lo, s.y - 1);
      t.hi = std::max(t.hi, s.y + 20);
    }
    up(t.vbo, t.items.data(), t.items.size() * 32);
  }
  for (auto& r : dg) {
    auto it = grass_.find(r.k);
    if (it == grass_.end()) continue;
    GrassTileGpu& t = *it->second;
    t.state = 1;
    t.count = int(r.v.size());
    t.lo = 1e9f;
    t.hi = -1e9f;
    for (auto& s : r.v) {
      t.lo = std::min(t.lo, s.y);
      t.hi = std::max(t.hi, s.y + 1);
    }
    up(t.vbo, r.v.data(), r.v.size() * 16);
  }
  cut_.clear();
  float S = kBase * (1 << kTop);
  int n = int(std::ceil(viewRange / S)), cx = int(std::floor(eye.x / S)), cz = int(std::floor(eye.z / S));
  for (int j = -n; j <= n; j++)
    for (int i = -n; i <= n; i++)
      if (boxDist(eye, (cx + i) * S, (cz + j) * S, S) < viewRange) visit(kTop, cx + i, cz + j, eye);
  trees.clear();
  {
    float T = World::kScatterTile;
    int k = int(std::ceil(treeR / T)), tx = int(std::floor(eye.x / T)), tz = int(std::floor(eye.z / T));
    for (int ring = 0; ring <= k; ring++)
      for (int j = -ring; j <= ring; j++)
        for (int i = -ring; i <= ring; i++) {
          if (std::max(std::abs(i), std::abs(j)) != ring ||
              boxDist(eye, (tx + i) * T, (tz + j) * T, T) > treeR)
            continue;
          uint64_t q = key(0, tx + i, tz + j);
          auto& s = scatter_[q];
          if (!s) {
            s = std::make_unique<ScatterTile>();
            s->tx = tx + i;
            s->tz = tz + j;
            pool_->push([this, q, a = s->tx, b = s->tz] {
              DoneScatter r;
              r.k = q;
              w_.scatterTile(a, b, r.v);
              std::lock_guard<std::mutex> g(m_);
              ds_.push_back(std::move(r));
            });
          }
          s->used = frame_;
          if (s->state) {
            if (s->count) trees.push_back(s.get());
          } else
            pending++;
        }
  }
  grass.clear();
  if (grassR > 1) {
    float T = World::kGrassTile;
    int k = int(std::ceil(grassR / T)), tx = int(std::floor(eye.x / T)), tz = int(std::floor(eye.z / T));
    for (int j = -k; j <= k; j++)
      for (int i = -k; i <= k; i++) {
        if (boxDist(eye, (tx + i) * T, (tz + j) * T, T) > grassR) continue;
        uint64_t q = key(1, tx + i, tz + j);
        auto& s = grass_[q];
        if (!s) {
          s = std::make_unique<GrassTileGpu>();
          s->tx = tx + i;
          s->tz = tz + j;
          pool_->push([this, q, a = s->tx, b = s->tz] {
            DoneGrass r;
            r.k = q;
            w_.grassTile(a, b, r.v);
            std::lock_guard<std::mutex> g(m_);
            dg_.push_back(std::move(r));
          });
        }
        s->used = frame_;
        if (s->state) {
          if (s->count) grass.push_back(s.get());
        } else
          pending++;
      }
  }
  if (frame_ % 64 == 0) {  // evict data unused for a while (never entries with a job in flight)
    auto sweep = [&](auto& map, uint32_t age, auto&& kill) {
      for (auto it = map.begin(); it != map.end();)
        if (it->second->state && frame_ - it->second->used > age) {
          kill(*it->second);
          it = map.erase(it);
        } else
          ++it;
    };
    sweep(chunks_, 600, [](Chunk& c) {
      glDeleteVertexArrays(1, &c.vao);
      glDeleteBuffers(1, &c.vbo);
    });
    sweep(scatter_, 600, [](ScatterTile& c) { glDeleteBuffers(1, &c.vbo); });
    sweep(grass_, 300, [](GrassTileGpu& c) { glDeleteBuffers(1, &c.vbo); });
  }
}
void Streamer::select(const Frustum& f, vec3 eye, float maxD, std::vector<ChunkDraw>& out, int) const {
  out.clear();
  for (auto& c : cut_) {
    if (boxDist(eye, c.x, c.z, c.size) > maxD) continue;
    if (aabbVisible(f, {c.x, c.c->lo, c.z}, {c.x + c.size, c.c->hi, c.z + c.size})) out.push_back(c);
  }
}
void Streamer::destroyGL() {
  for (auto& c : chunks_)
    if (c.second->vao) {
      glDeleteVertexArrays(1, &c.second->vao);
      glDeleteBuffers(1, &c.second->vbo);
    }
  for (auto& c : scatter_) glDeleteBuffers(1, &c.second->vbo);
  for (auto& c : grass_) glDeleteBuffers(1, &c.second->vbo);
  chunks_.clear();
  scatter_.clear();
  grass_.clear();
  cut_.clear();
}
}  // namespace cr
