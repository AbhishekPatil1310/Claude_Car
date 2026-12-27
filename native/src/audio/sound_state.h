// What the simulation tells the synthesiser. Plain data, republished every
// physics tick; the synth smooths it, so nothing here needs interpolation.
#pragma once
#include <cstdint>
namespace cr {
struct SoundState {
  // Car
  float rpm = 900, throttle = 0, speed = 0, damage = 0;  // speed m/s, unsigned
  int gear = 1, car = 0, lugs = 0;                       // lugs: tread blocks per wheel turn
  float wheelRadius = .378f, shiftTime = .11f;
  struct Wheel {                          // FL FR RL RR
    float slip = 0, slide = 0, load = 0;  // normalised slip (1 = peak), sliding speed m/s, load / static load
    float compVel = 0;                    // suspension compression rate, m/s
    int surf = 0;                         // Surf enum
    bool grounded = true, locked = false;
  } w[4];
  // Events are counters: a change triggers the sound once.
  uint32_t impacts = 0, teleports = 0;
  float impactSpeed = 0, impactSide = 0;  // m/s into the surface, -1 left .. 1 right
  float scrape = 0;                       // m/s along whatever the body is touching
  int checkpoint = 0;
  // Surroundings
  float forest = 0, tunnel = 0;                                  // 0..1
  float wet = 0, snow = 0, precip = 0, storm = 0, daylight = 1;  // 0..1
  // Listener
  int camera = 0;  // CamMode
  bool paused = false, horn = false;
  float volume = 0;  // 0..1, slider position
};
}  // namespace cr
