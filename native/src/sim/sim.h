#pragma once
#include <atomic>
#include <mutex>
#include "../../include/carrace_api.h"
#include "../audio/sound_state.h"
#include "components.h"
#include "vehicle.h"
namespace cr {
constexpr float kTick = 1.f / 240.f;

struct WheelState {
  float comp, spin, steer, omega, slip, load;
  vec3 contact, normal;
  Surf surf;
  bool grounded;
  float mu, fx, slipLong, slipSide;
};
/// Everything the renderer needs. POD, copied under a short lock, interpolated.
struct Snapshot {
  double time = 0;
  vec3 pos;
  quat rot;
  vec3 vel, angVel;
  WheelState w[4]{};
  float steerWheel = 0, throttle = 0, brake = 0, rpm = 0;
  int gear = 1, car = 0;
  Damage damage;
  int nextCheckpoint = 0;
  uint32_t sparks = 0;
  vec3 sparkPos, sparkDir;
  uint32_t teleports = 0;
};
/// One tyre print, written to a lock-free ring and stamped into the rut map.
struct RutStamp {
  vec3 a, b;
  float width, depth, rubber, churn, dist;
};

/// Similarity-form Magic Formula: normalised force for normalised combined
/// slip rho (1 = peak). Shape factor C sets how sharply grip drops past peak.
float magicFormula(float rho, float C);

class Sim {
 public:
  explicit Sim(const World& w);
  void tick(const CrInput& in, const Weather& we);  // fixed kTick step
  Snapshot snapshot() const;
  void fillTelemetry(CrTelemetry& t) const;
  /// Car and surroundings for the synthesiser; weather and listener fields are left alone.
  void fillSound(SoundState& o) const;
  void placeOnRoad(int road, float s, int dir = 1);
  void teleport(vec3 p, float heading);
  void setVehicle(int i);  // swaps the car in place and repairs it
  void deform(vec3 p, vec3 d, float r);
  uint32_t rutCount() const { return rutHead_.load(std::memory_order_acquire); }
  const RutStamp& rut(uint32_t i) const { return ruts_[i & (kRuts - 1)]; }
  static constexpr uint32_t kRuts = 4096;
  Registry reg;
  Entity car;
  Entity wheels[4];
  GroundSampler ground;

 private:
  void autopilotSystem(CrInput&);
  void inputSystem(const CrInput&);
  void drivetrainSystem();
  void suspensionSystem(const Weather&);
  void tireSystem();
  void bodySystem();
  void collisionSystem();
  void integrateSystem();
  void rutSystem();
  void checkpointSystem();
  void hit(vec3 worldPoint, vec3 normal, float pen, float restitution, float friction, bool dent);
  VehicleSpec v_;
  int carId_ = 0;
  const World& world_;
  double time_ = 0;
  float speed_ = 0, rpm_ = 900;
  bool absActive_ = false;
  vec3 accel_;
  float cUp_ = 0, cDown_ = 0, cReset_ = 0, cRepair_ = 0;
  bool primed_ = false;
  uint32_t sparks_ = 0, teleports_ = 0;
  vec3 sparkPos_, sparkDir_;
  float dentCool_ = 0;
  uint32_t impacts_ = 0;
  float impactSpeed_ = 0, impactSide_ = 0, impactCool_ = 0, scrape_ = 0;
  RutStamp ruts_[kRuts];
  std::atomic<uint32_t> rutHead_{0};
};
}  // namespace cr
