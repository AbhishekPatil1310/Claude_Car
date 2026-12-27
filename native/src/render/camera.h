#pragma once
#include "../sim/sim.h"
namespace cr {
enum class CamMode { Chase, Hood, Wheel, Cockpit, Photo };
struct CameraRig {
  vec3 eye, fwd{0, 0, 1}, up{0, 1, 0};
  float fov = 60;
  bool cut = true;
  void update(const Snapshot& s, const CrInput& in, GroundSampler& g, float dt) {
    const VehicleSpec& spec = vehicle(s.car);
    CamMode m = CamMode(std::max(0, std::min(4, int(in.camera + .5f))));
    if (m != mode_ || s.teleports != tele_) {
      cut = true;
      mode_ = m;
      tele_ = s.teleports;
    } else
      cut = false;
    vec3 f = rotate(s.rot, {0, 0, 1}), u = rotate(s.rot, {0, 1, 0});
    float sp = length(s.vel);
    t_ += dt;
    float rough = 0;
    for (auto& w : s.w)
      if (w.grounded) rough += (w.surf == Surf::Asphalt || w.surf == Surf::Ice ? .15f : 1.f) * .25f;
    float amp = sat(sp / 45) * rough;
    vec3 shake{gnoise(t_ * 9, 1), gnoise(t_ * 11, 5), gnoise(t_ * 8, 9)};
    if (m == CamMode::Chase) {
      // Heading follows a blend of nose and velocity so slides read clearly.
      vec3 h = normalize(vec3{f.x, 0, f.z});
      if (sp > 4) {
        vec3 v = normalize(vec3{s.vel.x, 0, s.vel.z});
        if (dot(v, h) > -.2f) h = normalize(mix(h, v, .45f));
      }
      float yaw = std::atan2(h.x, h.z);
      if (cut) {
        yaw_ = yaw;
        dist_ = spec.chaseDist + .1f;
        pitch_ = 0;
      }
      float d = yaw - yaw_;
      d = std::atan2(std::sin(d), std::cos(d));
      yaw_ += d * damp(5.5f, dt);
      dist_ += (spec.chaseDist + sat(sp / 60) * 1.1f - dist_) * damp(3, dt);
      float slope = std::asin(clampf(f.y, -1, 1));
      pitch_ += (slope - pitch_) * damp(3, dt);
      float a = yaw_ + in.look_x;
      vec3 dir{std::sin(a), 0, std::cos(a)}, tgt = s.pos + vec3{0, spec.chaseHeight, 0};
      eye = tgt - dir * dist_ + vec3{0, .95f - std::sin(pitch_) * dist_ * .85f + in.look_y * 3, 0} +
            shake * (amp * .035f);
      float gy = g.height(eye.x, eye.z) + .45f;
      if (eye.y < gy) eye.y = gy;
      fwd = normalize(tgt + dir * 2.2f - eye);
      up = {0, 1, 0};
      fov = 54 + 15 * sat(sp / 65);
    } else if (m == CamMode::Photo) {
      float a = in.look_x, e = clampf(in.look_y, -.35f, 1.45f), d = clampf(in.photo_dist, 1.6f, 40);
      vec3 o{std::sin(a) * std::cos(e), std::sin(e), std::cos(a) * std::cos(e)},
          tgt = s.pos + vec3{0, spec.com.y + .18f, 0};
      eye = tgt + o * d;
      float gy = g.height(eye.x, eye.z) + .18f;
      if (eye.y < gy) eye.y = gy;
      fwd = normalize(tgt - eye);
      up = {0, 1, 0};
      fov = clampf(in.photo_fov, 12, 95);
    } else {
      vec3 e, look;
      if (m == CamMode::Hood) {
        e = spec.hoodEye;
        look = {0, -.045f, 1};
        fov = 62 + 8 * sat(sp / 65);
      } else if (m == CamMode::Wheel) {
        e = spec.wheelEye;
        look = {-.22f, -.10f, 1};
        fov = 62;
      } else {
        e = spec.cockpitEye;
        look = {0, -.10f, 1};
        fov = 72;
        e.x += clampf(s.angVel.y * .02f, -.03f, .03f);
      }
      float a = in.look_x;
      if (m != CamMode::Wheel) {
        vec3 l{look.x * std::cos(a) + look.z * std::sin(a), look.y + in.look_y * .7f,
               look.z * std::cos(a) - look.x * std::sin(a)};
        look = l;
      }
      eye = s.pos + rotate(s.rot, e + shake * (amp * .006f));
      fwd = normalize(rotate(s.rot, look));
      up = u;
    }
  }

 private:
  CamMode mode_ = CamMode::Chase;
  uint32_t tele_ = ~0u;
  float yaw_ = 0, dist_ = 5.6f, pitch_ = 0, t_ = 0;
};
}  // namespace cr
