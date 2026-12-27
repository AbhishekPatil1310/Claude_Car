/* C ABI between Flutter (dart:ffi / GTK runner) and the native engine.
 * Dart mirrors CrInput / CrTelemetry as flat Float32List views over the same
 * memory, so per-frame traffic involves no calls, copies or allocations.
 * Keep lib/engine/engine_bindings.dart in sync with the slot order. */
#ifndef CARRACE_API_H_
#define CARRACE_API_H_
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CR_EXPORT __attribute__((visibility("default")))

/* Written by Dart, read by the engine every tick. All fields are float32. */
typedef struct CrInput {
  float throttle, brake, steer, handbrake;     /* 0..1, 0..1, -1..1 (+right), 0..1 */
  float shift_up, shift_down;                  /* monotonically increasing press counters */
  float reset;                                 /* counter: put car back on nearest road */
  float repair;                                /* counter: clear body damage */
  float abs_on, tcs_on, auto_gearbox;          /* 0/1 */
  float drivetrain;                            /* 0 AWD, 1 RWD, 2 FWD */
  float camera;                                /* 0 chase, 1 hood, 2 wheel, 3 cockpit, 4 photo */
  float look_x, look_y;                        /* camera offset / photo orbit, radians */
  float photo_dist, photo_fov, photo_exposure; /* metres, degrees, EV */
  float paused;                                /* 0/1: freezes simulation, not rendering */
  float time_of_day, time_speed;               /* hours 0..24, hours per real second */
  float weather;                               /* 0 clear 1 overcast 2 rain 3 snow 4 fog */
  float headlights;                            /* 0 off, 1 on, 2 auto */
  float render_scale;                          /* 0.4 .. 1.0 internal resolution */
  float quality;                               /* 0 low, 1 medium, 2 high */
  float motion_blur;                           /* 0..1 shutter fraction */
  float paint;                                 /* 0 carmine, 1 pearl, 2 graphite, 3 blue */
  float teleport;                              /* counter: jump to teleport_target */
  float teleport_target;                       /* index into the engine's scenic spots */
  float autopilot;                             /* 0/1: AI follows the road (attract mode, benchmarks) */
  float volume;                                /* 0..1 master volume */
  float horn;                                  /* 0/1 while held */
  float car;                                   /* 0 concept, 1 desert racer, 2 muscle */
  float reserved[7];
} CrInput; /* 40 floats */

/* Written by the engine once per rendered frame, read by the HUD. */
typedef struct CrTelemetry {
  float speed_kmh, rpm, rpm_max, gear;     /* gear: -1 R, 0 N, 1.. */
  float throttle, brake, steer, handbrake; /* after assists */
  float grip[4];                           /* surface mu under FL FR RL RR */
  float slip[4];                           /* normalised combined slip, 1 = peak grip */
  float load[4];                           /* N */
  float travel[4];                         /* suspension compression 0..1 */
  float surface[4];                        /* Surf enum */
  float abs_active, tcs_active, g_long, g_lat;
  float x, y, z, heading;
  float checkpoint, checkpoint_count, lap_time, last_lap, best_lap, checkpoint_dist, checkpoint_bearing;
  float damage;                           /* 0..1 */
  float time_of_day, fps, gpu_ms, sim_us; /* sim_us: cost of one 240 Hz tick */
  float ready, streaming, on_road;        /* ready: 1 rendering, -1 failed (see cr_last_error) */
  float audio;                            /* 1 playing, -1 no output device */
  float reserved[4];
} CrTelemetry; /* 56 floats */

typedef struct CrEngine CrEngine;

/* asset_dir must contain shaders/ and models/. Nothing
 * runs until a GL context is attached. */
CR_EXPORT CrEngine* cr_create(const char* asset_dir);
CR_EXPORT void cr_destroy(CrEngine*);
/* Joins the engine threads but keeps memory valid, for orderly app exit. */
CR_EXPORT void cr_stop(CrEngine*);
CR_EXPORT CrEngine* cr_current(void); /* the live engine, or NULL */
CR_EXPORT CrInput* cr_input(CrEngine*);
CR_EXPORT CrTelemetry* cr_telemetry(CrEngine*);
CR_EXPORT void cr_resize(CrEngine*, int32_t width, int32_t height);
/* Asynchronously writes the next frame to a PNG. */
CR_EXPORT void cr_screenshot(CrEngine*, const char* path);
CR_EXPORT void cr_reload_shaders(CrEngine*);
/* Damage hook: dent the body at a vehicle-space point. */
CR_EXPORT void cr_deform(CrEngine*, float px, float py, float pz, float dx, float dy, float dz, float radius);
/* Copies the last error (shader log, missing asset...) and returns its length. */
CR_EXPORT int32_t cr_last_error(CrEngine*, char* out, int32_t cap);

/* Tools only: advances the simulation by dt and renders one frame on the
 * calling thread with its current GL context. Never mix with attach. */
CR_EXPORT int32_t cr_render_offline(CrEngine*, float dt);

/* --- Host side (GTK runner / headless tool) --- */
typedef void (*CrFrameCallback)(void* user);
/* Must be called with the host's GL context current: creates a context that
 * shares its textures and starts the render thread. */
CR_EXPORT int32_t cr_attach_current_context(CrEngine*, CrFrameCallback on_frame, void* user);
/* Latest finished frame (GL_RGBA8). Valid in any context of the share group. */
CR_EXPORT int32_t cr_acquire_frame(CrEngine*, uint32_t* name, uint32_t* w, uint32_t* h);
#ifdef __cplusplus
}
#endif
#endif
