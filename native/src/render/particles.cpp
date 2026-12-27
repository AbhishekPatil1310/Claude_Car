#include "particles.h"
namespace cr {
Particles::Particles() {
  p_.reserve(kMax);
  gpu_.reserve(kMax);
  order_.reserve(kMax);
}
void Particles::add(const P& q) {
  if (int(p_.size()) < kMax)
    p_.push_back(q);
  else {
    p_[next_] = q;
    next_ = (next_ + 1) % kMax;
  }
}
void Particles::update(const Snapshot& s, const World& w, vec3 eye, vec3 wind, float wet, float, float dt) {
  dt = std::min(dt, .05f);
  auto rv = [&](float a) { return vec3{r_.range(-a, a), r_.range(-a, a), r_.range(-a, a)}; };
  vec3 f = rotate(s.rot, {0, 0, 1}), up = rotate(s.rot, {0, 1, 0});
  float sp = length(s.vel);
  const float R = vehicle(s.car).radius;
  for (int i = 0; i < 4; i++) {
    const WheelState& h = s.w[i];
    if (!h.grounded) continue;
    float slipV = std::fabs(h.omega * R - dot(s.vel, f)), act = sat(h.slip - .6f), rate = 0;
    vec3 at = h.contact + f * -.18f + up * .05f, thrown = f * (-h.omega * R * .22f + dot(s.vel, f) * .55f);
    P q{};
    q.seed = r_.f() * .999f;
    q.drag = 1.6f;
    q.kind = 0;
    float clod = 0;
    vec3 clodCol;
    switch (h.surf) {
      case Surf::Asphalt:
        if (wet > .3f) {
          rate = sat((sp - 5) / 28) * 95 * wet;
          q.kind = 1;
          q.col = {.72f, .75f, .78f};
          q.size = .10f;
          q.grow = 1.9f;
          q.max = .75f;
          q.alpha = .13f;
          q.grav = 1.2f;
          clod = rate * .8f;
          clodCol = {.8f, .84f, .88f};
        } else if (slipV > 2 && h.slip > 1.3f) {
          rate = std::min(55.f, slipV * 6) * sat(h.load / 4000);
          q.col = {.82f, .82f, .84f};
          q.size = .16f;
          q.grow = 1.5f;
          q.max = 1.9f;
          q.alpha = .15f;
          q.grav = -.35f;
        }
        break;
      case Surf::Snow:
      case Surf::Ice:
        rate =
            (sat(sp / 22) * 60 + act * 70 + std::min(slipV, 12.f) * 5) * (h.surf == Surf::Ice ? .35f : 1.f);
        q.kind = 1;
        q.col = {.93f, .95f, .98f};
        q.size = .13f;
        q.grow = 1.5f;
        q.max = 1.3f;
        q.alpha = .20f;
        q.grav = .9f;
        clod = rate * .5f;
        clodCol = {.95f, .96f, 1.f};
        break;
      case Surf::Mud:
        rate = wet > .4f ? 8 : sat(sp / 20) * 34 + act * 22;
        q.col = {.27f, .20f, .13f};
        q.size = .18f;
        q.grow = 1.4f;
        q.max = 1.7f;
        q.alpha = .13f;
        q.grav = -.05f;
        clod = sat(sp / 14) * 22 + act * 55;
        clodCol = {.09f, .06f, .035f};
        break;
      case Surf::Sand:
        rate = sat(sp / 18) * 60 + act * 60;
        q.col = {.62f, .49f, .32f};
        q.size = .20f;
        q.grow = 1.9f;
        q.max = 2.4f;
        q.alpha = .17f;
        q.grav = .05f;
        clod = act * 60 + 10 * sat(sp / 15);
        clodCol = {.55f, .42f, .26f};
        break;
      case Surf::Grass:
        rate = act * 22 + sat(sp / 30) * 9;
        q.col = {.24f, .19f, .12f};
        q.size = .15f;
        q.grow = 1.1f;
        q.max = 1.2f;
        q.alpha = .10f;
        clod = act * 45;
        clodCol = {.07f, .06f, .025f};
        break;
      case Surf::Rock:
        rate = act * 25 + sat(sp / 20) * 14;
        q.col = {.42f, .39f, .35f};
        q.size = .15f;
        q.grow = 1.2f;
        q.max = 1.3f;
        q.alpha = .12f;
        break;
      default:
        break;
    }
    if (h.contact.y < kWaterLevel) {
      rate = sat(sp / 6) * 80;
      q.kind = 1;
      q.col = {.75f, .82f, .86f};
      q.size = .2f;
      q.grow = 1.4f;
      q.max = .8f;
      q.alpha = .22f;
      q.grav = 4;
      clod = rate;
      clodCol = {.8f, .86f, .9f};
    }
    acc_[i] += (rate + clod) * dt;
    float share = rate + clod > 0 ? clod / (rate + clod) : 0;
    while (acc_[i] >= 1) {
      acc_[i] -= 1;
      P e = q;
      e.seed = r_.f() * .999f;
      e.p = at + rv(.10f) + vec3{0, .05f, 0} - s.vel * (dt * r_.f());
      if (r_.f() < share) {
        e.kind = 3;
        e.col = clodCol;
        e.size = r_.range(.004f, .016f) * (h.surf == Surf::Mud ? 1.6f : 1.f);
        e.grow = 0;
        e.max = r_.range(.4f, .9f);
        e.alpha = .85f;
        e.drag = .3f;
        e.grav = 9.8f;
        e.v = thrown * 1.3f + vec3{0, r_.range(1.2f, 3.8f) * (.4f + sat(sp / 20)), 0} + rv(.9f);
      } else {
        e.max *= r_.range(.6f, 1.2f);
        e.v = thrown + vec3{0, r_.range(.3f, 1.3f), 0} + rv(.55f);
        e.size *= r_.range(.7f, 1.4f);
      }
      e.life = 0;
      add(e);
    }
  }
  // Exhaust heat: always-on refractive shimmer plus a faint cold-air plume.
  vec3 pipe = s.pos + rotate(s.rot, {0, .32f, -2.0f});
  ex_ += (16 + 26 * s.throttle) * dt;
  while (ex_ >= 1) {
    ex_ -= 1;
    P e{};
    e.kind = 2;
    e.p = pipe + rotate(s.rot, {r_.f() < .5f ? .42f : -.42f, 0, 0}) + rv(.04f);
    e.v = s.vel * .75f - f * r_.range(1.f, 2.5f) + vec3{0, .35f, 0};
    e.size = .12f;
    e.grow = .55f;
    e.max = .55f;
    e.alpha = .30f + .5f * s.throttle;
    e.drag = 2.5f;
    e.grav = -1.5f;
    e.seed = r_.f() * .999f;
    add(e);
  }
  if (s.sparks != sparks_) {
    int n = std::min<int>(int(s.sparks - sparks_) * 5, 90);
    if (sparks_ || s.time > 1)
      for (int k = 0; k < n; k++) {
        P e{};
        bool ember = r_.f() < .18f;
        e.kind = 4;
        e.p = s.sparkPos + rv(.08f);
        e.v = s.vel * .35f + s.sparkDir * r_.range(.2f, .8f) + rv(2.8f) + vec3{0, 1.6f, 0};
        e.size = ember ? .011f : .006f;
        e.max = ember ? r_.range(1.2f, 2.8f) : r_.range(.2f, .7f);
        e.alpha = 1;
        e.drag = ember ? 1.8f : .5f;
        e.grav = ember ? -.5f : 8;
        e.col = vec3{34, 12.f, 2.6f} * (ember ? .45f : 1.f);
        e.seed = r_.f() * .999f;
        add(e);
      }
    sparks_ = s.sparks;
  }
  (void)w;
  gpu_.clear();
  order_.clear();
  for (size_t i = 0; i < p_.size();) {
    P& q = p_[i];
    q.life += dt;
    if (q.life >= q.max) {
      q = p_.back();
      p_.pop_back();
      continue;
    }
    float k = damp(q.drag, dt);
    q.v += ((q.kind == 4 || q.kind == 3 ? vec3{} : wind * .6f) - q.v) * k;
    q.v.y -= q.grav * dt;
    q.p += q.v * dt;
    q.size += q.grow * dt;
    if (q.kind >= 3 && q.p.y < s.pos.y - .1f && q.v.y < 0 && q.kind == 4 && q.grav > 0) {
      q.v.y *= -.35f;
    }
    vec3 d = q.p - eye;
    order_.push_back({-dot(d, d), int(i)});
    i++;
  }
  std::sort(order_.begin(), order_.end());  // back to front
  for (auto& o : order_) {
    P& q = p_[o.second];
    float t = q.life / q.max, a = q.alpha * (q.kind < 3 ? sat(t * 9) * (1 - t) * (1 - t) : 1 - t * t);
    if (a < .003f) continue;
    vec3 c = q.kind == 4 ? q.col * (1 - t) : q.col;
    gpu_.push_back(
        {{q.p.x, q.p.y, q.p.z, q.size}, {q.v.x, q.v.y, q.v.z, q.kind + q.seed}, {c.x, c.y, c.z, a}});
  }
}
}  // namespace cr
