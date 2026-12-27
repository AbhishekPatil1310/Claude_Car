// The synthesiser is deterministic, so its behaviour can be measured offline.
#include <chrono>
#include <cstdio>
#include <vector>
#include "../src/audio/synth.h"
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
using Buf = std::vector<float>;
static Buf play(Synth& y, const SoundState& s, float sec) {
  Buf b(size_t(sec * 100) * 960);
  for (size_t i = 0; i < b.size(); i += 960) y.render(&b[i], 480, s);
  return b;
}
static float rms(const Buf& b, size_t from = 0) {
  double e = 0;
  for (size_t i = from; i < b.size(); i++) e += b[i] * b[i];
  return float(std::sqrt(e / double(b.size() - from)));
}
static float db(float x) {
  return 20 * std::log10(x + 1e-9f);
}
/// Magnitude at one frequency (mono, Hann window).
static float tone(const Buf& b, float hz) {
  double c = 0, s = 0;
  size_t n = b.size() / 2;
  for (size_t i = 0; i < n; i++) {
    double w = .5 - .5 * std::cos(2 * M_PI * i / n), p = 2 * M_PI * hz * i / kRate,
           x = b[2 * i] + b[2 * i + 1];
    c += x * w * std::cos(p);
    s += x * w * std::sin(p);
  }
  return float(std::sqrt(c * c + s * s) / n);
}
static SoundState cruise() {
  SoundState s;
  s.volume = 1;
  for (auto& w : s.w) w.load = 1;
  return s;
}
int main() {
  for (float rpm : {900.f, 3000.f, 6000.f, 8000.f}) {
    Synth y;
    SoundState s = cruise();
    s.rpm = rpm;
    s.throttle = rpm > 1000;
    play(y, s, .5f);
    Buf b = play(y, s, 1);
    float f = rpm / 60 * 5, on = tone(b, f), off = std::max(tone(b, f * 1.09f), tone(b, f * .91f));
    CHECK(on > off * 5, "V10 at %.0f rpm fires at %.0f Hz (%.0f dB above neighbours, level %.1f dB)", rpm, f,
          db(on / off), db(rms(b)));
  }
  {  // Each engine has its own firing rate, and only the cross-plane V8 burbles.
    float half[3], level[3], low[3];
    for (int c = 0; c < 3; c++) {
      Synth y;
      SoundState s = cruise();
      s.car = c;
      s.rpm = 3600;  // 60 rev/s
      s.throttle = 1;
      play(y, s, .6f);
      Buf b = play(y, s, 1);
      float fire = 30.f * engineSpec(c).cyl;
      half[c] = (tone(b, 30) + tone(b, 90) + tone(b, 150) + tone(b, 210)) / tone(b, fire);
      level[c] = db(rms(b));
      float lo = 0, all = 0;
      for (int o = 1; o < 120; o++) {
        float m = tone(b, o * 30.f);
        lo += m * o * 30;
        all += m;
      }
      low[c] = lo / all;
      CHECK(tone(b, fire) > 5 * tone(b, fire * 1.06f),
            "car %d fires at %.0f Hz (level %.1f dB, half orders %.2f, centre %.0f Hz)", c, fire, level[c],
            half[c], low[c]);
    }
    CHECK(half[2] > half[1] * 3, "cross-plane burble is %.1f times the flat-plane's", half[2] / half[1]);
    CHECK(low[2] < low[0] && low[0] < low[1], "muscle is deepest, desert racer brightest");
    CHECK(std::fabs(level[1] - level[0]) < 5 && std::fabs(level[2] - level[0]) < 5,
          "the three are about equally loud");
  }
  {
    Synth y;
    SoundState s = cruise();
    s.rpm = 5000;
    s.speed = 30;
    s.throttle = 1;
    float open = rms(play(y, s, 1), 48000);
    s.throttle = 0;
    play(y, s, 3);
    float shut = rms(play(y, s, 1));
    CHECK(open > shut * 1.5f, "full throttle is louder than closed (%.1f dB)", db(open / shut));
    s.paused = true;
    play(y, s, 1);
    float p = rms(play(y, s, 1));
    CHECK(p < shut * .15f, "pausing silences the car (%.1f dB)", db(p));
    s.paused = false;
    s.volume = 0;
    play(y, s, 2);
    CHECK(rms(play(y, s, 1)) < 1e-5f, "zero volume is silent");
  }
  {
    auto level = [](auto set) {
      Synth y;
      SoundState s = cruise();
      s.speed = 20;
      set(s);
      play(y, s, 1);
      return rms(play(y, s, 1));
    };
    float roll = level([](SoundState&) {});
    float squeal = level([](SoundState& s) {
      for (auto& w : s.w) w.slip = 2.2f, w.slide = 8;
    });
    float ice = level([](SoundState& s) {
      for (auto& w : s.w) w.slip = 2.2f, w.slide = 8, w.surf = int(Surf::Ice);
    });
    float rain = level([](SoundState& s) { s.wet = s.precip = 1; });
    CHECK(squeal > roll * 1.6f, "sliding on tarmac squeals (+%.1f dB)", db(squeal / roll));
    CHECK(ice < squeal * .7f, "sliding on ice does not (%.1f dB)", db(ice / squeal));
    CHECK(rain > roll * 1.15f, "rain is audible (+%.1f dB)", db(rain / roll));
  }
  {
    Synth y;
    SoundState s = cruise();
    play(y, s, 1);
    float quiet = rms(play(y, s, .3f));
    s.impacts++;
    s.impactSpeed = 12;
    Buf b = play(y, s, .3f);
    CHECK(rms(b) > quiet * 3, "a crash is heard (+%.1f dB)", db(rms(b) / quiet));
    play(y, s, 3);
    float after = rms(play(y, s, .3f));
    CHECK(after < quiet * 1.4f, "and dies away (%.1f dB)", db(after / quiet));
  }
  {  // Worst case: everything at once, then random jumps in every parameter.
    Synth y;
    Noise r(3);
    float peak = 0, bad = 0;
    auto t0 = std::chrono::steady_clock::now();
    constexpr int kBlocks = 3000;
    Buf b(960);
    for (int i = 0; i < kBlocks; i++) {
      SoundState s = cruise();
      s.rpm = r.range(0, 9000);
      s.throttle = r.uni();
      s.speed = r.range(0, 90);
      s.camera = int(r.next() % 5u);
      s.car = i / 100 % 3;
      s.gear = int(r.next() % 7u);
      s.impacts = uint32_t(i / 9);
      s.impactSpeed = r.range(0, 40);
      s.scrape = r.range(0, 40);
      s.wet = r.uni();
      s.precip = s.storm = 1;
      s.tunnel = r.uni();
      s.horn = i & 64;
      s.damage = r.uni();
      for (auto& w : s.w)
        w = {r.range(0, 9), r.range(0, 40), r.range(0, 5), r.range(-3, 3), int(r.next() % 8u), true, false};
      y.render(b.data(), 480, s);
      for (float x : b) {
        if (!std::isfinite(x)) bad++;
        peak = std::max(peak, std::fabs(x));
      }
    }
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    CHECK(bad == 0 && peak < 1, "no NaN or clipping under abuse (peak %.3f)", peak);
    CHECK(sec < kBlocks * .01 * .4, "synth costs %.1f%% of one core", sec / (kBlocks * .01) * 100);
  }
  printf("%s (%d failures)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
