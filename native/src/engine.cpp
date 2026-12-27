// Owns the threads and the C ABI. Four clocks run independently:
//   simulation thread : fixed 240 Hz ticks
//   audio callback    : synthesises sound from the latest physics tick
//   render thread     : own EGL context sharing Flutter's textures, <= 60 fps
//   Flutter threads   : write CrInput, read CrTelemetry, composite the texture
#include <EGL/egl.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "audio/device.h"
#include "render/renderer.h"
#include <stb_image_write.h>
using namespace cr;
using Clock = std::chrono::steady_clock;
namespace {
CrEngine* g_live = nullptr;
struct Spot {
  int road;
  float s;
  int dir;
  float x, z, heading;
};
// Scenic jump targets, mirrored by kSpots in lib/game/game_settings.dart.
constexpr Spot kSpots[] = {{0, 30, 1, 0, 0, 0},          {0, 5330, 1, 0, 0, 0}, {1, 1180, 1, 0, 0, 0},
                           {-1, 0, 1, 560, -2330, 1.2f}, {2, 420, 1, 0, 0, 0},  {3, 700, 1, 0, 0, 0},
                           {1, 7780, 1, 0, 0, 0},        {1, 3900, 1, 0, 0, 0}, {-1, 0, 1, -700, 925, 1.45f}};
static_assert(sizeof(CrInput) == 40 * 4 && sizeof(CrTelemetry) == 56 * 4,
              "update lib/engine/engine_bindings.dart");
}  // namespace
struct CrEngine {
  CrInput in{};
  CrTelemetry tel{};
  World world;
  Sim sim{world};
  std::unique_ptr<Renderer> ren;
  std::string assets;
  std::mutex err_m;
  std::string err;
  std::thread simT, renT;
  std::atomic<bool> run{false}, reload{false};
  EGLDisplay dpy = EGL_NO_DISPLAY;
  EGLContext ctx = EGL_NO_CONTEXT;
  CrFrameCallback cb = nullptr;
  void* user = nullptr;
  std::mutex snap_m;
  Snapshot a, b;
  Clock::time_point bAt = Clock::now();
  std::atomic<float> wet{0}, snow{0}, precip{0}, storm{0}, daylight{1};
  AudioDevice audio;
  SoundState snd;
  float simUs = 0;
  std::mutex dent_m;
  std::vector<std::pair<vec3, std::pair<vec3, float>>> dents;
  float tele = 0;
  bool telePrimed = false;
  std::atomic<int> w{1280}, h{720};
  std::mutex shot_m;
  std::string shot;
  Environment env;
  struct Frame {
    GLuint tex = 0, fbo = 0;
    int w = 0, h = 0;
  } fr[3];
  std::atomic<int> ready{-1};
  int cur = 0;
  bool glOk = false;

