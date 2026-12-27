// Chunk streaming: quadtree terrain, scatter tiles, grass tiles, road meshes.
// Generation runs on a JobPool; only uploads happen on the render thread.
#pragma once
#include <memory>
#include <mutex>
#include "../core/jobs.h"
#include "../world/world.h"
#include "gl.h"
namespace cr {
struct Chunk {
  GLuint vao = 0, vbo = 0;
  float lo = 0, hi = 0;
  int state = 0;
  uint32_t used = 0;
};  // state: 0 queued, 1 ready
struct ChunkDraw {
  const Chunk* c;
  float x, z, size, morph;
};
struct ScatterTile {
  GLuint vbo = 0;
  int count = 0, state = 0;
  uint32_t used = 0;
  std::vector<Scatter> items;
  float lo = 0, hi = 0;
  int tx = 0, tz = 0;
};
struct GrassTileGpu {
  GLuint vbo = 0;
  int count = 0, state = 0;
  uint32_t used = 0;
  float lo = 0, hi = 0;
  int tx = 0, tz = 0;
};
struct StaticChunk {
  Mesh mesh;
  vec3 lo, hi;
};
class Streamer {
 public:
  Streamer(const World& w, int threads);
  ~Streamer();
  void initGL();
  void destroyGL();
  /// Selects LODs around the eye, requests missing data, uploads finished jobs.
  void update(vec3 eye, float viewRange, float lodScale, float treeRange, float grassRange, int uploadBudget);
  void select(const Frustum& f, vec3 eye, float maxDist, std::vector<ChunkDraw>& out, int minLevel = 0) const;
  std::vector<StaticChunk> roads, props;
  std::vector<vec3> lamps;
  std::vector<ScatterTile*> trees;
  std::vector<GrassTileGpu*> grass;
  GLuint terrainIbo = 0, terrainLoIbo = 0;
  int terrainIndexCount = 0, terrainLoCount = 0;  // Lo: every other vertex, for shadows and reflections
  int pending = 0;

 private:
  static uint64_t key(int l, int x, int z) {
    return (uint64_t(l) << 56) | (uint64_t(uint32_t(x) & 0xfffffff) << 28) | (uint32_t(z) & 0xfffffff);
  }
  bool visit(int l, int x, int z, vec3 eye);
  void buildStatic();
  const World& w_;
  std::unordered_map<uint64_t, std::unique_ptr<Chunk>> chunks_;
  std::unordered_map<uint64_t, std::unique_ptr<ScatterTile>> scatter_;
  std::unordered_map<uint64_t, std::unique_ptr<GrassTileGpu>> grass_;
  struct DoneChunk {
    uint64_t k;
    ChunkMesh m;
  };
  struct DoneScatter {
    uint64_t k;
    std::vector<Scatter> v;
  };
  struct DoneGrass {
    uint64_t k;
    std::vector<GrassInst> v;
  };
  std::mutex m_;
  std::vector<DoneChunk> dc_;
  std::vector<DoneScatter> ds_;
  std::vector<DoneGrass> dg_;
  std::vector<ChunkDraw> cut_;
  uint32_t frame_ = 0;
  float range_ = 7000, lod_ = 2;
  std::unique_ptr<JobPool> pool_;
};
}  // namespace cr
