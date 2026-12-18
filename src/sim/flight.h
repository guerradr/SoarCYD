// Glider flight model: a small rigid body plus a port of PicaSim's aerofoil
// force model (AerofoilDefinition::GetGraphData/GetFlightData/ApplyForces) and
// wing control mixing (Wing::UpdatePrePhysics).
#ifndef PICASIM_FLIGHT_H
#define PICASIM_FLIGHT_H

#include "glider_types.h"

class Terrain;
class ThermalField;

//------------------------------------------------------------------ world
struct AerofoilControl {
  float extraCL = 0, extraCM = 0, extraCD = 0, extraCamber = 0, extraAngle = 0, cdScale = 1;
};

struct World {
  Vec3 wind = Vec3(0, 0, 0);  // base horizontal wind (m/s)
  float turbulence = 0.0f;
  // Wind shear: a layer around the ridge top. The horizontal wind is 35 % of
  // full speed at shearZ - shearSpan and full at shearZ. Crossing that gradient
  // is what a dynamic-soaring lap lives on, so the layer sits where the model
  // actually flies - at the crest - not at the ground. shearSpan 0 disables it.
  float shearZ = 0.0f;
  float shearSpan = 0.0f;
  // Sink in the lee of a ridge, behind the crest: the other half of DS.
  bool leeSink = false;
  const Terrain* terrain = nullptr;
  // Rising columns of air. Null means dead air away from the slope.
  const ThermalField* thermals = nullptr;

  Vec3 WindAt(const Vec3& pos) const;
  float AirDensity(const Vec3& pos) const;
  float TerrainHeight(const Vec3& pos) const;
};

//------------------------------------------------------------------ body
struct RigidBody {
  Vec3 pos;     // centre of mass, world
  Mat3 rot;     // body->world, PicaSim row-vector convention
  Vec3 vel;     // world
  Vec3 angVel;  // world
  Vec3 force, torque;  // world accumulators
  float mass = 1.0f, invMass = 1.0f;
  Mat3 inertia, invInertia;  // body frame

  void Init(const float I[6], const float Iinv[6], float m);
  Transform TM() const;
  Vec3 VelAtPoint(const Vec3& p) const;
  void ApplyForceAt(const Vec3& f, const Vec3& p);
  void ApplyTorque(const Vec3& t);
  void Step(float dt);
};

//------------------------------------------------------------------ glider
class Glider {
 public:
  struct PanelState {
    Transform tm;   // world transform of the panel
    Vec3 vel;       // world velocity at the leading edge
    float control = 0, flapAngle = 0, slopAngle = 0, slopRate = 0;
    float lastAoA = 0, prevFlying = 1;
    Vec3 lastWash, lastForce;
    // Cached flap-angle aerofoil extras; recomputed only when flapAngle moves.
    float aeroKey = 1e30f;
    float aeroExtraCL = 0, aeroExtraCM = 0, aeroExtraCD = 0, aeroExtraCamber = 0,
          aeroExtraAngle = 0;
  };

  void Init(const GliderDef& def, const Vec3& pos, const Mat3& rot);
  void SetControls(const float channels[10]);
  // Elevator throw relative to the baked airframe. Applied here, inside the
  // mixing, because the stick itself is clamped to +-1 before the panels see it
  // (a scale on the channel would be clipped away).
  void SetElevatorScale(float scale) { elevatorScale_ = scale; }
  // Yaw damper: cancels sideslip (so a crosswind does not simply turn the
  // model) and damps yaw rate. The baked elevon-only models have no rudder
  // panel, and this is what gives the rudder stick authority. 0 = off.
  void SetYawDamper(float strength) { yawDamper_ = strength; }
  float YawDamper() const { return yawDamper_; }
  void Update(float dt, const World& world);

  const RigidBody& Body() const { return body_; }
  const GliderDef& Def() const { return *def_; }
  const PanelState& Panel(int i) const { return panels_[i]; }
  int NumPanels() const { return def_->numPanels; }
  float Speed() const { return body_.vel.Length(); }
  float Altitude() const { return body_.pos.z; }
  bool Crashed() const { return crashed_; }
  // Resting on the ground after a soft contact (a landing, not a crash). The
  // plane can still be steered and, with an engine, take off again.
  bool OnGround() const { return grounded_; }
  // Powered-propeller state (zero for unpowered gliders).
  float EngineOmega() const { return engineOmega_; }
  float EngineRpm() const { return engineOmega_ * 9.5492966f; }
  float EngineThrust() const { return engineThrust_; }
  float EngineThrottle() const { return engineThrottle_; }
  void Relaunch(const Vec3& pos, const Mat3& rot, float speed);

 private:
  void ApplyPanelForces(float dt, const World& world, float airDensity, int i);
  void ApplyEngine(float dt, const World& world, float airDensity);
  void ComputeExtents();
  const GliderDef* def_ = nullptr;
  RigidBody body_;
  PanelState panels_[32];
  float channels_[10] = {0};
  float yawDamper_ = 0.0f;
  float elevatorScale_ = 1.0f;
  float elevatorTrim_ = 0.0f;
  bool crashed_ = false;
  bool grounded_ = false;
  // Airframe extents from the panels, for the ground contact points.
  float halfSpan_ = 0.5f, noseLen_ = 0.3f, tailLen_ = 0.5f;
  float engineOmega_ = 0.0f;
  float engineAngle_ = 0.0f;
  float engineThrottle_ = 0.0f;
  float engineThrust_ = 0.0f;
};

#endif
