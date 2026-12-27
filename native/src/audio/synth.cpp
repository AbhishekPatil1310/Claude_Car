#include "synth.h"
#include "../sim/sim.h"
#if defined(__SSE__)
#include <xmmintrin.h>
#endif
namespace cr {
Reverb::Reverb() {}
static const int kVerbLen[8] = {1433, 1801, 2251, 2719, 3203, 3821, 4507, 5231};
void Reverb::control(float t60, float hz) {
  for (int i = 0; i < 8; i++) {
    g_[i] = std::pow(10.f, -3 * kVerbLen[i] / (t60 * kRate));
    lp_[i].hz(hz);
  }
}
void Reverb::run(float in, float& l, float& r) {
  float x[8], sum = 0;
  for (int i = 0; i < 8; i++) sum += x[i] = lp_[i].lp(d_[i].at(kVerbLen[i])) * g_[i];
  l = x[0] + x[2] - x[4] + x[6];
  r = x[1] - x[3] + x[5] + x[7];
  for (int i = 0; i < 8; i++) d_[i].push(x[i] - sum * .25f + in * (i & 1 ? -.35f : .35f));
}
// Columns: exhaust intake mech tyre wind rain body life cabinHz cabin.
const Synth::Mix Synth::kMix[5] = {{1.00f, .30f, .10f, .80f, .30f, 1.0f, .8f, 1.0f, 18000, 0},   // chase
                                   {.62f, .85f, .22f, .75f, .75f, 1.0f, 1.f, .8f, 15000, 0},     // hood
                                   {.66f, .30f, .12f, 1.45f, .80f, 1.0f, .9f, .8f, 18000, 0},    // wheel
                                   {.85f, .95f, .30f, .75f, .50f, .55f, 1.2f, .25f, 1900, 1},    // cockpit
                                   {1.00f, .30f, .10f, .80f, .30f, 1.0f, .8f, 1.0f, 18000, 0}};  // photo
Synth::Synth() {
  mix_ = kMix[0];
  clunk_[0].set(165, .09f);
  clunk_[1].set(510, .05f);
  thud_[0].set(74, .17f);
  thud_[1].set(210, .07f);
  static const float f[8] = {197, 341, 523, 787, 1163, 1709, 2531, 3389};
  for (int i = 0; i < 8; i++) metal_[i].set(f[i], .42f - .038f * i);
  crunchF_.set(900, .7f);
  glass_.set(6200, 1.4f);
  scr_[0].set(1150, 7);
  scr_[1].set(2380, 9);
  scr_[2].set(3900, 6);
  scrMod_.hz(45);
  hornF_.set(1500, .9f);
  boom_.set(92, 1.3f);
  for (auto& d : dc_) d.hz(18);
}
void Synth::events(const SoundState& s) {
  if (!primed_ || s.teleports != last_.teleports) {
    primed_ = true;
    last_ = s;
    return;
  }
  if (s.gear != last_.gear) {
    shift_ = s.shiftTime + .02f;
    clunk_[0].hit(.35f);
    clunk_[1].hit(.22f);
    clickEnv_ = .25f;
  }
  if (s.impacts != last_.impacts && impactCool_ <= 0 && s.impactSpeed > 1) {
    float a = sat((s.impactSpeed - .6f) / 14), e = std::sqrt(a);
    impactCool_ = .07f;
    metalPan_ = .5f + .35f * s.impactSide;
    thud_[0].hit(1.3f * e);
    thud_[1].hit(.8f * e);
    for (int i = 0; i < 8; i++) metal_[i].hit(e * a * rnd_.range(.08f, .34f) + .03f * e);
    crunch_ = std::max(crunch_, 1.7f * e);
    crunchK_ = 1 - 1 / (kRate * (.03f + .16f * a));
    if (a > .4f) debris_ = std::max(debris_, a);
  }
  if (thumpCool_ <= 0)
    for (auto& w : s.w)
      if (w.grounded && w.compVel > .75f) {
        float a = std::min((w.compVel - .6f) * .28f, .55f);
        thud_[0].hit(a);
        thud_[1].hit(a * .7f);
        thumpCool_ = .09f;
        break;
      }
  if (s.checkpoint != last_.checkpoint) {
    bool lap = s.checkpoint < last_.checkpoint;
    static const float hz[2][3] = {{880, 1318.5f, 0}, {880, 1108.7f, 1760}};
    for (int i = 0; i < 3; i++) {
      chimeHz_[i] = hz[lap][i];
      chimeWait_[i] = chimeHz_[i] > 0 ? .11f * i : -1;
    }
  }
  last_ = s;
}
void Synth::render(float* out, int n, const SoundState& s) {
#if defined(__SSE__)
  unsigned csr = _mm_getcsr();
  _mm_setcsr(csr | 0x8040);  // flush denormals from decaying filters
#endif
  if (s.car != car_id_) engine_.setCar(car_id_ = s.car);
  events(s);
  for (int i = 0; i < n; i += 32) block(out + i * 2, std::min(32, n - i), s);
#if defined(__SSE__)
  _mm_setcsr(csr);
#endif
}
void Synth::block(float* out, int n, const SoundState& s) {
  float sec = n / kRate;
  shift_ -= sec;
  impactCool_ -= sec;
  thumpCool_ -= sec;
  const Mix& t = kMix[std::max(0, std::min(4, s.camera))];
  {
    float k = slew(.06f, n), *a = &mix_.exhaust;
    const float* b = &t.exhaust;
    for (size_t i = 0; i < sizeof(Mix) / sizeof(float); i++) a[i] += (b[i] - a[i]) * k;
  }
  bool cabin = t.cabin > .5f;
  tunnel_ += (s.tunnel - tunnel_) * slew(.18f, n);
  wet_ = mixf(.035f + .05f * s.forest, .75f, tunnel_) * (1 - .45f * mix_.cabin);
  verb_.control(mixf(.7f, 2.4f, tunnel_), mixf(2200, 4800, tunnel_));
  engine_.control(s.rpm, s.throttle, s.speed / (kTau * s.wheelRadius), s.damage, shift_ > 0, n);
  tyre_.control(s, n);
  amb_.control(s, cabin, n);
  for (auto& c : cab_) c.set(mix_.cabinHz, .7f);
  for (int i = 0; i < 3; i++)
    if (chimeWait_[i] >= 0 && (chimeWait_[i] -= sec) < 0) {
      chime_[i].set(chimeHz_[i], .55f);
      chime_[i].hit(.13f);
      chimeWait_[i] = -1;
    }
  scrapeT_ = s.paused ? 0 : smooth(.8f, 14, s.scrape);
  hornT_ = s.horn && !s.paused ? 1 : 0;
  float carT = s.paused ? 0 : 1, vol = s.volume * s.volume, kc = slew(.05f), km = slew(.04f);
  for (int i = 0; i < n; i++) {
    car_ += (carT - car_) * kc;
    master_ += (vol - master_) * km;
    auto e = engine_.run();
    float tl, tr;
    tyre_.run(tl, tr);
    auto a = amb_.run();
    float w = rnd_.bi(), w2 = rnd_.bi();
    // Body: impacts, scraping, suspension, gearbox.
    float knock = thud_[0].run() + thud_[1].run() * .7f;
    float clunk = clunk_[0].run() + clunk_[1].run();
    clickEnv_ *= .996f;
    clunk += w * clickEnv_ * .3f;
    float metal = 0;
    for (auto& m : metal_) metal += m.run();
    crunch_ *= crunchK_;
    metal += crunchF_.bp(w) * crunch_;
    if (debris_ > 1e-3f) {
      debris_ *= .99995f;
      if (rnd_.uni() < debris_ * .004f) clickEnv_ = std::max(clickEnv_, .3f * debris_);
      metal += glass_.bp(w2) * debris_ * debris_ * .22f;
    }
    scrape_ += (scrapeT_ - scrape_) * .002f;
    if (scrape_ > 1e-3f) {
      float m = sat(.55f + scrMod_.lp(w2) * 9);
      metal += (scr_[0].bp(w) + scr_[1].bp(w) * .9f + scr_[2].bp(w) * .6f + w * .05f) * m * scrape_ * 1.1f;
    }
    horn_ += (hornT_ - horn_) * .0015f;
    float horn = 0;
    if (horn_ > 1e-3f) {
      static const float hz[2] = {415, 522};
      for (int k = 0; k < 2; k++) {
        hornPh_[k] += hz[k] / kRate;
        hornPh_[k] -= std::floor(hornPh_[k]);
        float p = kTau * hornPh_[k];
        for (int h = 1; h <= 7; h++) horn += std::sin(p * h) / (h * .7f + .3f);
      }
      horn = std::tanh(hornF_.lp(horn) * .5f) * horn_ * .20f;
    }
    // Outside the car, then through the bodywork when the camera is inside.
    float ex = .30f * mix_.exhaust, in = .34f * mix_.intake * e.intake, ty = .34f * mix_.tyre;
    float mt = metal * .42f * mix_.body;
    float L = e.exL * ex + in + tl * ty + mt * (1 - metalPan_) * 1.5f + horn;
    float R = e.exR * ex + in + tr * ty + mt * metalPan_ * 1.5f + horn;
    float send = (L + R) * .5f * car_;
    L = L * car_ + a.windL * mix_.wind * .55f + a.rainL * mix_.rain + a.lifeL * mix_.life + a.thunder * .55f;
    R = R * car_ + a.windR * mix_.wind * .55f + a.rainR * mix_.rain + a.lifeR * mix_.life + a.thunder * .55f;
    float rl, rr;
    verb_.run(send + (a.lifeL + a.lifeR) * 1.5f, rl, rr);
    L += rl * wet_ * 1.7f;
    R += rr * wet_ * 1.7f;
    if (mix_.cabin > .002f) {
      float c = mix_.cabin, b = boom_.bp((L + R) * .5f) * .7f * c;
      L = mixf(L, cab_[0].lp(L) * 1.15f + L * .10f, c) + b;
      R = mixf(R, cab_[1].lp(R) * 1.15f + R * .10f, c) + b;
    }
    // Structure-borne sound reaches the listener directly.
    float direct =
        (knock * .42f * mix_.body + clunk * (.10f + .22f * mix_.cabin) + e.mech * .10f * mix_.mech) * car_ +
        a.roof * .55f;
    float ui = (chime_[0].run() + chime_[1].run() + chime_[2].run());
    L = dc_[0].hp((L + direct + ui) * master_ * 2.f);
    R = dc_[1].hp((R + direct + ui) * master_ * 2.f);
    // Peak limiter, then a soft ceiling for whatever its attack lets through.
    float p = std::max(std::fabs(L), std::fabs(R));
    limit_ += (p - limit_) * (p > limit_ ? .02f : .00015f);
    float g = limit_ > .72f ? .72f / limit_ : 1.f;
    auto ceil = [](float x) {
      float m = std::fabs(x);
      return m < .75f ? x : std::copysign(.75f + .23f * std::tanh((m - .75f) / .23f), x);
    };
    out[i * 2] = ceil(L * g);
    out[i * 2 + 1] = ceil(R * g);
  }
}
}  // namespace cr