  void applyRequests() {
    if (!telePrimed) {
      tele = in.teleport;
      telePrimed = true;
    }
    if (in.teleport != tele) {
      tele = in.teleport;
      const Spot& s = kSpots[std::max(
          0, std::min(int(sizeof kSpots / sizeof *kSpots) - 1, int(in.teleport_target + .5f)))];
      if (s.road >= 0)
        sim.placeOnRoad(s.road, s.s, s.dir);
      else
        sim.teleport({s.x, 0, s.z}, s.heading);
    }
    std::lock_guard<std::mutex> l(dent_m);
    for (auto& d : dents) sim.deform(d.first, d.second.first, d.second.second);
    dents.clear();
  }
  void publishSound() {
    snd.wet = wet;
    snd.snow = snow;
    snd.precip = precip;
    snd.storm = storm;
    snd.daylight = daylight;
    snd.camera = int(in.camera + .5f);
    snd.paused = in.paused > .5f;
    snd.horn = in.horn > .5f;
    snd.volume = tel.ready == 1 ? sat(in.volume) : 0;  // silent while the world loads
    audio.publish(snd);
  }
  void simLoop() {
    std::string why;
    bool sound = audio.start(why);
    tel.audio = sound ? 1.f : -1.f;
    if (!sound) fprintf(stderr, "carrace: %s\n", why.c_str());
    auto next = Clock::now();
    const auto step = std::chrono::nanoseconds(int64_t(1e9 * kTick));
    while (run) {
      auto now = Clock::now();
      if (now < next) {
        std::this_thread::sleep_until(next);
        continue;
      }
      if (now - next > std::chrono::milliseconds(100)) next = now;  // never spiral after a stall
      next += step;
      applyRequests();
      if (in.paused > .5f) {
        publishSound();
        continue;
      }
      Weather we{wet, snow};
      sim.tick(in, we);
      sim.fillSound(snd);
      publishSound();
      Snapshot s = sim.snapshot();
      std::lock_guard<std::mutex> l(snap_m);
      a = b;
      b = s;
      bAt = Clock::now();
      simUs = simUs * .99f + std::chrono::duration<float, std::micro>(bAt - now).count() * .01f;
      sim.fillTelemetry(tel);
    }
    audio.stop();
  }
  static Snapshot lerp(const Snapshot& a, const Snapshot& b, float t) {
    if (a.teleports != b.teleports) return b;
    Snapshot o = b;
    o.time = a.time + (b.time - a.time) * t;
    o.pos = mix(a.pos, b.pos, t);
    o.rot = nlerp(a.rot, b.rot, t);
    for (int i = 0; i < 4; i++) {
      o.w[i].comp = mixf(a.w[i].comp, b.w[i].comp, t);
      o.w[i].spin = mixf(a.w[i].spin, b.w[i].spin, t);
      o.w[i].steer = mixf(a.w[i].steer, b.w[i].steer, t);
    }
    return o;
  }
  bool initGL() {
    if (glOk) return true;
    ren = std::make_unique<Renderer>(world, assets);
    glOk = ren->init();
    if (!glOk) {
      std::lock_guard<std::mutex> l(err_m);
      err = ren->error();
    }
    return glOk;
  }
  void ensureFrame(Frame& f, int W, int H) {
    if (f.w == W && f.h == H) return;
    if (f.fbo) glDeleteFramebuffers(1, &f.fbo);
    if (f.tex) glDeleteTextures(1, &f.tex);
    f.tex = makeTex(GL_TEXTURE_2D, GL_RGBA8, W, H);
    f.fbo = makeFbo({f.tex});
    f.w = W;
    f.h = H;
  }
  void frame(const Snapshot& s, float dt, bool offline) {
    int W = std::max(64, w.load()), H = std::max(64, h.load());
    if (reload.exchange(false)) {
      ren->reloadShaders();
      if (!ren->error().empty()) {
        std::lock_guard<std::mutex> l(err_m);
        err = ren->error();
      }
    }
    env.jumped = false;
    env.update(in, dt, offline || ren->eye().y == 0);
    wet = env.wet;
    snow = env.snow;
    precip = env.precip;
    storm = env.storm;
    daylight = env.daylight;
    ren->resize(W, H, clampf(in.render_scale, .35f, 1.f), std::max(0, std::min(2, int(in.quality + .5f))));
    // Triple buffering: never draw into the texture Flutter may be sampling.
    int idx = cur;
    Frame& f = fr[idx];
    ensureFrame(f, W, H);
    ren->render(s, sim, in, env, dt, f.fbo, offline);
    {
      std::lock_guard<std::mutex> l(shot_m);
      if (!shot.empty()) {
        std::vector<uint8_t> px(size_t(W) * H * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, f.fbo);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        for (size_t i = 3; i < px.size(); i += 4) px[i] = 255;
        stbi_write_png_compression_level = 4;
        if (!stbi_write_png(shot.c_str(), W, H, 4, px.data(), W * 4)) {
          std::lock_guard<std::mutex> e(err_m);
          err = "cannot write " + shot;
        }
        shot.clear();
      }
    }
    tel.time_of_day = env.tod;
    tel.gpu_ms = ren->gpuMs;
    tel.streaming = float(ren->pendingStream());
    tel.sim_us = simUs;
    tel.ready = 1;
  }
  void renderLoop() {
    eglBindAPI(EGL_OPENGL_ES_API);
    if (!eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) {
      std::lock_guard<std::mutex> l(err_m);
      err = "eglMakeCurrent failed on render thread";
      tel.ready = -1;
      if (cb) cb(user);
      return;
    }
    if (!initGL()) {
      tel.ready = -1;
      if (cb) cb(user);
      return;
    }
    auto last = Clock::now();
    float fps = 60;
    int n = 0;
    const bool logFps = getenv("CR_FPS") != nullptr;
    while (run) {
      auto t0 = Clock::now();
      float dt = std::chrono::duration<float>(t0 - last).count();
      last = t0;
      Snapshot s;
      {
        std::lock_guard<std::mutex> l(snap_m);
        s = lerp(a, b, sat(std::chrono::duration<float>(t0 - bAt).count() / kTick));
      }
      if (in.paused > .5f) s = b;
      frame(s, std::min(dt, .1f), false);
      GLsync k = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
      while (run) {
        GLenum r = glClientWaitSync(k, GL_SYNC_FLUSH_COMMANDS_BIT, 100000000);
        if (r != GL_TIMEOUT_EXPIRED) break;
      }
      glDeleteSync(k);
      ready = cur;
      cur = (cur + 1) % 3;
      fps = mixf(fps, 1.f / std::max(dt, 1e-3f), .08f);
      tel.fps = fps;
      if (cb) cb(user);
      if (logFps && ++n % 120 == 0)
        fprintf(stderr, "%.1f fps, gpu %.1f ms, sim tick %.0f us, %dx%d\n", fps, ren->gpuMs, simUs, w.load(),
                h.load());
      auto spare = std::chrono::microseconds(16400) - (Clock::now() - t0);
      if (spare.count() > 0) std::this_thread::sleep_for(spare);
    }
    ren->destroy();
    ren.reset();
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  }
};
extern "C" {
CrEngine* cr_create(const char* dir) {
  if (g_live) return g_live;  // survives Flutter hot restart
  auto* e = new CrEngine;
  e->assets = dir;
  CrInput& i = e->in;
  i.abs_on = i.tcs_on = i.auto_gearbox = 1;
  i.time_of_day = 9;
  i.headlights = 2;
  i.render_scale = .75f;
  i.quality = 1;
  i.motion_blur = .5f;
  i.photo_dist = 6;
  i.photo_fov = 45;
  i.volume = .8f;
  e->a = e->b = e->sim.snapshot();
  return g_live = e;
}
void cr_stop(CrEngine* e) {
  if (!e) return;
  e->run = false;
  if (e->simT.joinable()) e->simT.join();
  if (e->renT.joinable()) e->renT.join();
  e->cb = nullptr;
}
void cr_destroy(CrEngine* e) {
  if (!e) return;
  cr_stop(e);
  if (e->ctx != EGL_NO_CONTEXT) eglDestroyContext(e->dpy, e->ctx);
  if (g_live == e) g_live = nullptr;
  delete e;
}
CrEngine* cr_current(void) {
  return g_live;
}
CrInput* cr_input(CrEngine* e) {
  return &e->in;
}
CrTelemetry* cr_telemetry(CrEngine* e) {
  return &e->tel;
}
void cr_resize(CrEngine* e, int32_t w, int32_t h) {
  e->w = std::max(64, std::min(w, 4096));
  e->h = std::max(64, std::min(h, 4096));
}
void cr_screenshot(CrEngine* e, const char* p) {
  std::lock_guard<std::mutex> l(e->shot_m);
  e->shot = p;
}
void cr_reload_shaders(CrEngine* e) {
  e->reload = true;
}
void cr_deform(CrEngine* e, float px, float py, float pz, float dx, float dy, float dz, float r) {
  std::lock_guard<std::mutex> l(e->dent_m);
  e->dents.push_back({{px, py, pz}, {{dx, dy, dz}, r}});
}
int32_t cr_last_error(CrEngine* e, char* out, int32_t cap) {
  std::lock_guard<std::mutex> l(e->err_m);
  int n = int(e->err.size());
  if (cap > 0) {
    int c = std::min(n, cap - 1);
    std::memcpy(out, e->err.data(), c);
    out[c] = 0;
  }
  return n;
}
int32_t cr_attach_current_context(CrEngine* e, CrFrameCallback cb, void* user) {
  if (e->run) return 1;
  EGLContext host = eglGetCurrentContext();
  EGLDisplay d = eglGetCurrentDisplay();
  auto fail = [&](const char* m) {
    std::lock_guard<std::mutex> l(e->err_m);
    e->err = m;
    e->tel.ready = -1;
    return 0;
  };
  if (host == EGL_NO_CONTEXT || d == EGL_NO_DISPLAY) return fail("Flutter is not rendering through EGL");
  EGLint id = 0, n = 0;
  eglQueryContext(d, host, EGL_CONFIG_ID, &id);
  EGLConfig c = nullptr;
  EGLint ca[] = {EGL_CONFIG_ID, id, EGL_NONE};
  if (!eglChooseConfig(d, ca, &c, 1, &n) || n < 1) c = nullptr;
  EGLenum api = eglQueryAPI();
  eglBindAPI(EGL_OPENGL_ES_API);
  EGLint at[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE};
  e->ctx = eglCreateContext(d, c, host, at);
  EGLint er = eglGetError();
  eglBindAPI(api);
  if (e->ctx == EGL_NO_CONTEXT) {
    char m[96];
    snprintf(m, sizeof m, "cannot create shared OpenGL ES 3.2 context (EGL 0x%x)", er);
    return fail(m);
  }
  e->dpy = d;
  e->cb = cb;
  e->user = user;
  e->run = true;
  e->simT = std::thread([e] { e->simLoop(); });
  e->renT = std::thread([e] { e->renderLoop(); });
  return 1;
}
int32_t cr_acquire_frame(CrEngine* e, uint32_t* name, uint32_t* w, uint32_t* h) {
  int i = e->ready.load();
  if (i < 0) return 0;
  *name = e->fr[i].tex;
  *w = uint32_t(e->fr[i].w);
  *h = uint32_t(e->fr[i].h);
  return 1;
}
int32_t cr_render_offline(CrEngine* e, float dt) {
  if (!e->initGL()) return 0;
  e->applyRequests();
  Weather we{e->wet, e->snow};
  if (e->in.paused < .5f)
    for (int i = 0, n = int(dt / kTick + .5f); i < n; i++) e->sim.tick(e->in, we);
  e->b = e->sim.snapshot();
  e->sim.fillTelemetry(e->tel);
  e->frame(e->b, dt, true);
  return 1;
}
}
