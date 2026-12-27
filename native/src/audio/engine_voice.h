// Naturally aspirated engines, synthesised from their firing events. EngineSpec
// holds what differs: cylinder count, firing order across the banks, pipework.
//
// Each cylinder releases a pressure pulse when its exhaust valve opens. The
// pulses travel down header runners of different lengths into one collector per
// bank, resonate in the pipes and radiate from the tailpipes. Pitch, the
// change of tone with load, idle lumpiness and overrun crackle all follow from
// that, so there are no loops to crossfade. Runs at 2x rate to limit aliasing.
#pragma once
#include "dsp.h"
namespace cr {
struct EngineSpec {
  int cyl;
  int bank[12];                           // bank of each cylinder in firing order
  float runner[12];                       // header delay, samples at 96 kHz
  float pipe[2], cross, reflect, reflHz;  // collector: round trip, bank crossover, end reflection
  float brightHz, body;                   // radiation corner, direct low end
  struct Peak {
    float hz, q, gain;
  } peak[3], intake[3];
  float intakeGain, muffLo, muffHi, driveLo, driveHi, gainIdle, gainHi, noise;
  float idle, redline, wobble, lope;  // idle rpm drift, slow idle surge
  float crackle, whineRatio, whine;   // overrun pops; driveline teeth per wheel turn, level
};
const EngineSpec& engineSpec(int car);
class EngineVoice {
 public:
  static constexpr int kCyl = 12, kOver = 2;
  static constexpr float kHi = kRate * kOver;
  struct Out {
    float exL, exR, intake, mech;
  };
  EngineVoice();
  void setCar(int car);
  /// Control-rate update, once per block of n output samples.
  void control(float rpm, float throttle, float wheelHz, float damage, bool shifting, int n);
  Out run();  // one output sample

 private:
  struct Cyl {
    float amp = 0, noise = 0;
    bool open = false;
    Delay<256> runner;
    int len = 100;
  } cyl_[kCyl];
  struct Bank {
    Delay<2048> pipe;
    int len = 560;
    OnePole refl, dc, bright;
    Svf muffler, peak[3];
  } bank_[2];
  void tick(float& l, float& r, float& in);
  Noise rnd_{77};
  const EngineSpec* e_ = nullptr;
  float lope_ = 0, wobble_ = 0, wobbleZ_ = 0;
  float phase_ = 0, rpm_ = 900, rpmT_ = 900, dRpm_ = 0, load_ = 0, loadT_ = 0, dLoad_ = 0;
  float decay_ = 0, noiseAmt_ = 0, gain_ = 1, crackle_ = 0, heat_ = 0, var_ = .05f, drive_ = 1;
  Svf in1_, in2_, in3_, valve_;
  static constexpr int kTaps = 31;
  float fir_[kTaps];
  float hist_[3][64] = {};
  int h_ = 0;
  float whine_ = 0, whineF_ = 0, tick_ = 0, tickEnv_ = 0;
};
}  // namespace cr
