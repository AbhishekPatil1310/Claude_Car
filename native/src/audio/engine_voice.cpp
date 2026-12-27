#include "engine_voice.h"
namespace cr {
const EngineSpec& engineSpec(int car) {
  static const EngineSpec k[3] = {
      // 72-degree V10: even firing, banks alternate; unequal headers add the half orders.
      {10,
       {0, 1, 0, 1, 0, 1, 0, 1, 0, 1},
       {98, 131, 112, 104, 139, 121, 93, 146, 126, 109},
       {548, 601},
       .22f,
       .58f,
       2600,
       420,
       .30f,
       {{123, 1.6f, .55f}, {442, 2.2f, .45f}, {1430, 1.8f, .5f}},
       {{230, 2.6f, 1.f}, {560, 3.2f, 1.3f}, {1250, 2.2f, 1.1f}},
       1,
       1300,
       9000,
       1.4f,
       2.8f,
       .95f,
       .60f,
       1,
       900,
       8200,
       0,
       0,
       1,
       86,
       1},
      // Flat-plane V8: each bank fires evenly, like two fours. Near-equal headers
      // and short open pipes keep it hard, high and raspy.
      {8,
       {0, 1, 0, 1, 0, 1, 0, 1},
       {116, 119, 114, 121, 118, 115, 120, 117},
       {322, 349},
       .34f,
       .66f,
       5200,
       760,
       .20f,
       {{205, 1.8f, .40f}, {840, 2.6f, .75f}, {2450, 2.0f, .80f}},
       {{330, 3.0f, 1.2f}, {810, 3.4f, 1.5f}, {1850, 2.4f, 1.2f}},
       1.7f,
       2300,
       13000,
       1.9f,
       3.8f,
       .80f,
       .46f,
       1.25f,
       1000,
       8500,
       .006f,
       .10f,
       1.7f,
       124,
       3.2f},
      // Cross-plane big-block, firing 1-8-4-3-6-5-7-2: each bank fires at uneven
      // gaps, which is the burble. Long pipes, mufflers, a big cam that lopes.
      {8,
       {0, 1, 1, 0, 1, 0, 0, 1},
       {84, 163, 128, 109, 188, 141, 97, 172},
       {1010, 1090},
       .10f,
       .50f,
       1300,
       210,
       .62f,
       {{92, 1.5f, .95f}, {186, 1.7f, .75f}, {470, 1.6f, .40f}},
       {{135, 2.4f, 1.6f}, {290, 2.8f, 1.5f}, {640, 2.0f, .8f}},
       1.5f,
       850,
       4200,
       1.5f,
       3.0f,
       0.90f, .33f, .8f, 750,
       6000,
       .030f,
       .42f,
       .8f,
       39,
       .45f}};
  return k[car < 0 || car > 2 ? 0 : car];
}
EngineVoice::EngineVoice() {
  setCar(0);
  valve_.set(4200, 1.6f);
  float sum = 0;
  for (int i = 0; i < kTaps; i++) {
    float x = i - (kTaps - 1) * .5f, w = .5f + .5f * std::cos(kTau * x / (kTaps + 1));
    sum += fir_[i] = w * (x == 0 ? 1.f : std::sin(kTau * .23f * x) / (kTau * .23f * x));
  }
  for (float& f : fir_) f /= sum;
}
void EngineVoice::setCar(int car) {
  e_ = &engineSpec(car);
  for (int i = 0; i < e_->cyl; i++) cyl_[i].len = int(e_->runner[i]);
  for (int b = 0; b < 2; b++) {
    float d = b ? 1.03f : .97f;  // the banks never match exactly
    bank_[b].len = int(e_->pipe[b]);
    bank_[b].refl.hz(e_->reflHz, kHi);
    bank_[b].dc.hz(28, kHi);
    bank_[b].bright.hz(e_->brightHz, kHi);
    for (int i = 0; i < 3; i++) bank_[b].peak[i].set(e_->peak[i].hz * d, e_->peak[i].q, kHi);
  }
  Svf* in[3] = {&in1_, &in2_, &in3_};
  for (int i = 0; i < 3; i++) in[i]->set(e_->intake[i].hz, e_->intake[i].q, kHi);
  heat_ = crackle_ = 0;
  phase_ = 0;
}
void EngineVoice::control(float rpm, float thr, float wheelHz, float damage, bool shifting, int n) {
  rpmT_ += (rpm - rpmT_) * slew(.012f, n);
  loadT_ += (thr - loadT_) * slew(thr > loadT_ ? .025f : .014f, n);
  dRpm_ = (rpmT_ - rpm_) / (n * kOver);
  dLoad_ = (loadT_ - load_) / (n * kOver);
  float r = sat((rpmT_ - e_->idle) / (e_->redline - e_->idle)), l = loadT_;
  // A cammy idle hunts: revs drift and whole cycles come through weak.
  float idling = sat(1 - l * 3) * sat(1 - r * 5);
  wobbleZ_ += (rnd_.bi() - wobbleZ_) * slew(.09f, n);
  wobble_ = 1 + e_->wobble * idling * clampf(wobbleZ_ * 6, -1, 1);
  lope_ = e_->lope * idling;
  // Blowdown takes a fixed time, so it spans more crank angle as revs rise.
  decay_ = 1 / (16 + 20 * r);
  noiseAmt_ = (.10f + .13f * l + .06f * r) * e_->noise;
  var_ = mixf(.30f, .07f, sat(l * 1.6f + r * .8f)) + damage * .35f;
  // Unburnt fuel: running hard fills the pipes, lifting off lights it.
  heat_ += ((l > .5f && r > .35f ? 1.f : 0.f) - heat_) * slew(l > .5f ? .35f : .9f, n);
  crackle_ = l < .12f && r > .23f ? heat_ * e_->crackle * (shifting ? .38f : .13f) * sat(r * 2.5f) : 0;
  // The exhaust valve opens with load and revs; closed, it mutes the top end.
  float open = sat(l * .75f + r * .55f);
  for (auto& b : bank_) b.muffler.set(mixf(e_->muffLo, e_->muffHi, open * open), .75f, kHi);
  // Radiated power climbs steeply with revs; the ear (and the mix) needs less.
  gain_ = mixf(e_->gainIdle, e_->gainHi, r) * mixf(mixf(1.f, .75f, sat(r * 4)), 1.f, std::pow(l, .45f));
  drive_ = mixf(e_->driveLo, e_->driveHi, l * (.4f + .6f * r));
  whineF_ = wheelHz * e_->whineRatio;  // gear tooth mesh
}
void EngineVoice::tick(float& L, float& R, float& in) {
  rpm_ += dRpm_;
  load_ += dLoad_;
  phase_ += rpm_ * wobble_ * 6 / kHi;  // crank degrees
  if (phase_ >= 720) phase_ -= 720;
  float bank[2] = {}, suck = 0;
  const float gap = 720.f / e_->cyl;
  for (int i = 0; i < e_->cyl; i++) {
    Cyl& c = cyl_[i];
    float th = phase_ - i * gap;
    if (th < 0) th += 720;
    float flow = 0;
    if (th < 250) {
      if (!c.open) {
        c.open = true;
        c.amp = mixf(mixf(.62f, .36f, sat((rpm_ - e_->idle * 1.1f) / 1800)), 1.f, load_) *
                (1 + var_ * rnd_.bi()) * (1 - lope_ * rnd_.uni() * (i & 2 ? 1.3f : .6f));
        c.noise = noiseAmt_;
        if (rnd_.uni() < crackle_) {
          c.amp = rnd_.range(1.3f, 3.4f);
          c.noise = .9f;
        }
      }
      float rise = th < 9 ? smooth(0, 9, th) : 1.f;
      flow = c.amp * (rise * std::exp(-th * decay_) + .16f * std::sin(th * (kPi / 250)));
      flow *= 1 + c.noise * rnd_.bi();
    } else
      c.open = false;
    c.runner.push(flow);
    bank[e_->bank[i]] += c.runner.at(c.len);
    float ti = th - 350;  // intake stroke follows the exhaust stroke
    if (ti > 0 && ti < 235) suck += std::sin(ti * (kPi / 235)) * (1 + .22f * rnd_.bi());
  }
  float y[2];
  for (int b = 0; b < 2; b++) {
    Bank& k = bank_[b];
    // Open pipe end reflects inverted and loses treble on every pass.
    float p = bank[b] + e_->cross * bank[1 - b] - e_->reflect * k.refl.lp(k.pipe.at(k.len));
    k.pipe.push(p);
    float ac = k.dc.hp(p);
    float v = k.bright.hp(ac) * 1.15f + ac * e_->body;  // radiation favours fast changes
    v = k.muffler.lp(v);
    v += e_->peak[0].gain * k.peak[0].bp(ac) + e_->peak[1].gain * k.peak[1].bp(v) +
         e_->peak[2].gain * k.peak[2].bp(v);
    y[b] = std::tanh(v * drive_ * .55f) * gain_;
  }
  L = y[0] * .8f + y[1] * .45f;
  R = y[1] * .8f + y[0] * .45f;
  float a = suck * (.05f + .95f * load_ * load_) * .3f;
  in = std::tanh(
      (in1_.bp(a) * e_->intake[0].gain + in2_.bp(a) * e_->intake[1].gain + in3_.bp(a) * e_->intake[2].gain) *
      e_->intakeGain);
}
EngineVoice::Out EngineVoice::run() {
  for (int o = 0; o < kOver; o++) {
    h_ = (h_ + 1) & 63;
    tick(hist_[0][h_], hist_[1][h_], hist_[2][h_]);
  }
  float y[3] = {};
  for (int c = 0; c < 3; c++)
    for (int i = 0; i < kTaps; i++) y[c] += fir_[i] * hist_[c][(h_ - i) & 63];
  // Valve train ticks and driveline whine.
  tick_ += rpm_ / 120 * e_->cyl / kRate;
  if (tick_ >= 1) {
    tick_ -= 1;
    tickEnv_ = rnd_.range(.6f, 1.f);
  }
  tickEnv_ *= .985f;
  whine_ += whineF_ / kRate;
  whine_ -= std::floor(whine_);
  float audible = sat((7000 - whineF_) / 2000) * sat(whineF_ / 300);
  float m = valve_.bp(rnd_.bi() * tickEnv_) * (.3f + rpm_ / 9000) +
            audible * e_->whine * (.05f + .13f * load_) *
                (std::sin(kTau * whine_) + .3f * std::sin(2 * kTau * whine_));
  return {y[0], y[1], y[2], m};
}
}  // namespace cr
