// Deferred renderer. Frame graph (see docs/RENDERING.md):
//   rut stamps -> sky LUT/env -> cascaded shadows -> sky occlusion -> planar
//   -> G-buffer -> SSAO -> lighting+sky+fog -> water -> volumetrics -> glass
//   -> particles -> TAA -> motion blur -> bloom/exposure -> tonemap+LUT
#pragma once
#include "camera.h"
#include "car_model.h"
#include "environment.h"
#include "particles.h"
#include "streaming.h"
#include "vegetation.h"
namespace cr {
/// std140 mirror of the Frame block in shaders/common.glsl.
struct FrameUBO {
  mat4 view, proj, viewProj, viewProjNJ, prevViewProjNJ, invViewProj, shadow[4], carInv;
  vec4 cascadeSize, cam, sunDir, sunCol, weather, wind, res, info, rut, top, plane, planeInfo, headPos[2],
      headDir, headCol, tailPos[2], tailCol, lampPos[8], lampCol;
};
class Renderer {
 public:
  Renderer(const World& w, std::string assets);
  ~Renderer() = default;
  bool init();
  void destroy();
  void reloadShaders();
  void resize(int outW, int outH, float scale, int quality);
  /// Renders into `targetFbo` (outW x outH, RGBA8), rows top-down for Flutter.
  void render(const Snapshot& s, const Sim& sim, const CrInput& in, const Environment& env, float dt,
              GLuint targetFbo, bool offline);
  std::string error() const { return lib_.error; }
  int pendingStream() const { return stream_.pending; }
  float gpuMs = 0;
  vec3 eye() const { return cam_.eye; }

 private:
  struct Set {
    Program gbuf, depth, refl;
  };
  void buildPrograms();
  void bakeMaterials();
  void bakeLut(const Environment& e);
  void updateEnv(const Environment& e, bool full);
  void stampRuts(const Sim& sim, vec3 centre);
  void collectTrees(const Frustum* views, vec3 eye);
  void drawTerrain(const Program& p, const mat4& vp, const Frustum& f, float maxD, bool coarse);
  void drawRoads(const Program& p, const mat4& vp, const Frustum& f, float maxD);
  void drawProps(const Set& s, int pass, const mat4& vp, const Frustum& f, float maxD);
  void drawTrees(int pass, const mat4& vp, const Frustum& f, int list, vec4 facing, float cut, float maxD);
  void drawGrass(const Program& p, const mat4& vp, const Frustum& f);
  void drawCar(const Program& p, const mat4& vp, int pass);
  void full() { glDrawArrays(GL_TRIANGLES, 0, 3); }
  const World& w_;
  std::string assets_;
  ShaderLibrary lib_;
  Streamer stream_;
  Vegetation veg_;
  CarModel cars_[kVehicles];
  int carId_ = 0;
  Particles parts_;
  CameraRig cam_;
  GroundSampler camGround_;
  FrameUBO u_{};
  GLuint ubo_ = 0, emptyVao_ = 0, dynVbo_ = 0, partVao_ = 0, partVbo_ = 0, rutVao_ = 0, rutVbo_ = 0;
  Set terrain_, road_, carP_, prop_, propI_, tree_, imp_, grassP_;
  Program impBake_, skyLut_, env_, deferred_, water_, glass_, linDepth_, ssao_, ssaoBlur_, vol_, volApply_,
      particle_, precip_, planarSky_, rutP_, taa_, velMax_, mblur_, bloom_, expo_, tone_, copy_;
  GLuint matA_ = 0, matB_ = 0, rut_ = 0, rutFbo_ = 0, sh_ = 0, shFbo_[4] = {}, sampCmp_ = 0, sampRaw_ = 0,
         top_ = 0, topFbo_ = 0, sky_ = 0, skyFbo_ = 0, envRaw_ = 0, envF_ = 0, irr_ = 0, cubeFbo_ = 0,
         lut_ = 0, exp_[2] = {}, expFbo_[2] = {};
  GLuint g0_ = 0, g1_ = 0, g2_ = 0, vel_ = 0, depth_ = 0, hdr_ = 0, hdrCopy_ = 0, lin_ = 0, aoA_ = 0,
         aoB_ = 0, volT_ = 0, hist_[2] = {}, mb_ = 0, tileA_ = 0, tileB_ = 0, shim_ = 0, plan_ = 0,
         planD_ = 0, bl_[6] = {}, fbG_ = 0, fbHdr_ = 0, fbHdrOnly_ = 0, fbCopy_ = 0, fbLin_ = 0, fbAoA_ = 0,
         fbAoB_ = 0, fbVol_ = 0, fbHist_[2] = {}, fbMb_ = 0, fbTileA_ = 0, fbTileB_ = 0, fbShim_ = 0,
         fbPlan_ = 0, fbBl_[6] = {};
  int blW_[6] = {}, blH_[6] = {};
  int outW_ = 0, outH_ = 0, W_ = 0, H_ = 0, q_ = -1, shSize_ = 0, frame_ = 0, envStep_ = 0;
  bool haveHist_ = false, envValid_ = false;
  float lutKey_ = -99, grime_ = 0, snowGrime_ = 0;
  vec2 rutC_{1e9f, 1e9f}, topC_{1e9f, 1e9f};
  float topH_ = 0;
  int topAge_ = 0;
  uint32_t rutTail_ = 0;
  int planMips_ = 1;
  mat4 bodyM_, prevBodyM_, wheelM_[4], prevWheelM_[4], brakeM_[4], prevBrakeM_[4], steerM_, prevSteerM_;
  Snapshot snap_;
  int paint_ = 0;
  float headOn_ = 0, brakeOn_ = 0, dash_ = 0;
  bool inside_ = false;
  std::vector<ChunkDraw> chunks_;
  struct Batch {
    Mesh* m;
    size_t off;
    int n;
  };
  std::vector<Scatter> inst_;
  std::vector<Batch> batches_[5];
  std::vector<Scatter> lists_[5][5][2];  // [view: camera, cascades 0-2, overhead][species][lod]
  std::vector<float> rutV_;
  GLuint q_timer_[4] = {};
  int qi_ = 0;
};
}  // namespace cr
