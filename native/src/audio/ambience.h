// Everything that is not the car: wind, rain, thunder, birds, crickets.
#pragma once
#include "dsp.h"
#include "sound_state.h"
namespace cr {
class Ambience {
 public:
  Ambience();
  void control(const SoundState& s, bool cabin, int n);
  struct Out {
    float windL, windR, rainL, rainR, roof, lifeL, lifeR, thunder;
  };
  Out run();

 private:
  struct Bird {
    float wait = 1, t = 0, len = 0, f0 = 0, f1 = 0, trill = 0, pan = .5f, level = 0, ph = 0;
    int left = 0;
  } bird_[3];
  void nextSyllable(Bird& b);
  Noise rnd_{311}, nl_{5}, nr_{6};
  float rush_ = 0, rushT_ = 0, howl_ = 0, howlT_ = 0, rain_ = 0, rainT_ = 0, roof_ = 0, roofT_ = 0;
  float birds_ = 0, birdsT_ = 0, crick_ = 0, crickT_ = 0, crickPh_ = 0, crickClk_ = 0;
  Svf wl_, wr_, wl2_, wr2_, hl_, hr_, rl_, rr_, drop_[3], roofF_[3];
  OnePole gust_, buffet_, rumble_, rumble2_;
  float gustZ_ = 0, dropEnv_ = 0, roofEnv_ = 0;
  int dropI_ = 0, roofI_ = 0;
  float storm_ = 0, thunderWait_ = 9, thunderAge_ = 99, thunderLen_ = 5, crack_ = 0;
};
}  // namespace cr
