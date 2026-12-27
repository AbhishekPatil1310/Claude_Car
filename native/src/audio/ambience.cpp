#include "ambience.h"
namespace cr {
Ambience::Ambience() {
  gust_.hz(.35f);
  buffet_.hz(5);
  rumble_.hz(85);
  rumble2_.hz(120);
  rl_.set(5200, .55f);
  rr_.set(4700, .55f);
  static const float d[3] = {2300, 3600, 5400}, f[3] = {240, 410, 780};
  for (int i = 0; i < 3; i++) {
    drop_[i].set(d[i], 5);
    roofF_[i].set(f[i], 3.5f);
  }
  for (int i = 0; i < 3; i++) bird_[i].wait = .6f + i * 2.1f;
}
void Ambience::control(const SoundState& s, bool cabin, int n) {
  float v = s.paused ? 0 : s.speed, k = slew(.15f, n), open = 1 - .92f * s.tunnel;
  auto go = [&](float& a, float t) { a += (t - a) * k; };
  go(rushT_, std::pow(v / 55, 2.1f));
  go(howlT_, (.05f + .30f * s.storm + .10f * s.snow) * open);
  float rain = s.precip * s.wet / (s.wet + s.snow + .01f);
  go(rainT_, rain * open * (1 + .5f * sat(v / 40)));
  go(roofT_, cabin ? rainT_ : 0);
  float calm = sat(1 - v / 16) * (1 - s.storm) * (1 - s.snow) * open;
  go(birdsT_, calm * s.daylight * (.15f + .85f * s.forest));
  go(crickT_, calm * (1 - s.daylight));
  storm_ = s.storm * rain;
  float f = 170 + v * 7;
  wl_.set(f, .7f);
  wr_.set(f * 1.12f, .7f);
  wl2_.set(700 + v * 26, .6f);
  wr2_.set(760 + v * 25, .6f);
  float h = 330 + 420 * gustZ_;
  hl_.set(std::max(120.f, h), 3.2f);
  hr_.set(std::max(120.f, h * 1.17f), 3.2f);
}
void Ambience::nextSyllable(Bird& b) {
  if (b.left <= 0) {  // new phrase
    b.left = 2 + int(rnd_.next() % 7u);
    b.pan = rnd_.range(.08f, .92f);
    b.level = rnd_.range(.25f, 1.f);
    b.f0 = rnd_.range(2600, 5200);
    b.f1 = b.f0 * rnd_.range(.72f, 1.35f);
    b.trill = rnd_.uni() < .35f ? rnd_.range(18, 34) : 0;
    b.len = rnd_.range(.05f, .16f);
  }
  b.t = 0;
  b.left--;
  b.wait = b.len + (b.left > 0 ? b.len * rnd_.range(.5f, 1.1f) : rnd_.range(1.5f, 7.f));
}
Ambience::Out Ambience::run() {
  Out o{};
  constexpr float k = .0008f, dt = 1 / kRate;
  rush_ += (rushT_ - rush_) * k;
  howl_ += (howlT_ - howl_) * k;
  rain_ += (rainT_ - rain_) * k;
  roof_ += (roofT_ - roof_) * k;
  birds_ += (birdsT_ - birds_) * k;
  crick_ += (crickT_ - crick_) * k;
  float a = nl_.bi(), b = nr_.bi();
  gustZ_ = clampf(gust_.lp(a) * 190, -.6f, 1.f);
  float buf = 1 + clampf(buffet_.lp(b) * 26, -.6f, .8f);
  o.windL = (wl_.lp(a) * 1.1f + wl2_.bp(a) * .34f) * rush_ * buf + hl_.bp(a) * howl_ * (1 + gustZ_);
  o.windR = (wr_.lp(b) * 1.1f + wr2_.bp(b) * .34f) * rush_ * buf + hr_.bp(b) * howl_ * (1 + gustZ_);
  if (rain_ > 1e-4f) {
    o.rainL = rl_.bp(nl_.bi()) * rain_ * .11f;
    o.rainR = rr_.bp(nr_.bi()) * rain_ * .11f;
    if (rnd_.uni() < 420 * dt) {
      dropI_ = int(rnd_.next() % 3u);
      dropEnv_ = rnd_.uni() * rnd_.uni();
    }
    dropEnv_ *= .985f;
    for (int i = 0; i < 3; i++) {
      float d = drop_[i].bp(i == dropI_ ? a * dropEnv_ : 0) * rain_;
      o.rainL += d * (.4f + .3f * i);
      o.rainR += d * (1.f - .3f * i);
    }
    if (rnd_.uni() < 260 * dt) {
      roofI_ = int(rnd_.next() % 3u);
      roofEnv_ = .2f + rnd_.uni() * rnd_.uni() * 1.4f;
    }
    roofEnv_ *= .990f;
    for (int i = 0; i < 3; i++) o.roof += roofF_[i].bp(i == roofI_ ? b * roofEnv_ : 0) * roof_ * 1.3f;
  }
  if (storm_ > .4f || thunderAge_ < thunderLen_) {
    thunderWait_ -= dt;
    if (thunderWait_ <= 0) {
      thunderWait_ = rnd_.range(16, 45);
      thunderAge_ = 0;
      thunderLen_ = rnd_.range(4, 8);
      crack_ = rnd_.uni();
    }
    if (thunderAge_ < thunderLen_) {
      thunderAge_ += dt;
      // Distant strikes roll: overlapping swells over a decaying tail.
      float t = thunderAge_, e = smooth(0, .12f + .3f * (1 - crack_), t) * std::exp(-t * 4.2f / thunderLen_);
      e *= .6f + .4f * std::sin(t * 5.1f + crack_ * 6) * std::sin(t * 2.3f);
      o.thunder = rumble2_.lp(rumble_.lp(a)) * e * 8 * (.45f + .55f * crack_);
    }
  }
  if (birds_ > 1e-3f)
    for (auto& q : bird_) {
      q.wait -= dt;
      if (q.wait <= 0) nextSyllable(q);
      if (q.t < q.len) {
        float u = q.t / q.len;
        float f = mixf(q.f0, q.f1, u) * (1 + (q.trill > 0 ? .06f * std::sin(kTau * q.trill * q.t) : 0));
        q.ph += f * dt;
        q.ph -= std::floor(q.ph);
        float e = std::sin(kPi * u), y = (std::sin(kTau * q.ph) + .12f * std::sin(2 * kTau * q.ph)) * e * e;
        y *= q.level * birds_ * .05f;
        o.lifeL += y * (1 - q.pan);
        o.lifeR += y * q.pan;
        q.t += dt;
      }
    }
  if (crick_ > 1e-3f) {
    // Three short pulses, a rest, repeat; two insects slightly apart.
    crickClk_ += dt;
    if (crickClk_ > 4.6f) crickClk_ -= 4.6f;
    crickPh_ += 4350 * dt;
    crickPh_ -= std::floor(crickPh_);
    auto pulse = [](float t, float period) {
      t = std::fmod(t, period);
      if (t > .105f) return 0.f;
      float u = std::fmod(t, .035f) / .024f;
      return u < 1 ? std::sin(kPi * u) : 0.f;
    };
    o.lifeL += std::sin(kTau * crickPh_) * pulse(crickClk_, .46f) * crick_ * .030f;
    o.lifeR += std::sin(kTau * crickPh_ * 1.f + 1) * pulse(crickClk_ + .2f, .575f) * crick_ * .024f;
  }
  return o;
}
}  // namespace cr
