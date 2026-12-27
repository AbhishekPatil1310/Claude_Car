#pragma once
#include <vector>
#include "../sim/sim.h"
namespace cr {
struct ParticleGpu {
  float p[4], v[4], c[4];
};  // matches particle.vert
/// CPU particle pool with fixed capacity; purely visual, stepped per frame.
class Particles {
  struct P {
    vec3 p, v;
    float size, grow, life, max, drag, grav, alpha, kind, seed;
    vec3 col;
  };
  std::vector<P> p_;
  std::vector<ParticleGpu> gpu_;
  std::vector<std::pair<float, int>> order_;
  Rng r_{991};
  float acc_[4] = {}, ex_ = 0;
  uint32_t sparks_ = 0;
  int next_ = 0;
  void add(const P& q);

 public:
  static constexpr int kMax = 3000;
  Particles();
  void update(const Snapshot& s, const World& w, vec3 eye, vec3 wind, float wet, float precipSnow, float dt);
  const std::vector<ParticleGpu>& gpu() const { return gpu_; }
};
}  // namespace cr
