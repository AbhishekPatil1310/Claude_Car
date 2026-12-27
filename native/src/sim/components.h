// ECS components. Plain data only; behaviour lives in the systems in sim.cpp.
#pragma once
#include "../core/ecs.h"
#include "../world/world.h"
namespace cr {
struct RigidBody {
  vec3 pos;
  quat rot;
  vec3 vel, angVel;  // pos = centre of mass (world)
  float invMass = 1;
  vec3 inertia{1, 1, 1};  // body-space diagonal
  vec3 force, torque;     // accumulators, cleared per tick
  vec3 lastVel;
};
struct Controls {
  float throttle = 0, brake = 0, steer = 0, handbrake = 0;
  bool abs = true, tcs = true, autoGear = true;
  int drive = 0;
};
struct Drivetrain {
  float engineOmega = 100, throttle = 0;
  int gear = 1;
  float shiftTimer = 0, shiftCooldown = 0;
  float clutchTorque = 0;
  bool tcsActive = false;
};
struct Wheel {
  Entity vehicle = kNull;
  vec3 mount;  // hub at zero travel, relative to centre of mass
  bool front = false, left = false;
  float omega = 0, spin = 0, steer = 0;  // rad/s, rad, rad
  float comp = 0, compVel = 0;           // suspension compression (m), rate
  float load = 0, slip = 0, slipRatio = 0, slipAngle = 0, brakeScale = 1;
  float driveTorque = 0, brakeTorque = 0;
  bool grounded = false;
  vec3 contact, normal{0, 1, 0};
  Surface surf;
  float fx = 0, fy = 0;
  vec2 bristle;
  vec3 lastRut;
  bool hasRut = false;
  float rutDist = 0;
};
struct Dent {
  vec3 pos, dir;
  float radius = 0;
};  // dir length = depth (m)
struct Damage {
  static constexpr int kMax = 8;
  Dent d[kMax];
  int n = 0;
  float total = 0;
};
struct Checkpoint {
  vec3 pos;
  vec2 dir;
  int index;
  float halfWidth;
};
struct RaceTimer {
  int next = 0, count = 0;
  float lap = 0, last = 0, best = 0;
  bool running = false;
};
}  // namespace cr
