// Renders a scripted drive to a 16-bit stereo WAV, faster than real time and
// without a sound card or GL.
//   sound_render out.wav [key=value ...]
//   scene: rev (stationary rev sweep), drive (autopilot), launch, brake, skid, crash, idle
//   road, s, camera, wet, snow, precip, storm, daylight, tunnel, sec, tcs, abs, drive
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include "../src/audio/synth.h"
#include "../src/sim/sim.h"
using namespace cr;
int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: sound_render out.wav [scene=drive] [key=value ...]\n");
    return 2;
  }
  std::map<std::string, std::string> a;
  for (int i = 2; i < argc; i++)
    if (const char* e = strchr(argv[i], '=')) a[std::string(argv[i], size_t(e - argv[i]))] = e + 1;
  auto num = [&](const char* k, float d) { return a.count(k) ? std::stof(a[k]) : d; };
  std::string scene = a.count("scene") ? a["scene"] : "drive";
  World w;
  Sim sim(w);
  Synth syn;
  SoundState st;
  st.wet = num("wet", 0);
  st.snow = num("snow", 0);
  st.precip = num("precip", 0);
  st.storm = num("storm", 0);
  st.daylight = num("daylight", 1);
  st.camera = int(num("camera", 0));
  st.volume = num("volume", 1);
  CrInput in{};
  in.auto_gearbox = 1;
  in.abs_on = num("abs", 1);
  in.tcs_on = num("tcs", 1);
  in.car = num("car", 0);
  in.drivetrain = num("drive", in.car == 2 ? 1 : 0);
  Weather we{st.wet, st.snow};
  sim.placeOnRoad(int(num("road", 0)), num("s", 30));
  sim.tick(in, we);  // applies the car choice
  float sec = num("sec", 10);
  if (scene == "crash" || scene == "brake" || scene == "skid")
    sim.reg.get<RigidBody>(sim.car).vel = rotate(sim.reg.get<RigidBody>(sim.car).rot, {0, 0, 27});
  constexpr int N = int(kRate / 240);
  std::vector<int16_t> pcm;
  float buf[N * 2];
  for (int i = 0; i < int(sec * 240); i++) {
    float t = i / 240.f;
    in.autopilot = scene == "drive";
    in.throttle = scene == "launch" ? (t > 1) : 0;
    in.brake = scene == "brake" ? (t > .5f) : 0;
    if (scene == "skid") {
      in.steer = t > .4f ? 1 : 0;
      in.handbrake = t > .8f && t < 2.2f;
      in.throttle = .6f;
    }
    if (scene == "crash") in.steer = t > .1f ? .5f : 0;
    sim.tick(in, we);
    sim.fillSound(st);
    if (scene == "rev") {  // synth alone: idle, sweep to the limiter, lift, idle
      st.speed = 0;
      st.throttle = t > 1 && t < 5 ? 1 : 0;
      const VehicleSpec& v = vehicle(int(in.car));
      st.rpm = t < 1   ? v.idle
               : t < 5 ? mixf(v.idle, v.redline, (t - 1) / 4)
                       : std::max(v.idle, v.redline - (t - 5) * v.redline * .45f);
    }
    if (a.count("tunnel")) st.tunnel = num("tunnel", 0);
    syn.render(buf, N, st);
    for (float x : buf) pcm.push_back(int16_t(x * 32767));
  }
  FILE* f = fopen(argv[1], "wb");
  if (!f) {
    perror(argv[1]);
    return 1;
  }
  uint32_t bytes = uint32_t(pcm.size() * 2),
           v[] = {36 + bytes, 16, 0x00020001, 48000, 192000, 0x00100004, bytes};
  fwrite("RIFF", 1, 4, f);
  fwrite(&v[0], 4, 1, f);
  fwrite("WAVEfmt ", 1, 8, f);
  fwrite(&v[1], 4, 5, f);
  fwrite("data", 1, 4, f);
  fwrite(&v[6], 4, 1, f);
  fwrite(pcm.data(), 1, bytes, f);
  fclose(f);
}
