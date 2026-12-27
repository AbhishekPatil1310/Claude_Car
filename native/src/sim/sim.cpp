// Vehicle dynamics. Runs at a fixed 240 Hz on its own thread; nothing in here
// knows about rendering. Order per tick: input -> drivetrain -> suspension ->
// tyres -> aero/body -> collisions -> integrate -> ruts -> checkpoints.
#include "sim.h"
#include <array>
namespace cr {
namespace {
constexpr float kG = 9.81f;
constexpr float kRads = 2 * kPi / 60;
float solvePeakB(float C) {  // B such that the curve peaks at rho = 1 with E = .25
  float lo = .2f, hi = 40, want = std::tan(std::min(1.55f, kPi / 2 / C));
  for (int i = 0; i < 40; i++) {
    float b = (lo + hi) / 2, v = b - .25f * (b - std::atan(b));
    (v < want ? lo : hi) = b;
  }
  return (lo + hi) / 2;
}
}  // namespace

float magicFormula(float rho, float C) {
  // B is tabulated over C so the hot path has no iteration.
  static const auto table = [] {
    std::array<float, 65> t{};
    for (int i = 0; i <= 64; i++) t[i] = solvePeakB(1.02f + i / 64.f);
    return t;
  }();
  float f = clampf((C - 1.02f) * 64, 0, 63.999f);
  int i = int(f);
  float B = mixf(table[i], table[i + 1], f - i), x = B * rho;
  return std::sin(C * std::atan(x - .25f * (x - std::atan(x))));
}
static float engineTorque(const VehicleSpec& v, float rpm) {
  float f = clampf(rpm / 1000, 0, 8.999f);
  int i = int(f);
  return mixf(v.torque[i], v.torque[i + 1], f - i);
}

Sim::Sim(const World& w) : ground(w), v_(vehicle(0)), world_(w) {
  car = reg.create();
  RigidBody b;
  reg.add(car, b);
  reg.add(car, Controls{});
  reg.add(car, Drivetrain{});
  reg.add(car, Damage{});
  reg.add(car, RaceTimer{});
  for (int i = 0; i < 4; i++) {
    wheels[i] = reg.create();
    Wheel wh;
    wh.vehicle = car;
    wh.front = i < 2;
    wh.left = !(i & 1);
    reg.add(wheels[i], wh);
  }
  const Road& r = w.roads()[0];
  int n = int(r.length / 560);
  RaceTimer& t = reg.get<RaceTimer>(car);
  t.count = n;
  for (int i = 0; i < n; i++) {
    vec2 tg;
    vec3 p = w.roadPoint(0, (i + .35f) * r.length / n, &tg);
    reg.add(reg.create(), Checkpoint{p, tg, i, r.halfWidth + 1.2f});
  }
  setVehicle(0);
  placeOnRoad(0, 30);
}
void Sim::setVehicle(int i) {
  carId_ = std::clamp(i, 0, kVehicles - 1);
  v_ = vehicle(carId_);
  RigidBody& b = reg.get<RigidBody>(car);
  b.invMass = 1 / v_.mass;
  float L = v_.size.x, W = v_.size.y, H = v_.size.z, m = v_.mass / 12;
  b.inertia = {m * (L * L + H * H), m * (L * L + W * W), m * (W * W + H * H) * 1.15f};
  for (Entity e : wheels) {
    Wheel& w = reg.get<Wheel>(e);
    // Model space rests at restComp of travel, so full droop sits below it.
    w.mount =
        vec3{w.left ? v_.track : -v_.track, v_.hubY - v_.restComp, w.front ? v_.frontZ : v_.rearZ} - v_.com;
  }
  reg.get<Damage>(car) = Damage{};
  vec3 f = rotate(b.rot, {0, 0, 1});
  teleport(b.pos, std::atan2(f.x, f.z));
}
void Sim::placeOnRoad(int road, float s, int dir) {
  vec2 t;
  vec3 p = world_.roadPoint(road, s, &t);
  const Road& r = world_.roads()[road];
  float lat = r.type == RoadType::Trail ? 0 : r.halfWidth * .5f;
  t = t * float(dir);
  vec2 right{-t.y, t.x};
  teleport({p.x + right.x * lat, 0, p.z + right.y * lat}, std::atan2(t.x, t.y));
}
void Sim::teleport(vec3 p, float heading) {
  RigidBody& b = reg.get<RigidBody>(car);
  vec3 n;
  p.y = ground.height(p.x, p.z, &n);
  quat yaw = axisAngle({0, 1, 0}, heading);
  vec3 ax = cross(vec3{0, 1, 0}, n);
  float a = std::asin(clampf(length(ax), 0, 1));
  b.rot = a > 1e-4f ? normalize(axisAngle(normalize(ax), a) * yaw) : yaw;
  b.pos = p + rotate(b.rot, v_.com) + n * .01f;
  b.vel = b.angVel = b.lastVel = {};
  reg.get<Drivetrain>(car) = Drivetrain{};
  reg.get<Drivetrain>(car).engineOmega = v_.idle * kRads;
  for (Entity e : wheels) {
    Wheel& w = reg.get<Wheel>(e);
    w.omega = 0;
    w.comp = v_.restComp;
    w.hasRut = false;
    w.brakeScale = 1;
    w.bristle = {};
  }
  teleports_++;
}
void Sim::deform(vec3 p, vec3 d, float r) {
  Damage& dm = reg.get<Damage>(car);
  float depth = length(d);
  if (depth < .004f) return;
  dm.total = sat(dm.total + depth * .45f);
  for (int i = 0; i < dm.n; i++)
    if (length(dm.d[i].pos - p) < .35f) {
      dm.d[i].dir += d * .6f;
      float l = length(dm.d[i].dir);
      if (l > .30f) dm.d[i].dir = dm.d[i].dir * (.30f / l);
      dm.d[i].radius = std::max(dm.d[i].radius, r);
      return;
    }
  int slot = dm.n < Damage::kMax ? dm.n++ : 0;
  if (slot == 0 && dm.n == Damage::kMax) {
    float best = 1e9f;
    for (int i = 0; i < dm.n; i++)
      if (length(dm.d[i].dir) < best) {
        best = length(dm.d[i].dir);
        slot = i;
      }
  }
  dm.d[slot] = {p, depth > .30f ? d * (.30f / depth) : d, r};
}

void Sim::inputSystem(const CrInput& in) {
  Controls& c = reg.get<Controls>(car);
  Drivetrain& d = reg.get<Drivetrain>(car);
  if (!primed_) {
    cUp_ = in.shift_up;
    cDown_ = in.shift_down;
    cReset_ = in.reset;
    cRepair_ = in.repair;
    primed_ = true;
  }
  float rate = std::fabs(in.steer) > std::fabs(c.steer) || in.steer * c.steer < 0 ? 3.2f : 5.f, k = kTick;
  c.steer += clampf(clampf(in.steer, -1, 1) - c.steer, -rate * k, rate * k);
  c.throttle += clampf(sat(in.throttle) - c.throttle, -8 * k, 4.5f * k);
  c.brake += clampf(sat(in.brake) - c.brake, -9 * k, 6 * k);
  c.handbrake = sat(in.handbrake);
  c.abs = in.abs_on > .5f;
  c.tcs = in.tcs_on > .5f;
  c.autoGear = in.auto_gearbox > .5f;
  c.drive = int(in.drivetrain + .5f);
  auto shift = [&](int g) {
    g = std::clamp(g, -1, v_.topGear);
    if (g != d.gear) {
      d.gear = g;
      d.shiftTimer = v_.shiftTime;
      d.shiftCooldown = .45f;
    }
  };
  if (in.shift_up != cUp_) {
    cUp_ = in.shift_up;
    shift(d.gear + 1);
  }
  if (in.shift_down != cDown_) {
    cDown_ = in.shift_down;
    if (d.gear <= 1 ||
        std::fabs(speed_) * std::fabs(v_.ratios[d.gear] * v_.final) / v_.radius < v_.redline * kRads * 1.05f)
      shift(d.gear - 1);
  }
  if (in.reset != cReset_) {
    cReset_ = in.reset;
    vec3 p = reg.get<RigidBody>(car).pos;
    int br = 0;
    float bs = 0, bd = 1e18f;
    vec3 f = rotate(reg.get<RigidBody>(car).rot, {0, 0, 1});
    int dir = 1;
    for (size_t r = 0; r < world_.roads().size(); r++)
      for (auto& q : world_.roads()[r].pts) {
        float dx = q.p.x - p.x, dz = q.p.z - p.z, dd = dx * dx + dz * dz;
        if (dd < bd) {
          bd = dd;
          br = int(r);
          bs = q.s;
          dir = q.t.x * f.x + q.t.y * f.z >= 0 ? 1 : -1;
        }
      }
    placeOnRoad(br, bs, dir);
  }
  if (in.repair != cRepair_) {
    cRepair_ = in.repair;
    reg.get<Damage>(car) = Damage{};
  }
  if (c.autoGear) {
    d.shiftCooldown -= k;
    // Holding brake at rest selects reverse, throttle selects first again.
    if (std::fabs(speed_) < 1.0f && d.shiftCooldown <= 0) {
      if (c.brake > .3f && c.throttle < .05f && d.gear > 0)
        shift(-1);
      else if (c.throttle > .3f && c.brake < .05f && d.gear <= 0)
        shift(1);
    }
    if (d.gear < 0) std::swap(c.throttle, c.brake);
    if (d.gear >= 1 && d.shiftCooldown <= 0) {
      float wheelRpm = std::fabs(speed_) / v_.radius / kRads * v_.final,
            now = wheelRpm * v_.ratios[d.gear + 1];
      float up = mixf(v_.upCruise, v_.upFull, c.throttle), dn = mixf(v_.downCruise, v_.downFull, c.throttle);
      if (now > up && d.gear < v_.topGear)
        shift(d.gear + 1);
      else if (d.gear > 1 && now < dn && wheelRpm * v_.ratios[d.gear] < up - 900)
        shift(d.gear - 1);
    }
  }
}

void Sim::drivetrainSystem() {
  Controls& c = reg.get<Controls>(car);
  Drivetrain& d = reg.get<Drivetrain>(car);
  Wheel* w[4];
  for (int i = 0; i < 4; i++) w[i] = &reg.get<Wheel>(wheels[i]);
  float fs = c.drive == 0   ? .38f
             : c.drive == 2 ? 1.f
                            : 0.f,
        rs = 1 - fs, ratio = v_.ratios[d.gear + 1] * v_.final;
  float wf = .5f * (w[0]->omega + w[1]->omega), wr = .5f * (w[2]->omega + w[3]->omega),
        wd = (fs * wf + rs * wr) * ratio;
  float thr = c.throttle;
  d.tcsActive = false;
  if (c.tcs && d.gear != 0) {
    float s = 0;
    for (int i = 0; i < 4; i++)
      if ((i < 2 ? fs : rs) > 0 && w[i]->grounded)
        s = std::max(s, w[i]->slipRatio * signf(ratio) / w[i]->surf.peakSlip);
    if (s > 1.05f) {
      thr *= sat(1 - (s - 1.05f) * 1.1f);
      d.tcsActive = c.throttle > .1f && std::fabs(speed_) > .5f;
    }
  }
  if (d.shiftTimer > 0) {
    d.shiftTimer -= kTick;
    thr = 0;
  }
  float rpm = d.engineOmega / kRads;
  if (rpm > v_.redline) thr = 0;
  float idle = rpm < v_.idle ? (v_.idle - rpm) * .8f : 0;
  d.throttle = thr;
  float drag = 18 + rpm * .011f, tq = engineTorque(v_, rpm) * thr + idle * (1 - thr) - drag * (1 - thr * .6f);
  // Implicit viscous clutch: converges engine and driveline without stiffness.
  float engage = d.gear == 0 || d.shiftTimer > 0
                     ? 0
                     : smooth(v_.idle * .75f, v_.idle * 2.6f, std::max(rpm, std::fabs(wd) / kRads));
  if (c.handbrake > .5f && std::fabs(wd) < v_.idle * kRads) engage *= .2f;
  float refl = ratio != 0 ? ratio * ratio / (v_.wheelInertia * 4) : 0,
        kc = .45f / (kTick * (1 / v_.engineInertia + refl)), cap = 950 * engage;
  float ct = clampf((d.engineOmega - wd) * kc, -cap, cap);
  d.clutchTorque = ct;
  d.engineOmega =
      clampf(d.engineOmega + (tq - ct) / v_.engineInertia * kTick, 60, v_.redline * 1.04f * kRads);
  float out = ct * ratio * .92f;
  auto axle = [&](Wheel* l, Wheel* r, float t, float lock) {
    float bias = clampf((r->omega - l->omega) * lock, -900, 900);
    l->driveTorque = t * .5f + bias;
    r->driveTorque = t * .5f - bias;
  };
  float centre = c.drive == 0 ? clampf((wr - wf) * 45, -1400, 1400) : 0;
  axle(w[0], w[1], out * fs + centre, fs > 0 ? 22.f : 4.f);
  axle(w[2], w[3], out * rs - centre, rs > 0 ? 40.f : 6.f);
  absActive_ = false;
  for (int i = 0; i < 4; i++) {
    float want = (i < 2 ? v_.brakeF : v_.brakeR) * c.brake;
    if (c.abs && std::fabs(speed_) > 2.5f && w[i]->grounded) {
      float s = std::fabs(std::min(0.f, w[i]->slipRatio * signf(speed_))) / w[i]->surf.peakSlip,
            tgt = s > 1.15f ? 0.f : 1.f;
      w[i]->brakeScale += clampf(tgt - w[i]->brakeScale, -30 * kTick, 12 * kTick);
      if (c.brake > .1f && w[i]->brakeScale < .93f) absActive_ = true;
    } else
      w[i]->brakeScale = 1;
    w[i]->brakeTorque = want * w[i]->brakeScale + (i >= 2 ? v_.handbrake * c.handbrake : 0);
  }
  float maxSteer = mixf(.60f, .085f, sat(std::pow(std::fabs(speed_) / 62, .62f)));  // speed-sensitive rack
  for (int i = 0; i < 2; i++) {  // Ackermann: + input = right = negative yaw
    float a = -c.steer * maxSteer, wb = v_.frontZ - v_.rearZ;
    if (std::fabs(a) > 1e-3f) {
      float R = wb / std::tan(a);
      a = std::atan(wb / (R - (w[i]->left ? v_.track : -v_.track) * .8f));
    }
    w[i]->steer = a;
  }
}

void Sim::suspensionSystem(const Weather& we) {
  RigidBody& b = reg.get<RigidBody>(car);
  vec3 up = rotate(b.rot, {0, 1, 0});
  Wheel* w[4];
  for (int i = 0; i < 4; i++) {
    Wheel& h = *(w[i] = &reg.get<Wheel>(wheels[i]));
    vec3 hub = b.pos + rotate(b.rot, h.mount), f = rotate(b.rot, {0, 0, 1});
    // Three-point footprint approximates the tyre envelope over sharp edges.
    vec3 n;
    float g = ground.height(hub.x, hub.z, &n);
    h.surf = ground.surface(hub.x, hub.z, we);
    const float foot = v_.radius * .635f, lift = v_.radius * .22f;
    for (float o : {-foot, foot}) {
      float gy = ground.height(hub.x + f.x * o, hub.z + f.z * o) - lift;
      if (gy > g) g = gy;
    }
    // Washboard and rubble excite the suspension; amplitude follows surface.
    float amp = h.surf.kind == Surf::Asphalt ? .0022f
                : h.surf.kind == Surf::Ice   ? .0015f
                : h.surf.kind == Surf::Sand  ? .010f
                : h.surf.kind == Surf::Rock  ? .035f
                                             : .014f;
    g += amp * (gnoise(hub.x * 1.7f, hub.z * 1.7f, 900) + .5f * gnoise(hub.x * 5, hub.z * 5, 901)) -
         h.surf.sink * .5f;
    float dist = (hub.y - g) / std::max(.3f, up.y), comp = v_.radius - dist;
    h.normal = n;
    h.grounded = comp > 0 && up.y > .2f;
    comp = std::max(0.f, comp);
    h.compVel = clampf((comp - h.comp) / kTick, -6, 6);
    h.comp = comp;
    h.contact = {hub.x, g, hub.z};
    if (!h.grounded) h.load = 0;
  }
  for (int a = 0; a < 2; a++) {
    Wheel &l = *w[a * 2], &r = *w[a * 2 + 1];
    float arb = (l.comp - r.comp) * v_.arb[a];
    for (Wheel* h : {&l, &r})
      if (h->grounded) {
        float f = h->comp * v_.spring[a] + h->compVel * (h->compVel > 0 ? v_.damperC : v_.damperR) +
                  (h == &l ? arb : -arb);
        if (h->comp > v_.maxComp) f += (h->comp - v_.maxComp) * 420000;  // bump stop
        h->load = clampf(f, 0, 48000);
        vec3 F = mix(up, h->normal, .5f) * h->load;
        b.force += F;
        b.torque += cross(h->contact - b.pos, F);
      }
  }
}

void Sim::tireSystem() {
  RigidBody& b = reg.get<RigidBody>(car);
  const float fz0 = v_.mass * kG / 4;
  for (int i = 0; i < 4; i++) {
    Wheel& h = reg.get<Wheel>(wheels[i]);
    float T = h.driveTorque, br = h.brakeTorque, I = v_.wheelInertia;
    auto brakeStep = [&](float inertia) {
      float dw = br / inertia * kTick;
      h.omega = std::fabs(h.omega) <= dw ? 0 : h.omega - signf(h.omega) * dw;
    };
    if (!h.grounded || h.load < 1) {
      h.omega += T / I * kTick;
      brakeStep(I);
      h.omega *= .9995f;
      h.slip = h.slipRatio = h.slipAngle = h.fx = h.fy = 0;
      h.bristle = {};
      h.spin += h.omega * kTick;
      continue;
    }
    vec3 fwd = rotate(b.rot, {std::sin(h.steer), 0, std::cos(h.steer)}), n = h.normal;
    fwd = normalize(fwd - n * dot(fwd, n));
    vec3 side = cross(n, fwd);  // side = +left
    vec3 r = h.contact - b.pos, v = b.vel + cross(b.angVel, r);
    float vx = dot(v, fwd), vy = dot(v, side), av = std::fabs(vx);
    const Surface& s = h.surf;
    float mu = s.mu * (s.kind == Surf::Asphalt || s.kind == Surf::Ice ? v_.tarmac : v_.loose) *
               (1 - .055f * (h.load / fz0 - 1));
    if (h.load > fz0 * 3) mu *= .8f;
    float D = mu * h.load * (h.front ? 1.f : 1.04f);
    float den = std::max(av, 2.2f), kp = s.peakSlip, ap = s.peakSlip * 1.35f;
    float sx = (h.omega * v_.radius - vx) / den / kp, sy = -std::atan2(vy, den) / ap,
          rho = std::sqrt(sx * sx + sy * sy), g = rho > 1e-5f ? magicFormula(rho, s.falloff) / rho : 0;
    if (rho <= 1e-5f) g = magicFormula(1e-3f, s.falloff) / 1e-3f;
    float Fx = D * g * sx, Fy = D * g * sy;
    if (av < 2.2f) {  // Brush "bristle" spring holds the car on slopes near rest.
      float hold = 1 - smooth(.6f, 2.2f, av);
      h.bristle.y = clampf(h.bristle.y - vy * kTick, -.02f, .02f);
      Fy = mixf(Fy, clampf(h.bristle.y * 160000 - vy * 5200, -D, D), hold);
      if (h.omega == 0 && br > 50) {
        h.bristle.x = clampf(h.bristle.x - vx * kTick, -.02f, .02f);
        Fx = mixf(Fx, clampf(h.bristle.x * 160000 - vx * 5200, -D, D), hold);
      } else
        h.bristle.x = 0;
    } else
      h.bristle = {};
    // Semi-implicit spin update: the slip stiffness acts as extra inertia.
    float stiff = std::max(0.f, D * g / (den * kp)) * v_.radius * v_.radius, Ie = I + kTick * stiff;
    h.omega += (T - Fx * v_.radius) / Ie * kTick;
    brakeStep(Ie);
    float roll = (s.rolling + s.sink * .35f) * h.load * clampf(vx * 2, -1, 1);
    if (s.waterDepth > 0)
      roll += std::min(s.waterDepth, .8f) * 420 * vx + std::min(s.waterDepth, .8f) * 40 * vx * av;
    vec3 F = fwd * (Fx - roll) + side * Fy;
    if (s.waterDepth > .1f) F -= side * (vy * 900 * std::min(1.f, s.waterDepth));
    b.force += F;
    vec3 lever = r + n * .05f;
    lever += rotate(b.rot, vec3{0, 1, 0}) * .06f;  // roll-centre / anti-dive height
    b.torque += cross(lever, F);
    h.fx = Fx;
    h.fy = Fy;
    h.slip = rho;
    h.slipRatio = sx * kp;
    h.slipAngle = sy * ap;
    h.spin += h.omega * kTick;
  }
}

void Sim::bodySystem() {
  RigidBody& b = reg.get<RigidBody>(car);
  vec3 f = rotate(b.rot, {0, 0, 1}), up = rotate(b.rot, {0, 1, 0});
  float v = length(b.vel);
  speed_ = dot(b.vel, f);
  b.force += vec3{0, -v_.mass * kG, 0};
  b.force -= b.vel * (.5f * 1.2f * v_.dragArea * v);
  float df = .5f * 1.2f * speed_ * speed_;
  vec3 Ff = up * (-df * v_.liftF), Fr = up * (-df * v_.liftR);
  b.force += Ff + Fr;
  b.torque += cross(rotate(b.rot, {0, 0, v_.frontZ}), Ff) + cross(rotate(b.rot, {0, 0, v_.rearZ}), Fr);
  b.torque -= b.angVel * 260.f;
}

void Sim::hit(vec3 p, vec3 n, float pen, float rest, float mu, bool dent) {
  RigidBody& b = reg.get<RigidBody>(car);
  vec3 r = p - b.pos, v = b.vel + cross(b.angVel, r);
  float vn = dot(v, n);
  b.pos += n * std::min(pen * .35f, .06f);
  scrape_ = std::max(scrape_, std::min(length(v - n * vn), 40.f));
  if (vn >= 0) return;
  if (vn < -1 && impactCool_ <= 0) {
    impacts_++;
    impactSpeed_ = -vn;
    impactSide_ = clampf(-rotate(conj(b.rot), r).x, -1, 1);  // +x is the car's left
    impactCool_ = .08f;
  }
  auto invI = [&](vec3 t) {
    vec3 l = rotate(conj(b.rot), t);
    return rotate(b.rot, {l.x / b.inertia.x, l.y / b.inertia.y, l.z / b.inertia.z});
  };
  auto effMass = [&](vec3 d) { return 1 / (b.invMass + dot(cross(invI(cross(r, d)), r), d)); };
  float j = -(1 + rest) * vn * effMass(n);
  vec3 J = n * j, t = v - n * vn;
  float vt = length(t);
  if (vt > .05f) {
    t = t * (1 / vt);
    J -= t * std::min(mu * j, vt * effMass(t));
  }
  b.vel += J * b.invMass;
  b.angVel += invI(cross(r, J));
  if (vt > 4 || vn < -3) {
    sparks_ += uint32_t(1 + std::min(vt, 30.f) * .1f - vn * .3f);
    sparkPos_ = p;
    sparkDir_ = t * -vt * .4f + n * 2.f;
  }
  if (dent && vn < -2.2f && dentCool_ <= 0) {
    quat q = conj(b.rot);
    deform(rotate(q, r) + v_.com, rotate(q, n) * std::min(.028f * (-vn - 1.5f), .28f),
           mixf(.35f, .85f, sat(-vn / 18)));
    dentCool_ = .06f;
  }
}

void Sim::collisionSystem() {
  RigidBody& b = reg.get<RigidBody>(car);
  dentCool_ -= kTick;
  impactCool_ -= kTick;
  scrape_ *= .97f;
  const float hx = v_.hx, z0 = v_.z0, z1 = v_.z1, lo = v_.low, md = v_.mid, hi = v_.top;
  quat q = conj(b.rot);
  const vec3 pts[] = {{hx, lo, z1 - .35f},
                      {-hx, lo, z1 - .35f},
                      {.5f, lo, z1},
                      {-.5f, lo, z1},
                      {hx, lo + .06f, z0 + .1f},
                      {-hx, lo + .06f, z0 + .1f},
                      {hx, lo - .02f, 0},
                      {-hx, lo - .02f, 0},
                      {.62f, hi, .3f},
                      {-.62f, hi, .3f},
                      {.6f, hi - .09f, -.9f},
                      {-.6f, hi - .09f, -.9f},
                      {.9f, md, 1.4f},
                      {-.9f, md, 1.4f},
                      {hx - .05f, md + .1f, -1.5f},
                      {.05f - hx, md + .1f, -1.5f}};
  for (auto& l : pts) {
    vec3 p = b.pos + rotate(b.rot, l - v_.com), n;
    float g = ground.height(p.x, p.z, &n);
    if (p.y < g) hit(p, n, g - p.y, .08f, .45f, l.y > lo + .3f || dot(b.vel, n) < -5);
  }
  // Trees and boulders: vertical cylinders against the body box.
  int tx = int(std::floor(b.pos.x / World::kScatterTile)),
      tz = int(std::floor(b.pos.z / World::kScatterTile));
  float fx = b.pos.x / World::kScatterTile - tx, fz = b.pos.z / World::kScatterTile - tz;
  for (int a = fx < .1f ? -1 : 0; a <= (fx > .9f ? 1 : 0); a++)
    for (int c = fz < .1f ? -1 : 0; c <= (fz > .9f ? 1 : 0); c++)
      for (auto& s : ground.props(tx + a, tz + c)) {
        int sp = int(s.species);
        if (sp == Bush) continue;
        float R = sp == Rock0 ? s.scale * .8f : (sp == Birch ? .13f : .24f) * s.scale;
        if (sp == Rock0 && s.scale < .3f) continue;
        float dx = s.x - b.pos.x, dz = s.z - b.pos.z;
        if (dx * dx + dz * dz > (3.2f + R) * (3.2f + R)) continue;
        if (sp == Rock0 && b.pos.y > s.y + s.scale * 1.1f + .5f) continue;
        vec3 l = rotate(q, vec3{dx, clampf(b.pos.y - s.y, 0, 4) + s.y - b.pos.y, dz}) + v_.com;
        vec3 c0{clampf(l.x, -hx, hx), l.y, clampf(l.z, z0, z1)};
        float ex = l.x - c0.x, ez = l.z - c0.z, d = std::sqrt(ex * ex + ez * ez);
        if (d > R) continue;
        vec3 nl;
        float pen;
        if (d > 1e-4f) {
          nl = {-ex / d, 0, -ez / d};
          pen = R - d;
        } else {
          float px = hx - std::fabs(l.x), pz = std::min(l.z - z0, z1 - l.z);
          if (px < pz) {
            nl = {-signf(l.x), 0, 0};
            pen = px + R;
          } else {
            nl = {0, 0, l.z > 0 ? -1.f : 1.f};
            pen = pz + R;
          }
        }
        hit(b.pos + rotate(b.rot, vec3{c0.x, .5f, c0.z} - v_.com), rotate(b.rot, nl), pen, .12f, .35f, true);
      }
  // Guardrails and tunnel walls: half-spaces along the nearest road.
  RoadHit c = world_.road(b.pos.x, b.pos.z);
  if (c.road >= 0 && c.dist < 14) {
    const Road& rd = world_.roads()[c.road];
    const RoadSample& rs = rd.pts[c.seg];
    if (rs.railL || rs.railR || rs.tunnel)
      for (int k = 0; k < 6; k++) {
        const vec3 e[6] = {{.95f, .5f, z1 - .3f}, {-.95f, .5f, z1 - .3f}, {hx, .5f, 0},
                           {-hx, .5f, 0},         {1.f, .5f, z0},         {-1.f, .5f, z0}};
        vec3 p = b.pos + rotate(b.rot, e[k] - v_.com);
        RoadHit h = world_.road(p.x, p.z);
        if (h.road != c.road) continue;
        const RoadSample& ps = rd.pts[h.seg];
        float lim = rd.halfWidth + (ps.tunnel ? .75f : .55f), over = std::fabs(h.lateral) - lim;
        bool left = h.lateral > 0;
        // Only the inner face is solid, and the rail is .8 m tall: cars can vault it.
        if (over > 0 && over < .9f && std::fabs(c.lateral) < lim + .4f &&
            (ps.tunnel || ((left ? ps.railL : ps.railR) && p.y - h.height < 1.0f))) {
          float s = left ? -1.f : 1.f;
          hit(p, {h.tangent.y * s, 0, -h.tangent.x * s}, over, .15f, .22f, true);
        }
      }
  }
}

void Sim::integrateSystem() {
  RigidBody& b = reg.get<RigidBody>(car);
  b.vel += b.force * (b.invMass * kTick);
  quat q = conj(b.rot);
  vec3 w = rotate(q, b.angVel), t = rotate(q, b.torque),
       Iw{w.x * b.inertia.x, w.y * b.inertia.y, w.z * b.inertia.z}, gy = cross(w, Iw);
  w += vec3{(t.x - gy.x) / b.inertia.x, (t.y - gy.y) / b.inertia.y, (t.z - gy.z) / b.inertia.z} * kTick;
  float wl = length(w);
  if (wl > 12) w = w * (12 / wl);
  b.angVel = rotate(b.rot, w);
  b.pos += b.vel * kTick;
  float a = length(b.angVel) * kTick;
  if (a > 1e-7f) b.rot = normalize(axisAngle(normalize(b.angVel), a) * b.rot);
  vec3 acc = (b.vel - b.lastVel) * (1 / kTick);
  b.lastVel = b.vel;
  accel_ = mix(accel_, rotate(conj(b.rot), acc), .05f);
  b.force = b.torque = {};
}

void Sim::rutSystem() {
  RigidBody& b = reg.get<RigidBody>(car);
  vec3 f = rotate(b.rot, {0, 0, 1});
  for (Entity e : wheels) {
    Wheel& h = reg.get<Wheel>(e);
    if (!h.grounded) {
      h.hasRut = false;
      continue;
    }
    vec3 p = h.contact + rotate(b.rot, {h.left ? .01f : -.01f, 0, 0});
    if (!h.hasRut) {
      h.lastRut = p - f * .05f;
      h.hasRut = true;
    }
    if (length(p - h.lastRut) < .10f) continue;
    float skid = h.surf.kind == Surf::Asphalt ? sat((h.slip - 1.0f) * .7f) * sat(h.load / 3500) : 0,
          depth = h.surf.sink * clampf(h.load / 3500, .5f, 1.5f) * (1 + .5f * sat(h.slip - 1));
    if (skid > .02f || depth > .003f || h.surf.kind == Surf::Asphalt) {
      uint32_t i = rutHead_.load(std::memory_order_relaxed);
      ruts_[i & (kRuts - 1)] = {h.lastRut, p, v_.rutWidth, depth, skid, h.surf.kind == Surf::Mud ? 1.f : 0.f,
                                h.rutDist};
      rutHead_.store(i + 1, std::memory_order_release);
    }
    h.rutDist = std::fmod(h.rutDist + length(p - h.lastRut), 1000.f);
    h.lastRut = p;
  }
}

void Sim::checkpointSystem() {
  RaceTimer& r = reg.get<RaceTimer>(car);
  vec3 p = reg.get<RigidBody>(car).pos;
  if (r.running) r.lap += kTick;
  reg.each<Checkpoint>([&](Entity, Checkpoint& c) {
    if (c.index != r.next) return;
    vec3 d = p - c.pos;
    float along = d.x * c.dir.x + d.z * c.dir.y, lat = d.x * c.dir.y - d.z * c.dir.x;
    if (std::fabs(along) > 3 || std::fabs(lat) > c.halfWidth + 1) return;
    if (c.index == 0) {
      if (r.running) {
        r.last = r.lap;
        if (r.best == 0 || r.lap < r.best) r.best = r.lap;
      }
      r.lap = 0;
      r.running = true;
    }
    r.next = (r.next + 1) % r.count;
  });
}

void Sim::autopilotSystem(CrInput& in) {
  const RigidBody& b = reg.get<RigidBody>(car);
  RoadHit h = world_.road(b.pos.x, b.pos.z);
  if (h.road < 0) return;
  const Road& r = world_.roads()[h.road];
  vec3 f = rotate(b.rot, {0, 0, 1});
  float dir = f.x * h.tangent.x + f.z * h.tangent.y >= 0 ? 1.f : -1.f, v = std::max(0.f, speed_),
        ahead = 7 + v * .5f, lane = r.type == RoadType::Trail ? 0 : r.halfWidth * .5f;
  vec2 t;
  vec3 q = world_.roadPoint(h.road, h.s + dir * ahead, &t);
  t = t * dir;
  q.x -= t.y * lane;
  q.z += t.x * lane;
  vec3 l = rotate(conj(b.rot), q - b.pos);
  in.steer = clampf(-std::atan2(l.x, l.z) * 3.f, -1, 1);
  // Corner speed from the tightest curvature inside the braking distance.
  float vmax = r.type == RoadType::Trail      ? 17.f
               : r.type == RoadType::Mountain ? 25.f
                                              : 42.f,
        grip = .5f * 9.81f * std::min(1.f, reg.get<Wheel>(wheels[0]).surf.mu);
  for (float d = 0; d < 20 + v * 2.2f; d += 8) {
    vec2 a, c;
    world_.roadPoint(h.road, h.s + dir * d, &a);
    world_.roadPoint(h.road, h.s + dir * (d + 8), &c);
    float k = std::fabs(a.x * c.y - a.y * c.x) / 8, vc = std::sqrt(grip / std::max(k, 1e-4f));
    vmax = std::min(vmax, std::sqrt(vc * vc + 2 * grip * .7f * d));
  }
  in.throttle = sat((vmax - v) * .4f);
  in.brake = sat((v - vmax - 1.5f) * .25f);
  in.handbrake = 0;
}

void Sim::tick(const CrInput& raw, const Weather& we) {
  CrInput in = raw;
  if (int(in.car + .5f) != carId_) setVehicle(int(in.car + .5f));
  if (in.autopilot > .5f) autopilotSystem(in);
  inputSystem(in);
  drivetrainSystem();
  suspensionSystem(we);
  tireSystem();
  bodySystem();
  collisionSystem();
  integrateSystem();
  rutSystem();
  checkpointSystem();
  time_ += kTick;
  rpm_ = reg.get<Drivetrain>(car).engineOmega / kRads;
  RigidBody& b = reg.get<RigidBody>(car);
  if (!(b.pos.y > -400 && b.pos.y < 5000)) placeOnRoad(0, 30);  // also catches NaN
}

Snapshot Sim::snapshot() const {
  Sim& s = const_cast<Sim&>(*this);
  Snapshot o;
  RigidBody& b = s.reg.get<RigidBody>(car);
  Controls& c = s.reg.get<Controls>(car);
  o.time = time_;
  o.rot = b.rot;
  o.pos = b.pos - rotate(b.rot, v_.com);
  o.vel = b.vel;
  o.angVel = b.angVel;
  o.steerWheel = c.steer;
  o.throttle = s.reg.get<Drivetrain>(car).throttle;
  o.brake = c.brake;
  o.rpm = rpm_;
  o.gear = s.reg.get<Drivetrain>(car).gear;
  o.car = carId_;
  for (int i = 0; i < 4; i++) {
    Wheel& h = s.reg.get<Wheel>(wheels[i]);
    float side = h.fy;
    o.w[i] = {std::min(h.comp, .24f),
              h.spin,
              h.steer,
              h.omega,
              h.slip,
              h.load,
              h.contact,
              h.normal,
              h.surf.kind,
              h.grounded,
              h.surf.mu,
              h.fx,
              h.slipRatio,
              side};
  }
  o.damage = s.reg.get<Damage>(car);
  o.nextCheckpoint = s.reg.get<RaceTimer>(car).next;
  o.sparks = sparks_;
  o.sparkPos = sparkPos_;
  o.sparkDir = sparkDir_;
  o.teleports = teleports_;
  return o;
}
void Sim::fillSound(SoundState& o) const {
  Sim& s = const_cast<Sim&>(*this);
  RigidBody& b = s.reg.get<RigidBody>(car);
  Drivetrain& d = s.reg.get<Drivetrain>(car);
  o.rpm = rpm_;
  o.throttle = d.throttle;
  o.gear = d.gear;
  o.speed = length(b.vel);
  o.car = carId_;
  o.wheelRadius = v_.radius;
  o.shiftTime = v_.shiftTime;
  o.lugs = v_.lugs;
  o.damage = s.reg.get<Damage>(car).total;
  for (int i = 0; i < 4; i++) {
    Wheel& h = s.reg.get<Wheel>(wheels[i]);
    float roll = std::fabs(h.omega) * v_.radius;
    auto& w = o.w[i];
    w.slip = h.slip;
    w.slide = std::hypot(h.slipRatio, h.slipAngle) * std::max(o.speed, 2.2f);
    w.load = h.load / (v_.mass * kG / 4);
    w.compVel = h.compVel;
    w.surf = int(h.surf.kind);
    w.grounded = h.grounded;
    w.locked = o.speed > 2 && roll < o.speed * .3f;
  }
  o.impacts = impacts_;
  o.impactSpeed = impactSpeed_;
  o.impactSide = impactSide_;
  o.scrape = scrape_;
  o.teleports = teleports_;
  o.checkpoint = s.reg.get<RaceTimer>(car).next;
  RoadHit r = world_.road(b.pos.x, b.pos.z);
  o.tunnel = r.tunnel && r.road >= 0 && r.dist < 6 ? 1.f : 0.f;
  o.forest = sat(world_.forest(b.pos.x, b.pos.z));
}
void Sim::fillTelemetry(CrTelemetry& t) const {
  Sim& s = const_cast<Sim&>(*this);
  RigidBody& b = s.reg.get<RigidBody>(car);
  Controls& c = s.reg.get<Controls>(car);
  Drivetrain& d = s.reg.get<Drivetrain>(car);
  RaceTimer& r = s.reg.get<RaceTimer>(car);
  t.speed_kmh = std::fabs(speed_) * 3.6f;
  t.rpm = rpm_;
  t.rpm_max = v_.redline;
  t.gear = float(d.gear);
  t.throttle = c.throttle;
  t.brake = c.brake;
  t.steer = c.steer;
  t.handbrake = c.handbrake;
  for (int i = 0; i < 4; i++) {
    Wheel& h = s.reg.get<Wheel>(wheels[i]);
    t.grip[i] = h.surf.mu;
    t.slip[i] = h.slip;
    t.load[i] = h.load;
    t.travel[i] = sat(h.comp / v_.maxComp);
    t.surface[i] = float(h.surf.kind);
  }
  t.abs_active = absActive_;
  t.tcs_active = d.tcsActive;
  t.g_long = accel_.z / kG;
  t.g_lat = accel_.x / kG;
  t.x = b.pos.x;
  t.y = b.pos.y;
  t.z = b.pos.z;
  vec3 f = rotate(b.rot, {0, 0, 1});
  t.heading = std::atan2(f.x, f.z);
  t.checkpoint = float(r.next);
  t.checkpoint_count = float(r.count);
  t.lap_time = r.lap;
  t.last_lap = r.last;
  t.best_lap = r.best;
  s.reg.each<Checkpoint>([&](Entity, Checkpoint& k) {
    if (k.index == r.next) {
      float dx = k.pos.x - b.pos.x, dz = k.pos.z - b.pos.z;
      t.checkpoint_dist = std::sqrt(dx * dx + dz * dz);
      float a = t.heading - std::atan2(dx, dz);
      t.checkpoint_bearing = std::atan2(std::sin(a), std::cos(a));
    }
  });
  t.damage = s.reg.get<Damage>(car).total;
  RoadHit h = world_.road(b.pos.x, b.pos.z);
  t.on_road = h.road >= 0 && h.dist < world_.roads()[h.road].halfWidth + .5f;
}
}  // namespace cr
