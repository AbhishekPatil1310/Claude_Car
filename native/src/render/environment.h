// Time of day and weather: turns slider values into smoothly blended state.
#pragma once
#include "../../include/carrace_api.h"
#include "../core/math.h"
namespace cr {
struct Environment {
  float tod = 9, lastSet = -1, cloud = .35f, storm = 0, wet = 0, snow = 0, fog = 8e-5f, precip = 0;
  bool jumped = true;
  vec3 trueSun, lightDir, sunCol;
  float daylight = 1;
  void update(const CrInput& in, float dt, bool snap) {
    if (in.time_of_day != lastSet) {
      lastSet = in.time_of_day;
      tod = in.time_of_day;
      jumped = true;
    } else if (in.paused < .5f)
      tod = std::fmod(tod + in.time_speed * dt + 24, 24.f);
    struct T {
      float cloud, storm, wet, snow, fog, precip;
    };
    static const T k[5] = {{.36f, 0, 0, 0, 1.1e-4f, 0},
                           {.78f, .55f, 0, 0, 2.2e-4f, 0},
                           {.92f, .95f, 1, 0, 7e-4f, 1},
                           {.88f, .80f, 0, 1, 1.1e-3f, .85f},
                           {.25f, .10f, .25f, 0, 6.5e-3f, 0}};
    const T& t = k[std::max(0, std::min(4, int(in.weather + .5f)))];
    auto go = [&](float& v, float to, float rate) { v = snap ? to : v + (to - v) * damp(rate, dt); };
    go(cloud, t.cloud, .35f);
    go(storm, t.storm, .35f);
    go(wet, t.wet, t.wet > wet ? .16f : .05f);
    go(snow, t.snow, t.snow > snow ? .09f : .06f);
    go(fog, t.fog, .3f);
    go(precip, t.precip, .5f);
    float a = (tod - 6) / 12 * kPi;
    trueSun = normalize(vec3{std::cos(a), std::sin(a) * .80f - .02f, .22f + std::sin(a) * .38f});
    float el = std::asin(trueSun.y) * 180 / kPi;
    auto trans = [](float e) {
      float m =
          1 / (std::sin(std::max(e, 0.f) * kPi / 180) + .15f * std::pow(std::max(e, 0.f) + 3.885f, -1.253f));
      vec3 tau{.049f + .012f + .004f, .115f + .034f + .004f, .27f + .0016f + .004f};
      m = std::min(m, 13.f);
      return vec3{std::exp(-tau.x * m), std::exp(-tau.y * m), std::exp(-tau.z * m)};
    };
    float direct = mixf(1, .035f, std::pow(storm, .7f)) * (1 - .25f * cloud * (1 - storm));
    daylight = smooth(-6, 5, el);
    if (el > -1.2f) {
      lightDir = trueSun;
      sunCol = trans(el) * (13.f * smooth(-1.2f, .9f, el) * direct);
    } else {
      lightDir = normalize(vec3{-trueSun.x * .8f, std::max(.42f, -trueSun.y), trueSun.z * .6f});
      sunCol = vec3{.055f, .075f, .115f} * (smooth(-3, -9, el) * direct);
    }
  }
};
}  // namespace cr
