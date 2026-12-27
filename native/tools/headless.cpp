// Renders the game without a window, for visual regression and profiling.
//   headless <assets> <out.png> key=value...
// Any CrInput field can be set; extra keys: w h warm (s of driving) spot fps
// shots (frames spaced .5 s apart) bench (frames timed after warm-up).
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "../include/carrace_api.h"
int main(int c, char** v) {
  if (c < 3) {
    puts("usage: headless <assets> <out.png> [key=value...]");
    return 2;
  }
  std::map<std::string, float> a;
  for (int i = 3; i < c; i++)
    if (char* e = strchr(v[i], '=')) a[std::string(v[i], e)] = float(atof(e + 1));
  auto get = [&](const char* k, float d) {
    auto it = a.find(k);
    return it == a.end() ? d : it->second;
  };
  auto qd = reinterpret_cast<PFNEGLQUERYDEVICESEXTPROC>(eglGetProcAddress("eglQueryDevicesEXT"));
  auto gp = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
  EGLDeviceEXT dv[8];
  EGLint nd = 0;
  qd(8, dv, &nd);
  EGLDisplay d = gp(EGL_PLATFORM_DEVICE_EXT, dv[int(get("device", 0))], nullptr);
  EGLint M, m;
  if (!eglInitialize(d, &M, &m)) {
    puts("EGL init failed");
    return 1;
  }
  eglBindAPI(EGL_OPENGL_ES_API);
  EGLint ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE};
  EGLConfig cf;
  EGLint n;
  eglChooseConfig(d, ca, &cf, 1, &n);
  EGLint at[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE};
  EGLContext x = eglCreateContext(d, cf, nullptr, at);
  eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, x);
  if (a.count("debug")) {
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(
        [](GLenum, GLenum t, GLuint, GLenum, GLsizei, const GLchar* s, const void*) {
          if (t == GL_DEBUG_TYPE_ERROR) fprintf(stderr, "GL: %s\n", s);
        },
        nullptr);
  }
  CrEngine* e = cr_create(v[1]);
  CrInput* in = cr_input(e);
  struct F {
    const char* n;
    float* p;
  } f[] = {
#define F(k) {#k, &in->k}
      F(throttle),       F(brake),       F(steer),      F(handbrake), F(abs_on),     F(tcs_on),
      F(drivetrain),     F(camera),      F(look_x),     F(look_y),    F(photo_dist), F(photo_fov),
      F(photo_exposure), F(time_of_day), F(time_speed), F(weather),   F(headlights), F(render_scale),
      F(quality),        F(motion_blur), F(paint),      F(autopilot), F(car)};
  for (auto& q : f)
    if (a.count(q.n)) *q.p = a[q.n];
  float W = get("w", 1280), H = get("h", 720), warm = get("warm", 2), dt = 1 / get("fps", 30);
  if (a.count("spot")) {
    in->teleport_target = a["spot"];
  }
  // Fast-forward the drive at tiny resolution, then settle temporal effects.
  auto step = [&](float s) {
    if (!cr_render_offline(e, s)) {
      char b[8192];
      cr_last_error(e, b, sizeof b);
      fprintf(stderr, "%s\n", b);
      exit(1);
    }
  };
  float sc = in->render_scale, ql = in->quality;
  in->render_scale = .35f;
  in->quality = 0;
  cr_resize(e, 320, 180);
  step(0);
  if (a.count("spot")) {
    in->teleport += 1;
  }
  for (float t = 0; t < warm; t += .1f) step(.1f);
  in->render_scale = sc;
  in->quality = ql;
  cr_resize(e, int(W), int(H));
  if (a.count("dent")) {
    cr_deform(e, .6f, .5f, 2.1f, -.03f, -.03f, -.22f, .8f);
    cr_deform(e, 1.05f, .6f, .3f, -.16f, 0, 0, .6f);
  }
  int shots = int(get("shots", 1));
  for (int k = 0; k < shots; k++) {
    for (int i = 0; i < int(get("settle", 24)); i++) step(dt);
    std::string o = v[2];
    if (shots > 1) o.insert(o.rfind('.'), std::to_string(k));
    cr_screenshot(e, o.c_str());
    step(dt);
    glFinish();
  }
  int bn = int(get("bench", 0));
  if (bn) {
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < bn; i++) {
      step(1 / 60.f);
      glFinish();
    }
    float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count() / bn;
    printf("bench: %.2f ms/frame (%.0f fps) at %.0fx%.0f scale %.2f q%.0f\n", ms, 1000 / ms, W, H, sc, ql);
  }
  CrTelemetry* t = cr_telemetry(e);
  printf("speed %.0f km/h gear %.0f pos %.0f %.1f %.0f surf %.0f lap %.1f dmg %.2f gpu %.1f ms  gl 0x%x\n",
         t->speed_kmh, t->gear, t->x, t->y, t->z, t->surface[0], t->lap_time, t->damage, t->gpu_ms,
         glGetError());
  return 0;
}
