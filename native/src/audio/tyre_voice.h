// Tyres against the ground: rolling noise, loose-surface grit and squeal.
#pragma once
#include "dsp.h"
#include "sound_state.h"
namespace cr {
class TyreVoice {
 public:
  void control(const SoundState& s, int n);
  void run(float& l, float& r);

 private:
  /// Character of one surface. Rates are grains per metre travelled.
  struct Ground {
    float lowHz, low, midHz, mid, grains, grain, grainHz;
  };
  static const Ground kGround[8];
  struct Side {
    Ground g{140, .5f, 900, .3f, 0, 0, 1000};
    Svf low, mid, hiss, grit[3];
    float lv = 0, mv = 0, hv = 0, rate = 0, gv = 0;     // targets
    float lvS = 0, mvS = 0, hvS = 0, gvS = 0, env = 0;  // smoothed
    int which = 0;
    Noise n{5};
  } side_[2];
  struct Squeal {
    float amp = 0, target = 0, hz = 800, ph = 0, jit = 0, lock = 0;
    OnePole j, a;
    Svf body;
    Noise n{9};
  } sq_[4];
  bool init_ = false;
  float hum_ = 0, humT_ = 0, humHz_ = 0, humPh_ = 0;  // knobbly tread on tarmac
};
}  // namespace cr
