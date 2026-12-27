#include "renderer.h"
#include <EGL/egl.h>
#include <chrono>
#include <string>
#include <thread>
namespace cr {
namespace {
constexpr float kNear = .06f, kShRange = 1200;
constexpr int kRutRes = 2048;
constexpr float kRutSize = 61.44f, kTopHalf = 64;
constexpr int kEnv = 128, kEnvMips = 6, kIrr = 16;
constexpr float kTreeCut = 115;  // metres: real geometry inside, impostors outside
void depthState(bool test, bool write, GLenum f = GL_GREATER) {
  if (test)
    glEnable(GL_DEPTH_TEST);
  else
    glDisable(GL_DEPTH_TEST);
  glDepthMask(write);
  glDepthFunc(f);
}
void del(GLuint& t) {
  if (t) glDeleteTextures(1, &t);
  t = 0;
}
float lum3(vec3 c) {
  return c.x * .2126f + c.y * .7152f + c.z * .0722f;
}
void delF(GLuint& f) {
  if (f) glDeleteFramebuffers(1, &f);
  f = 0;
}
/// CR_PROFILE=1: serialises passes with glFinish and prints mean cost of each.
struct Profiler {
  bool on = getenv("CR_PROFILE") != nullptr;
  std::chrono::steady_clock::time_point t;
  std::vector<std::pair<const char*, double>> acc;
  int frames = 0;
  void begin() {
    if (on) {
      glFinish();
      t = std::chrono::steady_clock::now();
    }
  }
  void mark(const char* n) {
    if (!on) return;
    glFinish();
    auto now = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(now - t).count();
    t = now;
    for (auto& a : acc)
      if (a.first == n) {
        a.second += ms;
        return;
      }
    acc.push_back({n, ms});
  }
  void end() {
    if (on && ++frames == 60) {
      for (auto& a : acc) {
        fprintf(stderr, "%s %.2f  ", a.first, a.second / 60);
        a.second = 0;
      }
      fprintf(stderr, "\n");
      frames = 0;
    }
  }
} g_prof;
}  // namespace
Renderer::Renderer(const World& w, std::string a)
    : w_(w), assets_(std::move(a)), stream_(w, 4), camGround_(w) {
  lib_.dir = assets_ + "/shaders";
}

void Renderer::buildPrograms() {
  lib_.error.clear();
  auto set = [&](const char* v, const char* f, std::vector<std::string> d = {}) {
    auto w = [&](const char* k) {
      auto e = d;
      e.push_back(k);
      return e;
    };
    return Set{lib_.build(v, f, w("GBUFFER")), lib_.build(v, f, w("DEPTH_ONLY")),
               lib_.build(v, f, w("REFLECTION"))};
  };
  const char* fs = "fullscreen.vert";
  terrain_ = set("terrain.vert", "terrain.frag");
  road_ = set("road.vert", "road.frag");
  carP_ = set("car.vert", "car.frag");
  prop_ = set("prop.vert", "prop.frag");
  propI_ = set("prop.vert", "prop.frag", {"INSTANCED"});
  tree_ = set("tree.vert", "tree.frag");
  imp_ = set("impostor.vert", "impostor.frag");
  grassP_ = set("grass.vert", "grass.frag");
  impBake_ = lib_.build("tree.vert", "tree.frag", {"IMPOSTOR_BAKE"});
  skyLut_ = lib_.build(fs, "sky_lut.frag");
  env_ = lib_.build(fs, "env.frag");
  deferred_ = lib_.build(fs, "deferred.frag");
  water_ = lib_.build("water.vert", "water.frag");
  glass_ = lib_.build("car.vert", "glass.frag");
  linDepth_ = lib_.build(fs, "lindepth.frag");
  ssao_ = lib_.build(fs, "ssao.frag");
  ssaoBlur_ = lib_.build(fs, "ssao_blur.frag");
  vol_ = lib_.build(fs, "volumetric.frag");
  volApply_ = lib_.build(fs, "volume_apply.frag");
  particle_ = lib_.build("particle.vert", "particle.frag");
  precip_ = lib_.build("precip.vert", "precip.frag");
  rutP_ = lib_.build("rut.vert", "rut.frag");
  taa_ = lib_.build(fs, "taa.frag");
  velMax_ = lib_.build(fs, "velmax.frag");
  mblur_ = lib_.build(fs, "motionblur.frag");
  bloom_ = lib_.build(fs, "bloom.frag");
  expo_ = lib_.build(fs, "exposure.frag");
  tone_ = lib_.build(fs, "tonemap.frag");
  copy_ = lib_.build(fs, "copy.frag");
  planarSky_ = lib_.build(fs, "planar_sky.frag");
}
void Renderer::bakeMaterials() {
  const int N = 1024, L = 10;
  matA_ = makeTex(GL_TEXTURE_2D_ARRAY, GL_SRGB8_ALPHA8, N, N, L, 11, GL_LINEAR, GL_REPEAT);
  matB_ = makeTex(GL_TEXTURE_2D_ARRAY, GL_RGBA8, N, N, L, 11, GL_LINEAR, GL_REPEAT);
  GLuint ht = makeTex(GL_TEXTURE_2D, GL_R32F, N, N, 1, 1, GL_LINEAR, GL_REPEAT), hf = makeFbo({ht}), f;
  glGenFramebuffers(1, &f);
  GLenum b[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
  glViewport(0, 0, N, N);
  depthState(false, false);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  for (int i = 0; i < L; i++) {
    std::string def = "LAYER " + std::to_string(i);
    Program hp = lib_.build("fullscreen.vert", "bake_material.frag", {def, "HEIGHT_PASS"}),
            mp = lib_.build("fullscreen.vert", "bake_material.frag", {def});
    if (!hp.id || !mp.id) return;
    glBindFramebuffer(GL_FRAMEBUFFER, hf);
    hp.use();
    full();
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, b[0], matA_, 0, i);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, b[1], matB_, 0, i);
    glDrawBuffers(2, b);
    mp.use();
    bindTex(U_A, GL_TEXTURE_2D, ht);
    full();
    glFlush();
    glDeleteProgram(hp.id);
    glDeleteProgram(mp.id);
  }
  glDeleteFramebuffers(1, &f);
  glDeleteFramebuffers(1, &hf);
  glDeleteTextures(1, &ht);
  for (GLuint t : {matA_, matB_}) {
    glBindTexture(GL_TEXTURE_2D_ARRAY, t);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, 4);
  }
}
bool Renderer::init() {
  const char* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
  if (!ext) ext = "";
  for (const char* need : {"GL_EXT_clip_control", "GL_EXT_color_buffer_float"})
    if (!std::strstr(ext, need)) {
      lib_.error += std::string("GPU driver lacks ") + need + "\n";
      return false;
    }
  buildPrograms();
  if (!lib_.error.empty()) return false;
  for (int i = 0; i < kVehicles; i++)
    if (!cars_[i].load(assets_ + "/models/" + vehicle(i).model, lib_.error)) return false;
  reinterpret_cast<PFNGLCLIPCONTROLEXTPROC>(eglGetProcAddress("glClipControlEXT"))(GL_LOWER_LEFT_EXT,
                                                                                   GL_ZERO_TO_ONE_EXT);
  glGenVertexArrays(1, &emptyVao_);
  glBindVertexArray(emptyVao_);
  glGenBuffers(1, &ubo_);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
  glBufferData(GL_UNIFORM_BUFFER, sizeof u_, nullptr, GL_DYNAMIC_DRAW);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo_);
  bakeMaterials();
  if (!lib_.error.empty()) return false;
  veg_.build();
  veg_.bakeImpostors(impBake_);
  stream_.initGL();
  glGenBuffers(1, &dynVbo_);
  glGenVertexArrays(1, &partVao_);
  glBindVertexArray(partVao_);
  glGenBuffers(1, &partVbo_);
  glBindBuffer(GL_ARRAY_BUFFER, partVbo_);
  glBufferData(GL_ARRAY_BUFFER, Particles::kMax * sizeof(ParticleGpu), nullptr, GL_STREAM_DRAW);
  for (int i = 0; i < 3; i++) {
    glEnableVertexAttribArray(i);
    glVertexAttribPointer(i, 4, GL_FLOAT, false, 48, (void*)(intptr_t)(i * 16));
    glVertexAttribDivisor(i, 1);
  }
  glGenVertexArrays(1, &rutVao_);
  glBindVertexArray(rutVao_);
  glGenBuffers(1, &rutVbo_);
  glBindBuffer(GL_ARRAY_BUFFER, rutVbo_);
  for (int i = 0; i < 2; i++) {
    glEnableVertexAttribArray(i);
    glVertexAttribPointer(i, 4, GL_FLOAT, false, 32, (void*)(intptr_t)(i * 16));
  }
  glBindVertexArray(emptyVao_);
  rut_ = makeTex(GL_TEXTURE_2D, GL_RGBA16F, kRutRes, kRutRes, 1, 1, GL_LINEAR, GL_REPEAT);
  rutFbo_ = makeFbo({rut_});
  top_ = makeTex(GL_TEXTURE_2D, GL_DEPTH_COMPONENT32F, 256, 256, 1, 1, GL_NEAREST);
  topFbo_ = makeFbo({}, top_);
  sky_ = makeTex(GL_TEXTURE_2D, GL_RGBA16F, 192, 128);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  skyFbo_ = makeFbo({sky_});
  envRaw_ = makeTex(GL_TEXTURE_CUBE_MAP, GL_RGBA16F, kEnv, kEnv, 1, 8);
  envF_ = makeTex(GL_TEXTURE_CUBE_MAP, GL_RGBA16F, kEnv, kEnv, 1, kEnvMips);
  irr_ = makeTex(GL_TEXTURE_CUBE_MAP, GL_RGBA16F, kIrr, kIrr);
  glGenFramebuffers(1, &cubeFbo_);
  lut_ = makeTex(GL_TEXTURE_3D, GL_RGBA8, 32, 32, 32);
  for (int i = 0; i < 2; i++) {
    exp_[i] = makeTex(GL_TEXTURE_2D, GL_R16F, 1, 1, 1, 1, GL_NEAREST);
    expFbo_[i] = makeFbo({exp_[i]});
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
  }
  glGenSamplers(1, &sampCmp_);
  glGenSamplers(1, &sampRaw_);
  for (GLuint s : {sampCmp_, sampRaw_}) {
    GLint f = s == sampCmp_ ? GL_LINEAR : GL_NEAREST;
    glSamplerParameteri(s, GL_TEXTURE_MIN_FILTER, f);
    glSamplerParameteri(s, GL_TEXTURE_MAG_FILTER, f);
    glSamplerParameteri(s, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(s, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  glSamplerParameteri(sampCmp_, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
  glSamplerParameteri(sampCmp_, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  glBindSampler(U_SHCMP, sampCmp_);
  glBindSampler(U_SHRAW, sampRaw_);
  glGenQueries(4, q_timer_);
  if (GLenum e = glGetError()) {
    lib_.error += "GL error during init: " + std::to_string(e) + "\n";
    return false;
  }
  return true;
}
void Renderer::reloadShaders() {
  buildPrograms();
}
void Renderer::destroy() {
  stream_.destroyGL();
}  // the context itself is torn down right after, which frees the rest

void Renderer::resize(int ow, int oh, float scale, int q) {
  int w = std::max(320, int(ow * scale) & ~1), h = std::max(180, int(oh * scale) & ~1);
  if (w == W_ && h == H_ && ow == outW_ && oh == outH_ && q == q_) return;
  outW_ = ow;
  outH_ = oh;
  W_ = w;
  H_ = h;
  haveHist_ = false;
  if (q != q_) {
    q_ = q;
    shSize_ = q == 2 ? 2048 : q == 1 ? 1536 : 1024;
    del(sh_);
    sh_ = makeTex(GL_TEXTURE_2D_ARRAY, GL_DEPTH_COMPONENT24, shSize_, shSize_, 4);
    for (int i = 0; i < 4; i++) {
      if (!shFbo_[i]) glGenFramebuffers(1, &shFbo_[i]);
      glBindFramebuffer(GL_FRAMEBUFFER, shFbo_[i]);
      glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, sh_, 0, i);
      GLenum n = GL_NONE;
      glDrawBuffers(1, &n);
    }
    frame_ = 0;
  }
  for (GLuint* t : {&g0_, &g1_, &g2_, &vel_, &depth_, &hdr_, &hdrCopy_, &lin_, &aoA_, &aoB_, &volT_,
                    &hist_[0], &hist_[1], &mb_, &tileA_, &tileB_, &shim_, &plan_, &planD_})
    del(*t);
  for (auto& t : bl_) del(t);
  for (GLuint* f : {&fbG_, &fbHdr_, &fbHdrOnly_, &fbCopy_, &fbLin_, &fbAoA_, &fbAoB_, &fbVol_, &fbHist_[0],
                    &fbHist_[1], &fbMb_, &fbTileA_, &fbTileB_, &fbShim_, &fbPlan_})
    delF(*f);
  for (auto& f : fbBl_) delF(f);
  auto T = [](GLenum f, int a, int b, GLenum fl = GL_LINEAR, int lv = 1) {
    return makeTex(GL_TEXTURE_2D, f, a, b, 1, lv, fl);
  };
  int hw = w / 2, hh = h / 2;
  g0_ = T(GL_SRGB8_ALPHA8, w, h, GL_NEAREST);
  g1_ = T(GL_RGBA8, w, h, GL_NEAREST);
  g2_ = T(GL_RGBA8, w, h, GL_NEAREST);
  vel_ = T(GL_RG16F, w, h, GL_NEAREST);
  depth_ = T(GL_DEPTH_COMPONENT32F, w, h, GL_NEAREST);
  hdr_ = T(GL_RGBA16F, w, h);
  hdrCopy_ = T(GL_R11F_G11F_B10F, w, h);
  lin_ = T(GL_R32F, hw, hh, GL_NEAREST);
  aoA_ = T(GL_R8, hw, hh, GL_NEAREST);
  aoB_ = T(GL_R8, hw, hh);
  volT_ = T(GL_R11F_G11F_B10F, w / 4, h / 4);
  for (auto& t : hist_) t = T(GL_RGBA16F, w, h);
  mb_ = T(GL_R11F_G11F_B10F, w, h);
  tileA_ = T(GL_RG16F, (w + 15) / 16, (h + 15) / 16, GL_NEAREST);
  tileB_ = T(GL_RG16F, (w + 15) / 16, (h + 15) / 16, GL_NEAREST);
  shim_ = T(GL_RGBA16F, hw, hh);
  planMips_ = 6;
  plan_ = T(GL_RGBA16F, hw, hh, GL_LINEAR, planMips_);
  planD_ = T(GL_DEPTH_COMPONENT32F, hw, hh, GL_NEAREST);
  int bw = w, bh = h;
  for (int i = 0; i < 6; i++) {
    bw = std::max(2, bw / 2);
    bh = std::max(2, bh / 2);
    blW_[i] = bw;
    blH_[i] = bh;
    bl_[i] = T(GL_R11F_G11F_B10F, bw, bh);
    fbBl_[i] = makeFbo({bl_[i]});
  }
  fbG_ = makeFbo({g0_, g1_, g2_, vel_}, depth_);
  fbHdr_ = makeFbo({hdr_}, depth_);
  fbHdrOnly_ = makeFbo({hdr_});
  fbCopy_ = makeFbo({hdrCopy_});
  fbLin_ = makeFbo({lin_});
  fbAoA_ = makeFbo({aoA_});
  fbAoB_ = makeFbo({aoB_});
  fbVol_ = makeFbo({volT_});
  for (int i = 0; i < 2; i++) fbHist_[i] = makeFbo({hist_[i]});
  fbMb_ = makeFbo({mb_});
  fbTileA_ = makeFbo({tileA_});
  fbTileB_ = makeFbo({tileB_});
  fbShim_ = makeFbo({shim_});
  fbPlan_ = makeFbo({plan_}, planD_);
}

void Renderer::bakeLut(const Environment& e) {
  // Procedural 32^3 grade: filmic contrast, split toning that follows the sun,
  // cooler and flatter in storms. Rebuilt only when the light changes.
  float key = std::floor(e.tod * 6) + e.storm * 40 + e.snow * 7;
  if (std::fabs(key - lutKey_) < .5f) return;
  lutKey_ = key;
  static std::vector<uint8_t> d(32 * 32 * 32 * 4);
  float low = smooth(.42f, .02f, std::fabs(e.trueSun.y)) * (1 - e.storm), night = 1 - e.daylight;
  vec3 shT = mix(vec3{-.008f, .002f, .014f}, vec3{-.010f, .000f, .022f}, night),
       hiT = mix(vec3{.010f, .004f, -.010f}, vec3{.016f, .005f, -.012f}, low) * (1 - night) +
             vec3{-.006f, .002f, .012f} * (night + e.storm * .6f);
  float s = mixf(1.10f, .90f, std::max(e.storm * .8f, night * .5f)), con = mixf(.22f, .12f, e.storm);
  for (int b = 0; b < 32; b++)
    for (int g = 0; g < 32; g++)
      for (int r = 0; r < 32; r++) {
        vec3 c{r / 31.f, g / 31.f, b / 31.f};
        float l = c.x * .2126f + c.y * .7152f + c.z * .0722f;
        vec3 o = vec3{l, l, l} + (c - vec3{l, l, l}) * (s + .12f * (1 - l));
        float w = smooth(.35f, .95f, l), k = smooth(.5f, .0f, l) * smooth(0, .08f, l);
        o += shT * k + hiT * w;
        auto con1 = [&](float v) {
          v = sat(v);
          return mixf(v, v * v * (3 - 2 * v), con);
        };
        uint8_t* p = &d[((b * 32 + g) * 32 + r) * 4];
        p[0] = uint8_t(con1(o.x) * 255 + .5f);
        p[1] = uint8_t(con1(o.y) * 255 + .5f);
        p[2] = uint8_t(con1(o.z) * 255 + .5f);
        p[3] = 255;
      }
  glActiveTexture(GL_TEXTURE0 + U_F);
  glBindTexture(GL_TEXTURE_3D, lut_);
  glTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, 32, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, d.data());
}

void Renderer::updateEnv(const Environment& e, bool fullUpdate) {
  depthState(false, false);
  glDisable(GL_BLEND);
  glBindFramebuffer(GL_FRAMEBUFFER, skyFbo_);
  glViewport(0, 0, 192, 128);
  skyLut_.use();
  skyLut_.v3("uTrueSun", e.trueSun);
  float d = 13 * mixf(1, .30f, e.storm);
  skyLut_.v3("uE0", {d, d, d});
  full();
  bindTex(U_SKY, GL_TEXTURE_2D, sky_);
  env_.use();
  auto face = [&](GLuint tex, int f, int mip, int size, int mode, float r) {
    glBindFramebuffer(GL_FRAMEBUFFER, cubeFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, tex,
                           mip);
    glViewport(0, 0, size, size);
    bindTex(U_ENV, GL_TEXTURE_CUBE_MAP, mode ? envRaw_ : irr_);
    env_.i("uFace", f);
    env_.i("uMode", mode);
    env_.f("uRough", r);
    full();
  };
  // Amortised: capture 6 faces, mip, then prefilter one face/mip per frame.
  constexpr int kSteps = 6 + 1 + kEnvMips * 6 + 6;
  int n = fullUpdate ? kSteps : (q_ > 0 ? 2 : 1);
  if (fullUpdate) envStep_ = 0;
  for (; n > 0; n--) {
    int s = envStep_;
    envStep_ = (envStep_ + 1) % kSteps;
    if (s < 6)
      face(envRaw_, s, 0, kEnv, 0, 0);
    else if (s == 6) {
      bindTex(U_ENV, GL_TEXTURE_CUBE_MAP, envRaw_);
      glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    } else if (s < 7 + kEnvMips * 6) {
      int k = s - 7, m = k / 6;
      face(envF_, k % 6, m, kEnv >> m, 1, std::max(.03f, float(m) / (kEnvMips - 1)));
    } else
      face(irr_, s - 7 - kEnvMips * 6, 0, kIrr, 2, 0);
  }
}

void Renderer::stampRuts(const Sim& sim, vec3 c) {
  // The map is a toroidal window: world xz / size wraps, so scrolling only
  // needs the newly exposed strips cleared.
  glBindFramebuffer(GL_FRAMEBUFFER, rutFbo_);
  glViewport(0, 0, kRutRes, kRutRes);
  vec2 nc{std::floor(c.x / 2) * 2, std::floor(c.z / 2) * 2};
  float px = kRutRes / kRutSize;
  glClearColor(0, 0, 0, 0);
  if (std::fabs(nc.x - rutC_.x) > kRutSize * .5f || std::fabs(nc.y - rutC_.y) > kRutSize * .5f) {
    glClear(GL_COLOR_BUFFER_BIT);
    rutTail_ = std::max(rutTail_, sim.rutCount() > 64 ? sim.rutCount() - 64 : 0u);
  } else {
    glEnable(GL_SCISSOR_TEST);
    for (int ax = 0; ax < 2; ax++) {
      float o = ax ? rutC_.y : rutC_.x, n = ax ? nc.y : nc.x;
      if (o == n) continue;
      float a = n > o ? o + kRutSize / 2 : n - kRutSize / 2, b = n > o ? n + kRutSize / 2 : o - kRutSize / 2;
      int p0 = int(std::floor(a * px)), len = int(std::ceil((b - a) * px));
      p0 = ((p0 % kRutRes) + kRutRes) % kRutRes;
      for (int part = 0; part < 2; part++) {
        int s = part ? 0 : p0, l = part ? p0 + len - kRutRes : std::min(len, kRutRes - p0);
        if (l <= 0) continue;
        if (ax)
          glScissor(0, s, kRutRes, l);
        else
          glScissor(s, 0, l, kRutRes);
        glClear(GL_COLOR_BUFFER_BIT);
      }
    }
    glDisable(GL_SCISSOR_TEST);
  }
  rutC_ = nc;
  uint32_t head = sim.rutCount();
  if (head - rutTail_ > Sim::kRuts - 64) rutTail_ = head - (Sim::kRuts - 64);
  rutV_.clear();
  for (; rutTail_ != head; rutTail_++) {
    RutStamp s = sim.rut(rutTail_);
    vec3 d = s.b - s.a;
    float l = std::sqrt(d.x * d.x + d.z * d.z);
    if (l < 1e-3f || l > 2) continue;
    vec2 t{d.x / l, d.z / l}, sd{t.y, -t.x};
    float w = s.width * .5f * 1.45f;
    vec2 a{s.a.x - t.x * .012f, s.a.z - t.y * .012f}, b{s.b.x + t.x * .012f, s.b.z + t.y * .012f};
    if (std::fabs(b.x - nc.x) > kRutSize * .48f || std::fabs(b.y - nc.y) > kRutSize * .48f) continue;
    vec2 base{std::floor(b.x / kRutSize), std::floor(b.y / kRutSize)};
    vec2 q[4] = {a - sd * w, a + sd * w, b + sd * w, b - sd * w};
    float ac[4] = {-1, 1, 1, -1}, al[4] = {0, 0, l, l};
    vec2 c0 = (a + b) * (.5f / kRutSize) - base;
    for (int ox = -1; ox <= 1; ox++)
      for (int oy = -1; oy <= 1; oy++) {
        if ((ox < 0 && c0.x < .97f) || (ox > 0 && c0.x > .03f) || (oy < 0 && c0.y < .97f) ||
            (oy > 0 && c0.y > .03f))
          continue;
        for (int k : {0, 1, 2, 0, 2, 3})
          for (float f : {q[k].x / kRutSize - base.x + ox, q[k].y / kRutSize - base.y + oy, ac[k],
                          s.dist + al[k], s.depth, s.rubber, s.churn, 0.f})
            rutV_.push_back(f);
      }
  }
  if (rutV_.empty()) return;
  rutP_.use();
  depthState(false, false);
  glEnable(GL_BLEND);
  glBlendEquation(GL_MAX);
  glBlendFunc(GL_ONE, GL_ONE);
  glBindVertexArray(rutVao_);
  glBindBuffer(GL_ARRAY_BUFFER, rutVbo_);
  glBufferData(GL_ARRAY_BUFFER, rutV_.size() * 4, rutV_.data(), GL_STREAM_DRAW);
  glDrawArrays(GL_TRIANGLES, 0, int(rutV_.size() / 8));
  glBlendEquation(GL_FUNC_ADD);
  glDisable(GL_BLEND);
  glBindVertexArray(emptyVao_);
}

void Renderer::collectTrees(const Frustum* views, vec3 eye) {
  // Culls nearby instances once per view and packs them into one buffer.
  for (auto& v : lists_)
    for (auto& s : v)
      for (auto& l : s) l.clear();
  const float lod0 = q_ == 2 ? 42 : 26, T = World::kScatterTile;
  for (ScatterTile* t : stream_.trees) {
    float x = t->tx * T, z = t->tz * T, dx = std::max({x - eye.x, 0.f, eye.x - x - T}),
          dz = std::max({z - eye.z, 0.f, eye.z - z - T});
    if (dx * dx + dz * dz > 170 * 170) continue;
    for (const Scatter& s : t->items) {
      float ex = s.x - eye.x, ez = s.z - eye.z, d2 = ex * ex + ez * ez;
      int sp = int(s.species);
      bool rock = sp == Rock0;
      float lim = rock ? 60 + 110 * std::min(1.f, s.scale) : sp == Bush ? 95 : kTreeCut;
      if (d2 >= lim * lim) continue;
      float r = rock ? s.scale * 1.2f : 3.6f * s.scale, h = rock ? s.scale : 15 * s.scale;
      vec3 lo{s.x - r, s.y - 1, s.z - r}, hi{s.x + r, s.y + h, s.z + r};
      if (aabbVisible(views[0], lo, hi)) lists_[0][sp][d2 < lod0 * lod0 ? 0 : 1].push_back(s);
      if ((sp == Bush || rock) && d2 > 60 * 60) continue;
      for (int c = 0; c < 3; c++)
        if (aabbVisible(views[1 + c], lo, hi)) lists_[1 + c][sp][c == 0 && q_ == 2 ? 0 : 1].push_back(s);
      if (!rock && d2 < 75 * 75) lists_[4][sp][1].push_back(s);
    }
  }
  inst_.clear();
  for (int v = 0; v < 5; v++) {
    batches_[v].clear();
    for (int s = 0; s < 5; s++)
      for (int l = 0; l < 2; l++) {
        auto& a = lists_[v][s][l];
        if (a.empty()) continue;
        batches_[v].push_back(
            {s == Rock0 ? &veg_.rock[l] : &veg_.tree[s][l], inst_.size() * 32, int(a.size())});
        inst_.insert(inst_.end(), a.begin(), a.end());
      }
  }
  glBindBuffer(GL_ARRAY_BUFFER, dynVbo_);
  glBufferData(GL_ARRAY_BUFFER, std::max<size_t>(1, inst_.size()) * 32, inst_.data(), GL_STREAM_DRAW);
}
void Renderer::drawTerrain(const Program& p, const mat4& vp, const Frustum& f, float maxD, bool coarse) {
  p.use();
  p.m("uVP", vp);
  stream_.select(f, cam_.eye, maxD, chunks_);
  std::sort(chunks_.begin(), chunks_.end(), [&](const ChunkDraw& a, const ChunkDraw& b) {
    auto k = [&](const ChunkDraw& c) {
      float x = c.x + c.size / 2 - cam_.eye.x, z = c.z + c.size / 2 - cam_.eye.z;
      return std::sqrt(x * x + z * z) - c.size / 2;
    };
    return k(a) < k(b);
  });
  GLint l = p.at("uChunk");
  for (auto& c : chunks_) {
    glUniform4f(l, c.x, c.z, c.size / kChunkQuads, c.morph);
    glBindVertexArray(c.c->vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, coarse ? stream_.terrainLoIbo : stream_.terrainIbo);
    glDrawElements(GL_TRIANGLES, coarse ? stream_.terrainLoCount : stream_.terrainIndexCount, GL_UNSIGNED_INT,
                   nullptr);
  }
}
void Renderer::drawRoads(const Program& p, const mat4& vp, const Frustum& f, float maxD) {
  p.use();
  p.m("uVP", vp);
  for (auto& c : stream_.roads) {
    vec3 m = (c.lo + c.hi) * .5f - cam_.eye;
    if (length(m) > maxD + 70 || !aabbVisible(f, c.lo, c.hi)) continue;
    glBindVertexArray(c.mesh.vao);
    glDrawElements(GL_TRIANGLES, c.mesh.count, GL_UNSIGNED_INT, nullptr);
  }
}
void Renderer::drawProps(const Set& s, int pass, const mat4& vp, const Frustum& f, float maxD) {
  const Program& p = pass == 0 ? s.gbuf : pass == 1 ? s.depth : s.refl;
  p.use();
  p.m("uVP", vp);
  for (auto& c : stream_.props) {
    vec3 m = (c.lo + c.hi) * .5f - cam_.eye;
    if (length(m) > maxD + 70 || !aabbVisible(f, c.lo, c.hi)) continue;
    glBindVertexArray(c.mesh.vao);
    glDrawElements(GL_TRIANGLES, c.mesh.count, GL_UNSIGNED_INT, nullptr);
  }
}
void Renderer::drawTrees(int pass, const mat4& vp, const Frustum& f, int list, vec4 face, float cut,
                         float maxD) {
  auto pick = [&](const Set& s) -> const Program& {
    return pass == 0 ? s.gbuf : pass == 1 ? s.depth : s.refl;
  };
  auto& bs = batches_[list];
  bindTex(U_D, GL_TEXTURE_2D_ARRAY, veg_.leaf);
  const Program* cur = nullptr;
  if (cut > 1)
    for (auto& b : bs) {
      bool rk = b.m == &veg_.rock[0] || b.m == &veg_.rock[1];
      const Program& p = pick(rk ? propI_ : tree_);
      if (cur != &p) {
        p.use();
        p.m("uVP", vp);
        cur = &p;
      }
      glBindVertexArray(b.m->vao);
      bindInstances(dynVbo_, b.off);
      glDrawElementsInstanced(GL_TRIANGLES, b.m->count, GL_UNSIGNED_INT, nullptr, b.n);
    }
  if (maxD > cut) {
    const Program& p = pick(imp_);
    p.use();
    p.m("uVP", vp);
    p.v4("uFacing", face.x, face.y, face.z, face.w);
    p.v4("uFade", cut, 0, 0, 0);
    bindTex(U_A, GL_TEXTURE_2D, veg_.impA);
    bindTex(U_B, GL_TEXTURE_2D, veg_.impN);
    glBindVertexArray(emptyVao_);
    for (ScatterTile* t : stream_.trees) {
      float T = World::kScatterTile, x = t->tx * T, z = t->tz * T,
            fx = std::max(std::fabs(x - cam_.eye.x), std::fabs(x + T - cam_.eye.x)),
            fz = std::max(std::fabs(z - cam_.eye.z), std::fabs(z + T - cam_.eye.z)),
            nx = std::max({x - cam_.eye.x, 0.f, cam_.eye.x - x - T}),
            nz = std::max({z - cam_.eye.z, 0.f, cam_.eye.z - z - T});
      if (fx * fx + fz * fz < cut * cut || nx * nx + nz * nz > maxD * maxD ||
          !aabbVisible(f, {x - 5, t->lo, z - 5}, {x + T + 5, t->hi, z + T + 5}))
        continue;
      bindInstances(t->vbo, 0);
      glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, t->count);
    }
    glDisableVertexAttribArray(4);
    glDisableVertexAttribArray(5);
  }
}
void Renderer::drawGrass(const Program& p, const mat4& vp, const Frustum& f) {
  if (stream_.grass.empty()) return;
  p.use();
  p.m("uVP", vp);
  float R = q_ == 2 ? 62 : 44;
  p.f("uGrassR", R);
  glBindVertexArray(veg_.grass.vao);
  for (auto* t : stream_.grass) {
    float T = World::kGrassTile, x = t->tx * T, z = t->tz * T;
    if (!aabbVisible(f, {x, t->lo, z}, {x + T, t->hi, z + T})) continue;
    float dx = std::max({x - cam_.eye.x, 0.f, cam_.eye.x - x - T}),
          dz = std::max({z - cam_.eye.z, 0.f, cam_.eye.z - z - T}), d = std::sqrt(dx * dx + dz * dz);
    if (d > R) continue;
    float k = mixf(1.f, .30f, sat(d / R)) * (q_ == 2 ? 1.f : .6f);
    glBindBuffer(GL_ARRAY_BUFFER, t->vbo);
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, false, 16, nullptr);
    glVertexAttribDivisor(4, 1);
    glDrawElementsInstanced(GL_TRIANGLES, veg_.grass.count, GL_UNSIGNED_INT, nullptr, int(t->count * k));
  }
}
void Renderer::drawCar(const Program& p, const mat4& vp,
                       int pass) {  // pass: 0 opaque, 1 depth, 2 reflection, 3 glass
  p.use();
  p.m("uVP", vp);
  const CarModel& model = cars_[carId_];
  const VehicleSpec& spec = vehicle(carId_);
  glBindVertexArray(model.vao);
  bindTex(U_C, GL_TEXTURE_2D, model.ao);
  const Damage& d = snap_.damage;
  vec4 a[8], b[8];
  for (int i = 0; i < d.n; i++) {
    a[i] = {d.d[i].pos.x, d.d[i].pos.y, d.d[i].pos.z, d.d[i].radius};
    b[i] = {d.d[i].dir.x, d.d[i].dir.y, d.d[i].dir.z, 0};
  }
  p.i("uDents", d.n);
  if (d.n) {
    glUniform4fv(p.at("uDentP"), d.n, &a[0].x);
    glUniform4fv(p.at("uDentD"), d.n, &b[0].x);
  }
  if (pass == 3) p.f("uInside", inside_ ? 1 : 0);
  static const vec3 paint[4] = {
      {.36f, .008f, .008f}, {.62f, .60f, .55f}, {.060f, .066f, .075f}, {.010f, .075f, .30f}};
  int part = -1;
  for (auto& c : model.draws) {
    if ((c.kind == CarMat::Glass) != (pass == 3)) continue;
    int n = 1, base = 0;
    bool L = c.part == CarPart::WheelL || c.part == CarPart::BrakeL,
         whl = c.part == CarPart::WheelL || c.part == CarPart::WheelR,
         brk = c.part == CarPart::BrakeL || c.part == CarPart::BrakeR;
    if (whl || brk) {
      n = 2;
      base = L ? 0 : 1;
    }
    if (pass != 1 && pass != 3) {
      vec3 col = c.base;
      float metal = c.metal, rough = c.rough, coat = c.coat, em = 0, sss = 0;
      if (c.kind == CarMat::Paint) {
        col = paint[paint_];
        metal = .72f;
        rough = .38f;
        coat = 1;
      } else if (c.kind == CarMat::PaintDark) {
        col = {.012f, .012f, .014f};
        metal = .2f;
        rough = .35f;
        coat = .6f;
      } else if (c.kind == CarMat::Head) {
        col = {.80f, .90f, 1.f};
        em = mixf(3.f, 60.f, headOn_);
      } else if (c.kind == CarMat::Brake) {
        col = {1.f, .025f, .012f};
        em = .35f + headOn_ * 3 + brakeOn_ * 26;
        if (em < .6f) {
          em = 0;
          col = {.35f, .01f, .01f};
          sss = 1;
        }
      } else if (c.kind == CarMat::Signal) {
        col = {.42f, .16f, .01f};
        sss = .8f;
        rough = .25f;
      } else if (c.kind == CarMat::Dash)
        em = 1.2f + 1.2f * dash_;
      else if (c.kind == CarMat::Mirror) {
        rough = .03f;
      }
      p.v4("uBase", col.x, col.y, col.z, metal);
      p.v4("uMat", rough, coat, em, sss);
      bool painted = c.kind == CarMat::Paint || c.kind == CarMat::PaintDark;
      p.v4("uUVX", c.normScale.x, c.normScale.y, painted ? .06f : c.normStrength,
           c.baseMode);  // the asset's flake map is far too coarse up close
      p.v4("uStripe", spec.stripeAt, spec.stripeHalf, 0, 0);
      bool in = c.part == CarPart::Steering;
      p.v4("uKind", c.kind == CarMat::Paint, c.kind == CarMat::Tyre, in ? 0 : grime_ * (whl ? 1.1f : 1.f),
           snowGrime_);
      bindTex(U_A, GL_TEXTURE_2D, c.baseTex);
      bindTex(U_B, GL_TEXTURE_2D, c.normTex);
    }
    for (int k = 0; k < n; k++) {
      int w = base + k * 2;
      const mat4 &m = whl                           ? wheelM_[w]
                      : brk                         ? brakeM_[w]
                      : c.part == CarPart::Steering ? steerM_
                                                    : bodyM_,
                 &pm = whl                           ? prevWheelM_[w]
                       : brk                         ? prevBrakeM_[w]
                       : c.part == CarPart::Steering ? prevSteerM_
                                                     : prevBodyM_;
      int id = int(c.part) * 4 + k;
      if (id != part) {
        part = id;
        p.m("uModel", m);
        p.m("uPrevModel", pm);
        p.f("uBody", c.part == CarPart::Body);
      }
      glDrawElements(GL_TRIANGLES, c.count, GL_UNSIGNED_INT, (void*)(intptr_t)(c.first * 4));
    }
  }
}

