#include "device.h"
#include <mutex>
#include "synth.h"
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>
namespace cr {
struct AudioDevice::Impl {
  Synth synth;
  std::mutex m;
  SoundState shared, live;
  ma_device dev{};
  bool open = false;
  static void callback(ma_device* d, void* out, const void*, ma_uint32 n) {
    Impl& i = *static_cast<Impl*>(d->pUserData);
    // Never wait here: a missed update is inaudible, a missed deadline is not.
    if (i.m.try_lock()) {
      i.live = i.shared;
      i.m.unlock();
    }
    i.synth.render(static_cast<float*>(out), int(n), i.live);
  }
};
AudioDevice::AudioDevice() : p_(std::make_unique<Impl>()) {}
AudioDevice::~AudioDevice() {
  stop();
}
bool AudioDevice::start(std::string& error) {
  if (p_->open) return true;
  ma_device_config c = ma_device_config_init(ma_device_type_playback);
  c.playback.format = ma_format_f32;
  c.playback.channels = 2;
  c.sampleRate = ma_uint32(kRate);
  c.periodSizeInMilliseconds = 10;
  c.periods = 3;
  c.dataCallback = Impl::callback;
  c.pUserData = p_.get();
  c.pulse.pStreamNamePlayback = "Carrace";
  ma_result r = ma_device_init(nullptr, &c, &p_->dev);
  if (r == MA_SUCCESS) {
    r = ma_device_start(&p_->dev);
    if (r == MA_SUCCESS) return p_->open = true;
    ma_device_uninit(&p_->dev);
  }
  error = std::string("no sound: ") + ma_result_description(r);
  return false;
}
void AudioDevice::stop() {
  if (!p_->open) return;
  ma_device_uninit(&p_->dev);
  p_->open = false;
}
void AudioDevice::publish(const SoundState& s) {
  std::lock_guard<std::mutex> l(p_->m);
  p_->shared = s;
}
}  // namespace cr
