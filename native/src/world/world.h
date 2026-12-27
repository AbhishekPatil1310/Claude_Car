// Procedural open world: height field, biomes, road network, scatter.
// Everything here is immutable after construction, so any thread may query it.
#pragma once
#include <unordered_map>
#include <vector>
#include "../core/math.h"
#include "../core/noise.h"
namespace cr {
constexpr float kWaterLevel = 0.f;  // calm lake surface
constexpr float kIceLevel = 150.f;  // frozen lake surface
constexpr vec2 kLake{-700, 500}, kIceLake{700, -2300};

enum class RoadType : uint8_t { Highway, Mountain, Trail };
struct RoadSample {
  vec3 p;
  vec2 t;         // position, unit tangent (xz)
  float s, bank;  // arc length, lateral slope
  bool railL, railR, tunnel;
};
struct Road {
  RoadType type;
  float halfWidth;
  bool closed;
  std::vector<RoadSample> pts;
  float length;
};

struct RoadHit {
  float dist = 1e9f, lateral = 0, s = 0, height = 0, softHeight = 0;
  vec2 tangent;
  int road = -1, seg = 0;
  float trailDist = 1e9f, trailHalf = 0;
  bool tunnel = false;
};
struct Biome {
  float snow = 0, sand = 0, rock = 0, trail = 0, ice = 0, forest = 0;
};

enum class Surf : uint8_t { Asphalt, Snow, Mud, Sand, Grass, Ice, Rock, Water, Count };
struct Weather {
  float wet = 0, snow = 0;
};
/// Everything the tyre model needs to know about one point on the ground.
struct Surface {
  Surf kind = Surf::Asphalt;
  float mu = 1, peakSlip = .1f, falloff = 1.5f, rolling = .012f, sink = 0, waterDepth = 0;
};

enum Species : uint8_t { Spruce, Pine, Birch, Bush, Rock0, SpeciesCount };
struct Scatter {
  float x, y, z, scale, rot, snow, tint;
  float species;
};  // 32 bytes, GPU instance layout
struct GrassInst {
  float x, y, z, packed;
};  // packed = scale + floor(rot*63)

struct TerrainVertex {
  float h, hMorph;
  int8_t n[4];
  uint8_t w[4];
  uint8_t x[4];
};                                                              // 20 bytes
constexpr int kChunkQuads = 64, kChunkVerts = kChunkQuads + 3;  // +1 skirt ring each side
struct ChunkMesh {
  std::vector<TerrainVertex> v;
  float lo, hi;
};

class World {
 public:
  World();
  float rawHeight(float x, float z) const;
  /// Ground carved by roads. `spacing` widens the carve for coarse LODs so
  /// large triangles never poke through the road ribbon.
  float terrainHeight(float x, float z, float spacing = 1.f) const;
  RoadHit road(float x, float z) const;
  Biome biome(float x, float z, float h, float slope, const RoadHit& r) const;
  float forest(float x, float z) const;
  void buildChunk(float x0, float z0, float size, ChunkMesh& out) const;
  void scatterTile(int tx, int tz, std::vector<Scatter>& out) const;  // 128 m tiles
  void grassTile(int tx, int tz, std::vector<GrassInst>& out) const;  // 32 m tiles
  const std::vector<Road>& roads() const { return roads_; }
  vec3 roadPoint(int road, float s, vec2* tan = nullptr) const;
  static constexpr float kScatterTile = 128.f, kGrassTile = 32.f;

 private:
  struct Ref {
    uint16_t road;
    uint16_t seg;
  };
  std::vector<Road> roads_;
  std::unordered_map<uint64_t, std::vector<Ref>> grid_;
  static uint64_t key(int x, int z) { return (uint64_t(uint32_t(x)) << 32) | uint32_t(z); }
  void addRoad(RoadType, float hw, bool closed, std::vector<vec2> ctl);
  void finishRoads();
};

/// Height + surface lookups for physics on the same 1 m lattice the LOD0 mesh
/// uses, so the tyres touch what is drawn. Owned by one thread.
class GroundSampler {
 public:
  explicit GroundSampler(const World& w) : w_(w) {}
  float height(float x, float z, vec3* n = nullptr);
  Surface surface(float x, float z, const Weather& we);
  const std::vector<Scatter>& props(int tx, int tz);

 private:
  static constexpr int N = 32;
  struct Tile {
    float h[(N + 1) * (N + 1)];
    bool anyRoad;
  };
  const Tile& tile(int x, int z);
  const World& w_;
  std::unordered_map<uint64_t, Tile> tiles_;
  std::unordered_map<uint64_t, std::vector<Scatter>> props_;
  uint64_t lastKey_ = ~0ull;
  const Tile* last_ = nullptr;
};
}  // namespace cr
