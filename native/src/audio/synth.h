// Mixes every voice for the current camera. Pure DSP: no device, no locks, no
// allocation, so the same code runs live, in tests and in tools/sound_render.
#pragma once
#include "ambience.h"
#include "engine_voice.h"
#include "tyre_voice.h"
namespace cr {
/// Eight-line feedback delay network. Short and faint outdoors, long and
/// bright inside a tunnel.
class Reverb {
 public:
  Reverb();
  void control(float t60, float dampHz);
  void run(float in, float& l, float& r);

 private:
  Delay<8192> d_[8];
  OnePole lp_[8];
  float g_[8] = {};
};
class Synth {
 public:
  Synth();
  /// Renders n interleaved stereo frames, peak below 1.
  void render(float* out, int n, const SoundState& s);

 private:
  void events(const SoundState& s);
  void block(float* out, int n, const SoundState& s);
  EngineVoice engine_;
  TyreVoice tyre_;
  Ambience amb_;
  Reverb verb_;
  Noise rnd_{901};
  struct Mix {  // listener perspective
    float exhaust, intake, mech, tyre, wind, rain, body, life, cabinHz, cabin;
  } mix_{};
  static const Mix kMix[5];
  bool primed_ = false;
  int car_id_ = 0;
  SoundState last_;
  float car_ = 0, master_ = 0, tunnel_ = 0, wet_ = 0, horn_ = 0, hornT_ = 0, hornPh_[2] = {};
  float shift_ = 0;  // seconds left of the gear-change window
  Mode clunk_[2], thud_[2], metal_[8], chime_[3];
  float metalPan_ = .5f, crunch_ = 0, crunchK_ = .999f, debris_ = 0, scrape_ = 0, scrapeT_ = 0, clickEnv_ = 0;
  float impactCool_ = 0, thumpCool_ = 0, chimeWait_[3] = {-1, -1, -1}, chimeHz_[3] = {};
  Svf crunchF_, glass_, scr_[3], hornF_, cab_[2], boom_;
  OnePole scrMod_, dc_[2];
  float limit_ = 0;
};
}  // namespace cr
