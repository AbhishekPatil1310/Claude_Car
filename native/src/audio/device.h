// Sound card output. Owns the synth and feeds it the latest SoundState.
#pragma once
#include <memory>
#include <string>
#include "sound_state.h"
namespace cr {
class AudioDevice {
 public:
  AudioDevice();
  ~AudioDevice();
  bool start(std::string& error);  // false when no output device can be opened
  void stop();
  void publish(const SoundState& s);  // any one thread, never blocks the callback

 private:
  struct Impl;
  std::unique_ptr<Impl> p_;
};
}  // namespace cr
