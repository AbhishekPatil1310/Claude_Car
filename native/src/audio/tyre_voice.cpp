#include "tyre_voice.h"
namespace cr {
// Order follows enum Surf: asphalt snow mud sand grass ice rock water.
const TyreVoice::Ground TyreVoice::kGround[8] = {
    {135, .60f, 920, .34f, .4f, .10f, 2200}, {170, .55f, 520, .22f, 30, .55f, 950},
    {105, .95f, 340, .34f, 9, .95f, 260},    {115, .55f, 2500, .26f, 20, .22f, 3000},
    {110, .65f, 1700, .18f, 12, .26f, 1500}, {190, .22f, 3100, .12f, 2, .16f, 3600},
    {125, .80f, 1300, .26f, 24, .85f, 1900}, {180, .70f, 1100, .80f, 16, .75f, 620}};
void TyreVoice::control(const SoundState& s, int n) {
  if (!init_) {
    init_ = true;
    side_[1].n = Noise(23);
    for (int i = 0; i < 4; i++) {
      sq_[i].n = Noise(40 + i * 7);
      sq_[i].j.hz(55);
      sq_[i].a.hz(28);
    }
  }
  float k = slew(.05f, n);
  for (int d = 0; d < 2; d++) {
    Side& o = side_[d];
    Ground t{};
    float contact = 0, slide = 0, paved = 0;
    for (int i = d; i < 4; i += 2) {
      const auto& w = s.w[i];
      const Ground& g = kGround[w.surf & 7];
      t.lowHz += g.lowHz * .5f;
      t.low += g.low * .5f;
      t.midHz += g.midHz * .5f;
      t.mid += g.mid * .5f;
      t.grains += g.grains * .5f;
      t.grain += g.grain * .5f;
      t.grainHz += g.grainHz * .5f;
      if (!w.grounded) continue;
      contact += .5f * std::min(w.load, 1.8f);
      slide += .5f * w.slide;
      if (w.surf == 0) paved += .5f;
    }
    float* a = &o.g.lowHz;
    const float* b = &t.lowHz;
    for (int i = 0; i < 7; i++) a[i] += (b[i] - a[i]) * k;
    float v = s.speed, roll = std::pow(v / 32, 1.35f) * contact,
          loose = (1 - paved) * std::min(slide, 14.f) / 14;
    o.lv = o.g.low * std::min(roll, 2.2f);
    o.mv = o.g.mid * std::min(roll + loose * 1.6f, 2.6f);
    o.hv = s.wet * paved * .34f * std::min(std::pow(v / 28, 1.2f), 1.8f) * contact;
    // Grit scales with ground covered, by rolling or by scrubbing sideways.
    float travel = (v + slide * 1.5f) * contact;
    o.rate = std::min(o.g.grains * travel, 1400.f) / kRate;
    o.gv = o.g.grain * sat(travel / 9 + .12f) * (travel > .15f);
    o.low.set(o.g.lowHz * (1 + v * .006f), .8f);
    o.mid.set(o.g.midHz * (.8f + v * .008f), .9f);
    o.hiss.set(3600, .7f);
    for (int i = 0; i < 3; i++) o.grit[i].set(o.g.grainHz * (i == 0 ? .7f : i == 1 ? 1.f : 1.55f), 1.7f);
  }
  float paved = 0;
  for (auto& w : s.w) paved += w.grounded && w.surf == 0 ? .25f : 0;
  humT_ = s.lugs ? paved * sat(s.speed / 22) * .07f : 0;
  humHz_ = s.speed / (kTau * s.wheelRadius) * s.lugs;
  static const float tune[4] = {1.f, 1.06f, .90f, .955f};
  for (int i = 0; i < 4; i++) {
    const auto& w = s.w[i];
    Squeal& q = sq_[i];
    // Rubber only sings on dry tarmac; water lubricates it into a hiss.
    float on = w.grounded && w.surf == 0 ? 1.f - .85f * s.wet : 0;
    q.target = on * smooth(.92f, 1.9f, w.slip) * smooth(1.2f, 6.5f, w.slide) * std::min(w.load, 1.35f);
    q.lock += ((w.locked ? 1.f : 0.f) - q.lock) * k;
    float f = (640 + 15 * std::min(w.slide, 16.f) - 70 * (w.load - 1)) * tune[i] * (1 - .28f * q.lock);
    q.hz += (f - q.hz) * k;
    q.body.set(q.hz * 1.9f, 1.4f);
  }
}
void TyreVoice::run(float& l, float& r) {
  float out[2];
  for (int d = 0; d < 2; d++) {
    Side& o = side_[d];
    constexpr float k = .0012f;
    o.lvS += (o.lv - o.lvS) * k;
    o.mvS += (o.mv - o.mvS) * k;
    o.hvS += (o.hv - o.hvS) * k;
    o.gvS += (o.gv - o.gvS) * k;
    float w = o.n.bi(), y = o.low.lp(w) * o.lvS * 2.4f + o.mid.bp(w) * o.mvS + o.hiss.bp(o.n.bi()) * o.hvS;
    float g[3] = {};
    if (o.n.uni() < o.rate) {
      o.which = int(o.n.next() % 3u);
      float a = o.n.uni();
      o.env = .25f + a * a * 1.3f;  // many small, few large
    }
    o.env *= .9925f;
    g[o.which] = o.n.bi() * o.env;
    for (int i = 0; i < 3; i++) y += o.grit[i].bp(g[i]) * o.gvS * 1.5f;
    out[d] = y;
  }
  for (int i = 0; i < 4; i++) {
    Squeal& q = sq_[i];
    q.amp += (q.target - q.amp) * (q.target > q.amp ? .0009f : .0005f);
    if (q.amp < 1e-4f) continue;
    // Stick-slip: a pitched buzz whose frequency and level never sit still.
    float n = q.n.bi(), j = q.j.lp(n), a = 1 + 5.f * q.a.lp(q.n.bi());
    q.ph += q.hz * (1 + j * 1.3f) / kRate;
    q.ph -= std::floor(q.ph);
    float p = kTau * q.ph;
    float tone = std::sin(p) + .55f * std::sin(2 * p + .6f) + .34f * std::sin(3 * p) + .16f * std::sin(5 * p);
    float y = q.amp * sat(a) * (tone * .20f * (1 - .5f * q.lock) + q.body.bp(n) * (.5f + .6f * q.lock));
    out[i & 1] += y * .8f;
    out[1 - (i & 1)] += y * .25f;
  }
  hum_ += (humT_ - hum_) * .0005f;
  if (hum_ > 1e-4f) {
    humPh_ += humHz_ / kRate;
    humPh_ -= std::floor(humPh_);
    float p = kTau * humPh_,
          y = std::sin(p + .8f * std::sin(p * .5f)) + .4f * std::sin(2 * p) + .2f * std::sin(3 * p);
    y *= hum_ * (.75f + .5f * side_[0].n.uni());
    out[0] += y;
    out[1] += y;
  }
  l = out[0];
  r = out[1];
}
}  // namespace cr
