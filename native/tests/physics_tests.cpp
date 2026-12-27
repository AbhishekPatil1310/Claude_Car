// Headless regression tests for world generation and vehicle dynamics.
#include <cstdio>
#include <cstdlib>
#include "../src/sim/sim.h"
using namespace cr;
static int fails = 0;
#define CHECK(c, ...)                      \
  do {                                     \
    bool ok_ = (c);                        \
    printf("%s  ", ok_ ? "PASS" : "FAIL"); \
    printf(__VA_ARGS__);                   \
    printf("\n");                          \
    if (!ok_) fails++;                     \
  } while (0)
static CrInput base() {
  CrInput i{};
  i.abs_on = i.tcs_on = i.auto_gearbox = 1;
  return i;
}
static CrTelemetry tel(Sim& s) {
  CrTelemetry t{};
  s.fillTelemetry(t);
  return t;
}
static void run(Sim& s, CrInput& in, float sec, Weather w = {}) {
  for (int i = 0; i < int(sec * 240); i++) s.tick(in, w);
}
// Steers toward a point ahead on the road; used by several tests.
static float follow(const World& w, Sim& s, int road, float ahead, float lat) {
  RigidBody& b = s.reg.get<RigidBody>(s.car);
  float best = 1e18f, bs = 0;
  for (auto& p : w.roads()[road].pts) {
    float dx = p.p.x - b.pos.x, dz = p.p.z - b.pos.z, d = dx * dx + dz * dz;
    if (d < best) {
      best = d;
      bs = p.s;
    }
  }
  vec2 t;
  vec3 q = w.roadPoint(road, bs + ahead, &t);
  q.x -= t.y * lat;
  q.z += t.x * lat;
  vec3 l = rotate(conj(b.rot), q - b.pos);
  return clampf(-std::atan2(l.x, l.z) * 3.2f, -1, 1);
}
// Usage: physics_tests [group]. Groups are independent so they can run in
// parallel (ctest registers one test per group); no argument runs them all.
int main(int argc, char** argv) {
  int only = argc > 1 ? atoi(argv[1]) : -1;
  auto group = [&](int g) { return only < 0 || only == g; };
  World w;
  if (group(0)) {
    {
      ChunkMesh a, b;
      w.buildChunk(0, 0, 64, a);
      w.buildChunk(64, 0, 64, b);
      float e = 0;
      for (int j = 1; j <= 65; j++)
        e = std::max(e, std::fabs(a.v[j * kChunkVerts + 65].h - b.v[j * kChunkVerts + 1].h));
      CHECK(e < 1e-3f, "chunk seams match (err %.5f)", e);
    }
    {
      float worst = 0;
      for (auto& r : w.roads())
        for (size_t i = 1; i < r.pts.size(); i++) {
          vec3 d = r.pts[i].p - r.pts[i - 1].p;
          worst = std::max(worst, std::fabs(d.y) / std::sqrt(d.x * d.x + d.z * d.z));
        }
      CHECK(worst < .24f, "max road grade %.1f%%", worst * 100);
    }
    {
      float m = 0, best = 0;
      for (int i = 0; i <= 400; i++) {
        float v = magicFormula(i * .01f, 1.55f);
        if (v > m) {
          m = v;
          best = i * .01f;
        }
      }
      CHECK(std::fabs(best - 1) < .06f && m > .99f && magicFormula(4, 1.55f) < .93f,
            "magic formula peaks at rho=%.2f and falls off to %.2f", best, magicFormula(4, 1.55f));
    }
    // A flat, straight stretch to test on: the frozen lake is dead level; the highway for dry grip.
    {
      Sim s(w);
      CrInput in = base();
      in.handbrake = 1;
      run(s, in, 3);
      vec3 p0 = s.reg.get<RigidBody>(s.car).pos;
      run(s, in, 4);
      vec3 p1 = s.reg.get<RigidBody>(s.car).pos;
      float load = 0;
      auto t = tel(s);
      for (float l : t.load) load += l;
      CHECK(length(p1 - p0) < .05f, "parked car stays put (drift %.4f m)", length(p1 - p0));
      CHECK(std::fabs(load / (1420 * 9.81f) - 1) < .03f, "static wheel loads sum to weight (%.0f N)", load);
      CHECK(t.rpm > 800 && t.rpm < 1100, "idles at %.0f rpm", t.rpm);
    }
    {
      Sim s(w);
      CrInput in = base();
      in.throttle = 1;
      run(s, in, 1.2f);
      auto t = tel(s);
      CHECK(t.load[2] + t.load[3] > t.load[0] + t.load[1] + 1200,
            "weight shifts rearward under power (F %.0f R %.0f)", t.load[0] + t.load[1],
            t.load[2] + t.load[3]);
    }
  }
  if (group(1)) {
    float tt[3], dist[2];
    for (int d = 0; d < 3; d++) {
      Sim s(w);
      CrInput in = base();
      in.drivetrain = float(d);
      run(s, in, .5f);
      in.throttle = 1;
      float t = 0;
      while (tel(s).speed_kmh < 100 && t < 20) {
        in.steer = follow(w, s, 0, 18, 2.8f);
        run(s, in, .05f);
        t += .05f;
      }
      tt[d] = t;
      printf("      0-100 km/h drive=%d: %.2f s\n", d, t);
    }
    CHECK(tt[0] < tt[1] && tt[1] < tt[2] && tt[0] > 2 && tt[2] < 12,
          "AWD launches harder than RWD, RWD harder than FWD");
    for (int a = 0; a < 2; a++) {
      Sim s(w);
      CrInput in = base();
      in.abs_on = float(a);
      run(s, in, .3f);
      in.throttle = 1;
      while (tel(s).speed_kmh < 100) {
        in.steer = follow(w, s, 0, 18, 2.8f);
        run(s, in, .05f);
      }
      vec3 p = s.reg.get<RigidBody>(s.car).pos;
      in.throttle = 0;
      in.brake = 1;
      float t = 0;
      while (tel(s).speed_kmh > 3 && t < 12) {
        in.steer = follow(w, s, 0, 14, 2.8f);
        run(s, in, .02f);
        t += .02f;
      }
      dist[a] = length(s.reg.get<RigidBody>(s.car).pos - p);
    }
    CHECK(dist[1] < 48 && dist[1] < dist[0], "100-0 braking: ABS %.1f m, locked %.1f m", dist[1], dist[0]);
  }
  if (group(2)) {
    {
      Sim s(w);
      s.teleport({700, 0, -2450}, 0);
      CrInput in = base();
      run(s, in, 1);
      auto t = tel(s);
      CHECK(t.surface[0] == float(Surf::Ice) && t.grip[0] < .3f, "frozen lake is ice, mu %.2f", t.grip[0]);
      in.throttle = 1;
      run(s, in, 4);
      float von = tel(s).speed_kmh;
      Sim q(w);
      q.teleport({700, 0, -2450}, 0);
      in = base();
      in.tcs_on = 0;
      run(q, in, 1);
      in.throttle = 1;
      run(q, in, 4);
      CHECK(von > tel(q).speed_kmh * .95f && von < 60,
            "TCS accelerates at least as well on ice (%.0f vs %.0f km/h)", von, tel(q).speed_kmh);
    }
  }
  if (group(3)) {  // Full highway lap with a simple driver.
    Sim s(w);
    CrInput in = base();
    float t = 0, off = 0, top = 0;
    while (t < 420) {
      float v = tel(s).speed_kmh;
      in.steer = follow(w, s, 0, 10 + v * .14f, 2.8f);
      in.throttle = v < 125 ? .9f : .1f;
      run(s, in, 1 / 30.f);
      t += 1 / 30.f;
      auto q = tel(s);
      off += !q.on_road;
      top = std::max(top, q.speed_kmh);
      if (q.last_lap > 0) break;
    }
    auto q = tel(s);
    CHECK(q.last_lap > 100 && off < 30,
          "highway lap %.1f s, top %.0f km/h, damage %.2f, off-road samples %.0f", q.last_lap, top, q.damage,
          off);
  }
  if (group(4)) {
    Sim s(w);
    s.placeOnRoad(1, 40);
    CrInput in = base();
    float t = 0, off = 0;
    RoadHit h;
    while (t < 900) {
      float v = tel(s).speed_kmh;
      RigidBody& b = s.reg.get<RigidBody>(s.car);
      in.steer = follow(w, s, 1, 7 + v * .10f, 1.8f);
      in.throttle = v < 42 ? .6f : 0;
      in.brake = v > 50 ? .3f : 0;
      run(s, in, 1 / 30.f);
      t += 1 / 30.f;
      h = w.road(b.pos.x, b.pos.z);
      off += !tel(s).on_road;
      if (h.road == 0 && t > 60) break;
    }
    CHECK(h.road == 0 && t < 890,
          "mountain pass driven end to end in %.0f s (off-road samples %.0f, damage %.2f)", t, off,
          tel(s).damage);
  }
  if (group(2)) {
    Sim s(w);
    std::vector<Scatter> v;
    Scatter tr{};
    for (int i = -4; i < 4 && tr.scale == 0; i++)
      for (int j = -4; j < 4; j++) {
        w.scatterTile(i, j, v);
        for (auto& q : v)
          if (q.species == Spruce && q.scale > 1) {
            tr = q;
            break;
          }
      }
    s.teleport({tr.x, 0, tr.z - 9}, 0);
    s.reg.get<RigidBody>(s.car).vel = {0, 0, 16};
    CrInput in = base();
    run(s, in, 1.2f);
    auto t = tel(s);
    vec3 p = s.reg.get<RigidBody>(s.car).pos;
    CHECK(t.damage > .02f && p.z < tr.z, "tree impact stops the car and dents it (damage %.2f)", t.damage);
  }
  if (group(5)) {
    for (int c = 1; c < kVehicles; c++) {
      const VehicleSpec& v = vehicle(c);
      Sim s(w);
      CrInput in = base();
      in.car = float(c);
      in.drivetrain = c == 2 ? 1 : 0;
      in.handbrake = 1;
      run(s, in, 3);
      auto t = tel(s);
      vec3 p0 = s.reg.get<RigidBody>(s.car).pos;
      run(s, in, 2);
      float load = 0;
      for (float l : tel(s).load) load += l;
      CHECK(length(s.reg.get<RigidBody>(s.car).pos - p0) < .02f &&
                std::fabs(load / (v.mass * 9.81f) - 1) < .05f,
            "%s stands still on its springs (%.0f N)", v.name, load);
      bool ride = true;
      for (float q : tel(s).travel) ride &= q > .25f && q < .65f;
      CHECK(ride, "%s rides mid-travel (%.2f front, %.2f rear)", v.name, tel(s).travel[0], tel(s).travel[2]);
      CHECK(std::fabs(t.rpm - v.idle) < v.idle * .12f && t.rpm_max == v.redline, "%s idles at %.0f rpm",
            v.name, t.rpm);
      in.handbrake = 0;
      in.throttle = 1;
      float sec = 0, top = 0;
      while (tel(s).speed_kmh < 100 && sec < 15) {
        in.steer = follow(w, s, 0, 18, w.roads()[0].halfWidth * .5f);
        run(s, in, .05f);
        sec += .05f;
        top = std::max(top, tel(s).rpm);
      }
      CHECK(sec > 3.5f && sec < 9 && top < v.redline * 1.05f, "%s: 0-100 km/h in %.2f s", v.name, sec);
    }
    float took[kVehicles];
    for (int c = 0; c < kVehicles; c++) {  // same dune track, same autopilot, full throttle
      Sim s(w);
      CrInput in = base();
      in.car = float(c);
      in.drivetrain = c == 2 ? 1 : 0;
      run(s, in, .1f);
      s.placeOnRoad(3, 700);
      run(s, in, 1);
      in.throttle = 1;
      float t = 0;
      while (tel(s).speed_kmh < 50 && t < 20) {
        in.steer = follow(w, s, 3, 14, 0);
        run(s, in, .05f);
        t += .05f;
      }
      took[c] = t;
    }
    CHECK(took[1] < took[0] && took[1] < took[2],
          "desert racer is quickest off tarmac (0-50: %.1f s, concept %.1f, muscle %.1f)", took[1], took[0],
          took[2]);
  }
  if (group(6))
    for (int c = 1; c < kVehicles; c++) {  // autopilot lap: handling stays sane at speed
      Sim s(w);
      CrInput in = base();
      in.car = float(c);
      in.drivetrain = c == 2 ? 1 : 0;
      in.autopilot = 1;
      int off = 0;
      float t = 0;
      while (t < 100) {
        run(s, in, .25f);
        t += .25f;
        off += !tel(s).on_road;
      }
      CHECK(off < 6 && tel(s).damage < .02f,
            "%s holds the highway for %.0f s (off-road samples %d, damage %.2f)", vehicle(c).name, t, off,
            tel(s).damage);
    }
  printf("%s (%d failures)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