void Renderer::render(const Snapshot& s, const Sim& sim, const CrInput& in, const Environment& env, float dt,
                      GLuint target, bool offline) {
  snap_ = s;
  carId_ = s.car;
  const VehicleSpec& spec = vehicle(carId_);
  frame_++;
  paint_ = std::max(0, std::min(3, int(in.paint + .5f)));
  cam_.update(s, in, camGround_, std::max(dt, 1e-4f));
  inside_ = int(in.camera + .5f) == 3;
  vec3 eye = cam_.eye;
  float day = env.daylight;
  float dtv = in.paused > .5f ? 0 : dt;
  // --- transforms -----------------------------------------------------------
  prevBodyM_ = bodyM_;
  prevSteerM_ = steerM_;
  for (int i = 0; i < 4; i++) {
    prevWheelM_[i] = wheelM_[i];
    prevBrakeM_[i] = brakeM_[i];
  }
  bodyM_ = trs(s.pos, s.rot);
  steerM_ = bodyM_ * cars_[carId_].steeringBase * trs({}, axisAngle({0, 1, 0}, s.steerWheel * -1.9f));
  bool wet = env.wet > .3f;
  float mud = 0, sn = 0;
  for (int i = 0; i < 4; i++) {
    const WheelState& w = s.w[i];
    quat st = axisAngle({0, 1, 0}, w.steer);
    mat4 h = bodyM_ * trs({(i & 1) ? -spec.track : spec.track, spec.hubY - spec.restComp + w.comp,
                           i < 2 ? spec.frontZ : spec.rearZ},
                          st);
    brakeM_[i] = h;
    wheelM_[i] = h * trs({}, axisAngle({1, 0, 0}, std::fmod(w.spin, 2 * kPi)));
    if (i > 1)
      for (int r = 0; r < 3; r++) wheelM_[i].at(0, r) *= spec.rearTyre;
    if (w.surf == Surf::Mud || w.surf == Surf::Sand || w.surf == Surf::Grass) mud += .25f;
    if (w.surf == Surf::Snow) sn += .25f;
  }
  float sp = length(s.vel);
  grime_ = clampf(grime_ + dtv * (sat(sp / 15) * (mud * .02f + sn * .02f) - (wet ? .02f : 0)), .06f, 1);
  snowGrime_ += ((sn > .4f ? 1.f : 0.f) - snowGrime_) * damp(.25f * sn + (mud > .3f ? .2f : 0), dtv);
  if (cam_.cut) {
    prevBodyM_ = bodyM_;
    prevSteerM_ = steerM_;
    for (int i = 0; i < 4; i++) {
      prevWheelM_[i] = wheelM_[i];
      prevBrakeM_[i] = brakeM_[i];
    }
  }
  bool tunnel = false;
  {
    RoadHit r = w_.road(s.pos.x, s.pos.z);
    tunnel = r.tunnel && r.road >= 0 && r.dist < 6;
  }
  float wantHead = in.headlights > 1.5f
                       ? (env.trueSun.y < .10f || env.storm > .5f || env.fog > 2e-3f || tunnel ? 1.f : 0.f)
                       : in.headlights;
  headOn_ += (wantHead - headOn_) * (offline ? 1 : damp(9, dt));
  bool rev = s.gear < 0;
  brakeOn_ += ((rev ? 0 : s.brake > .03f ? 1.f : 0.f) - brakeOn_) * (offline ? 1 : damp(25, dt));
  dash_ = sat(s.rpm / spec.redline);
  // --- frame uniforms ---------------------------------------------------------
  static const auto hal = [](int i, int b) {
    float f = 1, r = 0;
    while (i > 0) {
      f /= b;
      r += f * (i % b);
      i /= b;
    }
    return r;
  };
  float jx = (hal(frame_ % 16 + 1, 2) - .5f) / W_ * 2, jy = (hal(frame_ % 16 + 1, 3) - .5f) / H_ * 2;
  mat4 proj = perspectiveRevZ(cam_.fov * kPi / 180, float(W_) / H_, kNear),
       view = lookAt(eye, cam_.fwd, cam_.up), jit;
  jit.at(3, 0) = jx;
  jit.at(3, 1) = jy;
  mat4 prevVP = u_.viewProjNJ, vpNJ = proj * view, vp = jit * vpNJ;
  if (cam_.cut || !haveHist_) prevVP = vpNJ;
  u_.view = view;
  u_.proj = proj;
  u_.viewProj = vp;
  u_.viewProjNJ = vpNJ;
  u_.prevViewProjNJ = prevVP;
  u_.invViewProj = inverse(vp);
  u_.carInv = inverse(bodyM_);
  Frustum fr = frustumOf(vpNJ);
  u_.cam = {eye.x, eye.y, eye.z, float(std::fmod(s.time, 3600.0))};
  vec3 L = env.lightDir;
  u_.sunDir = {L.x, L.y, L.z, mixf(.012f, .06f, env.storm)};
  u_.sunCol = {env.sunCol.x, env.sunCol.y, env.sunCol.z, day};
  u_.weather = {env.wet, env.snow, env.fog, env.precip};
  float gust = .5f + .9f * env.storm;
  u_.wind = {.8f * gust, .45f * gust, env.cloud, env.storm};
  u_.res = {float(W_), float(H_), 1.f / W_, 1.f / H_};
  u_.info = {float(frame_), std::max(dt, 1e-4f), kNear, float(q_)};
  vec3 hf = normalize(rotate(s.rot, {0, -.035f, 1}));
  for (int i = 0; i < 2; i++) {
    vec3 h = xformPoint(bodyM_, {i ? -spec.head.x : spec.head.x, spec.head.y, spec.head.z}),
         t = xformPoint(bodyM_, {i ? -spec.tail.x : spec.tail.x, spec.tail.y, spec.tail.z});
    u_.headPos[i] = {h.x, h.y, h.z, 0};
    u_.tailPos[i] = {t.x, t.y, t.z, 0};
  }
  u_.headDir = {hf.x, hf.y, hf.z, 0};
  u_.headCol = {1.f, .96f, .88f, headOn_ * 2300};
  u_.tailCol = {1, .03f, .015f, headOn_ * .18f + brakeOn_ * 1.5f};
  {
    std::pair<float, int> best[8];
    int n = 0;
    for (size_t i = 0; i < stream_.lamps.size(); i++) {
      vec3 d = stream_.lamps[i] - s.pos;
      float k = dot(d, d);
      if (k > 130 * 130) continue;
      int j = n < 8 ? n++ : (k < best[7].first ? 7 : 8);
      if (j == 8) continue;
      while (j > 0 && best[j - 1].first > k) {
        best[j] = best[j - 1];
        j--;
      }
      best[j] = {k, int(i)};
    }
    for (int i = 0; i < n; i++) {
      vec3 p = stream_.lamps[best[i].second];
      u_.lampPos[i] = {p.x, p.y, p.z, 0};
    }
    u_.lampCol = {62, 47, 29, float(n)};
  }
  // --- streaming ----------------------------------------------------------------
  float treeR = q_ == 2   ? 1150
                : q_ == 1 ? 800
                          : 550,
        grassR = q_ == 2   ? 62
                 : q_ == 1 ? 44
                           : 0,
        lod = q_ == 2   ? 2.1f
              : q_ == 1 ? 1.7f
                        : 1.35f;
  stream_.update(eye, 9000, lod, treeR, grassR, offline ? 100000 : 6);
  if (offline)
    for (int i = 0; i < 4000 && stream_.pending; i++) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
      stream_.update(eye, 9000, lod, treeR, grassR, 100000);
    }
  GLint avail = 0;
  GLuint tq = q_timer_[qi_ % 4];
  if (qi_ >= 4) {
    glGetQueryObjectuiv(tq, GL_QUERY_RESULT_AVAILABLE, reinterpret_cast<GLuint*>(&avail));
    if (avail) {
      GLuint ns;
      glGetQueryObjectuiv(tq, GL_QUERY_RESULT, &ns);
      gpuMs = mixf(gpuMs, ns * 1e-6f, gpuMs == 0 ? 1.f : .1f);
    }
  }
  bool timing = qi_ < 4 || avail;
  if (timing) glBeginQuery(GL_TIME_ELAPSED_EXT, tq);
  // --- shadows: fit, snap, and refresh the far cascades every 2nd / 4th frame ----
  const float R[4] = {inside_ ? 4.5f : 7.5f, 28, 105, 400};
  vec3 lx = normalize(cross(std::fabs(L.y) > .99f ? vec3{0, 0, 1} : vec3{0, 1, 0}, L));
  mat4 lv0 = lookAt({}, -L, cross(L, lx));
  bool doC[4];
  for (int i = 0; i < 4; i++) {
    doC[i] = i < 2 || frame_ < 4 || cam_.cut || offline || (i == 2 ? (frame_ & 1) == 0 : (frame_ & 3) == 1);
    if (!doC[i]) continue;
    vec3 c = i == 0 && !inside_ && int(in.camera + .5f) != 1 ? s.pos + vec3{0, .5f, 0}
                                                             : eye + cam_.fwd * (R[i] * .72f);
    float tx = 2 * R[i] / shSize_;
    vec3 q = xformPoint(lv0, c);
    q.x = std::floor(q.x / tx) * tx;
    q.y = std::floor(q.y / tx) * tx;
    mat4 lp = ortho01(q.x - R[i], q.x + R[i], q.y - R[i], q.y + R[i], -q.z - kShRange * .5f,
                      -q.z + kShRange * .5f),
         bias;
    bias.at(0, 0) = bias.at(1, 1) = .5f;
    bias.at(3, 0) = bias.at(3, 1) = .5f;
    u_.shadow[i] = bias * lp * lv0;
    (&u_.cascadeSize.x)[i] = 2 * R[i];
  }
  {
    Frustum v[4] = {fr};
    mat4 un;
    un.at(0, 0) = un.at(1, 1) = 2;
    un.at(3, 0) = un.at(3, 1) = -1;
    for (int i = 0; i < 3; i++) {
      v[1 + i] = frustumOf(un * u_.shadow[i]);
      v[1 + i].p[4] = {0, 0, 0, 1};
    }
    collectTrees(v, eye);
  }
  // --- planar reflection plane: whichever flat surface matters most here --------
  vec4 pl{0, 1, 0, 0};
  float tol = .12f;
  bool planOn = false;
  float dl = length(vec2{eye.x, eye.z} - kLake), di = length(vec2{eye.x, eye.z} - kIceLake);
  if (di < 620 && eye.y < kIceLevel + 45) {
    pl = {0, 1, 0, -kIceLevel};
    planOn = true;
  } else if (dl < 640 && s.pos.y < 14 && dl < 470) {
    pl = {0, 1, 0, -kWaterLevel};
    planOn = true;
    tol = .4f;
  } else {
    RoadHit h = w_.road(s.pos.x, s.pos.z);
    if (h.road >= 0 && h.dist < 9 && (env.wet > .25f || env.snow > .2f || s.pos.y > 100)) {
      vec3 f = rotate(s.rot, {0, 0, 1}), a = s.pos + f * 7.f;
      vec3 n0;
      float g0 = camGround_.height(a.x, a.z, &n0);
      vec3 b = s.pos + f * 14.f;
      float g1 = camGround_.height(b.x, b.z);
      vec3 t = normalize(vec3{b.x - a.x, g1 - g0, b.z - a.z}), sd = normalize(cross({0, 1, 0}, t));
      vec3 n = normalize(mix(cross(t, sd), n0, .5f));
      pl = {n.x, n.y, n.z, -(n.x * a.x + n.y * g0 + n.z * a.z)};
      planOn = true;
      tol = .16f;
    } else if (dl < 640 && s.pos.y < 30) {
      pl = {0, 1, 0, -kWaterLevel};
      planOn = true;
      tol = .4f;
    }
  }
  u_.plane = pl;
  u_.planeInfo = {planOn ? 1.f : 0.f, tol, float(planMips_ - 1), 0};
  stampRuts(sim, s.pos);
  u_.rut = {rutC_.x, rutC_.y, kRutSize, 1 / kRutSize};
  bool redoTop = std::fabs(topC_.x - s.pos.x) > 6 || std::fabs(topC_.y - s.pos.z) > 6 || topAge_++ > 20;
  if (redoTop) {
    topC_ = {std::floor(s.pos.x / 2) * 2, std::floor(s.pos.z / 2) * 2};
    topH_ = s.pos.y + 200;
    topAge_ = 0;
  }
  u_.top = {topC_.x, topC_.y, kTopHalf, topH_};
  glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
  glBufferData(GL_UNIFORM_BUFFER, sizeof u_, &u_, GL_STREAM_DRAW);
  glBindVertexArray(emptyVao_);
  bindTex(U_MATA, GL_TEXTURE_2D_ARRAY, matA_);
  bindTex(U_MATB, GL_TEXTURE_2D_ARRAY, matB_);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glEnable(GL_DITHER);
  updateEnv(env, !envValid_ || env.jumped);
  envValid_ = true;
  bakeLut(env);
  g_prof.begin();
  // --- shadow maps ---------------------------------------------------------------
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(1.6f, 2.f);
  mat4 unbias;
  unbias.at(0, 0) = unbias.at(1, 1) = 2;
  unbias.at(3, 0) = unbias.at(3, 1) = -1;
  float one = 1, zero = 0;
  if (lum3(env.sunCol) > .002f)
    for (int i = 0; i < 4; i++) {
      if (!doC[i]) continue;
      glBindFramebuffer(GL_FRAMEBUFFER, shFbo_[i]);
      glViewport(0, 0, shSize_, shSize_);
      depthState(true, true, GL_LESS);
      glClearBufferfv(GL_DEPTH, 0, &one);
      mat4 m = unbias * u_.shadow[i];
      Frustum sf = frustumOf(m);
      sf.p[4] = {0, 0, 0, 1};
      drawTerrain(terrain_.depth, m, sf, R[i] * 2.4f, i > 1);
      drawProps(prop_, 1, m, sf, R[i] * 2);
      if (i < 3) drawCar(carP_.depth, m, 1);
      vec4 face{L.x, L.y, L.z, 1};
      if (i < 3)
        drawTrees(1, m, sf, 1 + i, face, 1e9f, 0);
      else
        drawTrees(1, m, sf, 0, face, .01f, R[i] * 2.2f);
      if (i < 1 && q_ == 2 && !inside_) drawGrass(grassP_.depth, m, sf);
    }
  if (redoTop) {
    glBindFramebuffer(GL_FRAMEBUFFER, topFbo_);
    glViewport(0, 0, 256, 256);
    depthState(true, true, GL_LESS);
    glClearBufferfv(GL_DEPTH, 0, &one);
    mat4 v;
    float m[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, -topC_.x, -topC_.y, -topH_, 1};
    std::memcpy(v.m, m, sizeof m); /* x->x, z->y, y->-depth */
    mat4 o = ortho01(-kTopHalf, kTopHalf, -kTopHalf, kTopHalf, 0, 400), t = o * v;
    Frustum tf = frustumOf(t);
    tf.p[4] = {0, 0, 0, 1};
    drawProps(prop_, 1, t, tf, 200);
    drawTrees(1, t, tf, 4, {0, 0, 1, 1}, 1e9f, 0);
  }
  glDisable(GL_POLYGON_OFFSET_FILL);
  bindTex(U_SHCMP, GL_TEXTURE_2D_ARRAY, sh_);
  bindTex(U_SHRAW, GL_TEXTURE_2D_ARRAY, sh_);
  bindTex(U_ENV, GL_TEXTURE_CUBE_MAP, envF_);
  bindTex(U_IRR, GL_TEXTURE_CUBE_MAP, irr_);
  bindTex(U_TOP, GL_TEXTURE_2D, top_);
  bindTex(U_SKY, GL_TEXTURE_2D, sky_);
  bindTex(U_RUT, GL_TEXTURE_2D, rut_);
  g_prof.mark("shadows");
  // --- planar reflection -------------------------------------------------------------
  if (planOn) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbPlan_);
    glViewport(0, 0, W_ / 2, H_ / 2);
    mat4 m;
    vec3 n{pl.x, pl.y, pl.z};
    for (int r = 0; r < 3; r++)
      for (int c = 0; c < 3; c++) m.at(c, r) = (r == c ? 1.f : 0.f) - 2 * (&n.x)[r] * (&n.x)[c];
    for (int r = 0; r < 3; r++) m.at(3, r) = -2 * pl.w * (&n.x)[r];
    mat4 rv = vpNJ * m;
    Frustum rf = frustumOf(rv);
    depthState(false, false);
    vec3 mir = eye - n * (2 * (dot(n, eye) + pl.w));
    // Background: the environment seen along the mirrored view ray.
    planarSky_.use();
    planarSky_.m("uInvMirror", inverse(rv));
    planarSky_.v3("uMirrorEye", mir);
    full();
    depthState(true, true);
    glClearBufferfv(GL_DEPTH, 0, &zero);
    drawTerrain(terrain_.refl, rv, rf, q_ == 2 ? 6000 : 3500, true);
    drawRoads(road_.refl, rv, rf, 120);
    drawProps(prop_, 2, rv, rf, 260);
    drawTrees(2, rv, rf, 0, {mir.x, mir.y, mir.z, 0}, .01f, treeR);
    drawCar(carP_.refl, rv, 2);
    bindTex(U_PLANAR, GL_TEXTURE_2D, plan_);
    glGenerateMipmap(GL_TEXTURE_2D);
  }
  bindTex(U_PLANAR, GL_TEXTURE_2D, plan_);
  g_prof.mark("planar");
  // --- G-buffer --------------------------------------------------------------------------
  glBindFramebuffer(GL_FRAMEBUFFER, fbG_);
  glViewport(0, 0, W_, H_);
  depthState(true, true);
  float c0[4] = {};
  for (int i = 0; i < 4; i++) glClearBufferfv(GL_COLOR, i, c0);
  glClearBufferfv(GL_DEPTH, 0, &zero);
  drawCar(carP_.gbuf, vp, 0);
  g_prof.mark("car");
  drawProps(prop_, 0, vp, fr, 900);
  drawTrees(0, vp, fr, 0, {eye.x, eye.y, eye.z, 0}, kTreeCut, treeR);
  g_prof.mark("trees");
  if (q_ > 0) drawGrass(grassP_.gbuf, vp, fr);
  g_prof.mark("grass");
  drawRoads(road_.gbuf, vp, fr, 2500);
  glEnable(GL_CULL_FACE);
  drawTerrain(terrain_.gbuf, vp, fr, 1e9f, false);
  glDisable(GL_CULL_FACE);
  g_prof.mark("terrain");
  // --- screen-space AO + lighting -----------------------------------------------------------
  depthState(false, false);
  glBindVertexArray(emptyVao_);
  glBindFramebuffer(GL_FRAMEBUFFER, fbLin_);
  glViewport(0, 0, W_ / 2, H_ / 2);
  bindTex(U_D, GL_TEXTURE_2D, depth_);
  bindTex(U_B, GL_TEXTURE_2D, g1_);
  linDepth_.use();
  full();
  glBindFramebuffer(GL_FRAMEBUFFER, fbAoA_);
  ssao_.use();
  full();
  glBindFramebuffer(GL_FRAMEBUFFER, fbAoB_);
  bindTex(U_A, GL_TEXTURE_2D, aoA_);
  bindTex(U_E, GL_TEXTURE_2D, lin_);
  ssaoBlur_.use();
  full();
  g_prof.mark("ssao");
  glBindFramebuffer(GL_FRAMEBUFFER, fbHdrOnly_);
  glViewport(0, 0, W_, H_);
  bindTex(U_A, GL_TEXTURE_2D, g0_);
  bindTex(U_B, GL_TEXTURE_2D, g1_);
  bindTex(U_C, GL_TEXTURE_2D, g2_);
  bindTex(U_E, GL_TEXTURE_2D, aoB_);
  deferred_.use();
  full();
  bindTex(U_E, GL_TEXTURE_2D, lin_);
  g_prof.mark("lighting");
  if (dl < 3000) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbCopy_);
    bindTex(U_A, GL_TEXTURE_2D, hdr_);
    copy_.use();
    full();
    glBindFramebuffer(GL_FRAMEBUFFER, fbHdr_);
    bindTex(U_A, GL_TEXTURE_2D, hdrCopy_);
    depthState(true, true);
    water_.use();
    water_.v4("uLake", kLake.x, kLake.y, 620, kWaterLevel);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    depthState(false, false);
  }
  g_prof.mark("water");
  // --- volumetric light ---------------------------------------------------------------------------
  if (q_ > 0) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbVol_);
    glViewport(0, 0, W_ / 4, H_ / 4);
    vol_.use();
    full();
    glBindFramebuffer(GL_FRAMEBUFFER, fbHdrOnly_);
    glViewport(0, 0, W_, H_);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    bindTex(U_F, GL_TEXTURE_2D, volT_);
    volApply_.use();
    full();
  }
  g_prof.mark("volumetric");
  // --- transparents ----------------------------------------------------------------------------------
  glBindFramebuffer(GL_FRAMEBUFFER, fbHdr_);
  glViewport(0, 0, W_, H_);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  depthState(true, false);
  drawCar(glass_, vp, 3);
  parts_.update(s, w_, eye, {u_.wind.x, 0, u_.wind.y}, env.wet, env.snow, dtv);
  auto& g = parts_.gpu();
  depthState(false, false);
  bindTex(U_E, GL_TEXTURE_2D, lin_);
  if (!g.empty()) {
    glBindVertexArray(partVao_);
    glBindBuffer(GL_ARRAY_BUFFER, partVbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, g.size() * sizeof(ParticleGpu), g.data());
    particle_.use();
    particle_.f("uShimmer", 0);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, int(g.size()));
  }
  if (env.precip > .02f) {
    glBindVertexArray(emptyVao_);
    precip_.use();
    bool snowing = env.snow > env.wet;
    precip_.f("uSnowing", snowing);
    precip_.v3("uCamVel", s.vel);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4,
                          int(env.precip * (snowing ? 9000 : 12000) * (q_ == 2 ? 1 : .6f)));
  }
  glDisable(GL_BLEND);
  glBindFramebuffer(GL_FRAMEBUFFER, fbShim_);
  glViewport(0, 0, W_ / 2, H_ / 2);
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT);
  if (!g.empty()) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glBindVertexArray(partVao_);
    particle_.use();
    particle_.f("uShimmer", 1);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, int(g.size()));
    glDisable(GL_BLEND);
  }
  glBindVertexArray(emptyVao_);
  g_prof.mark("transparent");
  // --- temporal AA, motion blur, bloom, exposure, grade ---------------------------------------------------
  int hc = frame_ & 1;
  glBindFramebuffer(GL_FRAMEBUFFER, fbHist_[hc]);
  glViewport(0, 0, W_, H_);
  bindTex(U_A, GL_TEXTURE_2D, hdr_);
  bindTex(U_B, GL_TEXTURE_2D, hist_[1 - hc]);
  bindTex(U_C, GL_TEXTURE_2D, vel_);
  bindTex(U_D, GL_TEXTURE_2D, depth_);
  taa_.use();
  taa_.f("uReset", haveHist_ && !cam_.cut ? 0 : 1);
  full();
  GLuint src = hist_[hc];
  g_prof.mark("taa");
  // Shutter is expressed for 60 Hz so blur length does not depend on frame rate.
  float shutter = in.motion_blur * clampf(.0167f / std::max(dt, 1e-3f), .2f, 2.f) * (in.paused > .5f ? 0 : 1);
  if (shutter > .01f || !g.empty()) {
    velMax_.use();
    velMax_.f("uShutter", shutter);
    glBindFramebuffer(GL_FRAMEBUFFER, fbTileA_);
    glViewport(0, 0, (W_ + 15) / 16, (H_ + 15) / 16);
    bindTex(U_A, GL_TEXTURE_2D, vel_);
    velMax_.i("uPass", 0);
    full();
    glBindFramebuffer(GL_FRAMEBUFFER, fbTileB_);
    bindTex(U_A, GL_TEXTURE_2D, tileA_);
    velMax_.i("uPass", 1);
    full();
    glBindFramebuffer(GL_FRAMEBUFFER, fbMb_);
    glViewport(0, 0, W_, H_);
    bindTex(U_A, GL_TEXTURE_2D, src);
    bindTex(U_E, GL_TEXTURE_2D, tileB_);
    bindTex(U_F, GL_TEXTURE_2D, shim_);
    mblur_.use();
    mblur_.f("uShutter", shutter);
    full();
    src = mb_;
  }
  g_prof.mark("mblur");
  bloom_.use();
  GLuint bs = src;
  for (int i = 0; i < 6; i++) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbBl_[i]);
    glViewport(0, 0, blW_[i], blH_[i]);
    bindTex(U_A, GL_TEXTURE_2D, bs);
    bloom_.i("uMode", i ? 1 : 0);
    full();
    bs = bl_[i];
  }
  glBindFramebuffer(GL_FRAMEBUFFER, expFbo_[hc]);
  glViewport(0, 0, 1, 1);
  bindTex(U_A, GL_TEXTURE_2D, bl_[4]);
  bindTex(U_B, GL_TEXTURE_2D, exp_[1 - hc]);
  expo_.use();
  expo_.f("uReset", haveHist_ && !cam_.cut && !env.jumped ? 0 : 1);
  full();
  bloom_.use();
  bloom_.i("uMode", 2);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_SRC_ALPHA);
  glBlendColor(0, 0, 0, .5f);
  glBlendFunc(GL_ONE, GL_CONSTANT_ALPHA);
  bloom_.f("uExpo", .62f);
  for (int i = 4; i >= 0; i--) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbBl_[i]);
    glViewport(0, 0, blW_[i], blH_[i]);
    bindTex(U_A, GL_TEXTURE_2D, bl_[i + 1]);
    full();
  }
  glDisable(GL_BLEND);
  glBindFramebuffer(GL_FRAMEBUFFER, target);
  glViewport(0, 0, outW_, outH_);
  bindTex(U_A, GL_TEXTURE_2D, src);
  bindTex(U_B, GL_TEXTURE_2D, bl_[0]);
  bindTex(U_C, GL_TEXTURE_2D, exp_[hc]);
  bindTex(U_F, GL_TEXTURE_3D, lut_);
  tone_.use();
  tone_.v2("uOut", float(outW_), float(outH_));
  tone_.f("uEV", in.photo_exposure);
  full();
  if (timing) {
    glEndQuery(GL_TIME_ELAPSED_EXT);
    qi_++;
  }
  haveHist_ = true;
  g_prof.mark("post");
  g_prof.end();
}
}  // namespace cr
