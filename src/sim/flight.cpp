#include "flight.h"

#include <math.h>
#ifdef PICASIM_CONTACT_DEBUG
#include <stdio.h>
#endif

#include "fast_math.h"
#include "../terrain.h"
#include "../thermals.h"

namespace {
const float PI = 3.14159265358979323846f;
const float HALF_PI = PI * 0.5f;
const float TWO_PI = PI * 2.0f;
const float KINEMATIC_VISCOSITY = 1.5e-5f;  // PicaSim's value in AerofoilDefinition.cpp

inline float SmoothStep(float t) {
  t = ClampToRange(t, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

using fastmath::Atan2;
using fastmath::Cos;
using fastmath::Pow;
using fastmath::Sin;

//------------------------------------------------------------------------------
// Port of AerofoilDefinition::GetAspectRatioInSideslip. cos/sin of beta are
// passed in so both the effective and free-air aspect ratios share one trig pair.
float AspectRatioInSideslip(float aspectRatio, float chord, float cosBeta, float sinBeta) {
  const float span = aspectRatio * chord;
  const float area = span * chord;
  const float effSpan = span * cosBeta + chord * sinBeta;
  return Square(effSpan) / area;
}

//------------------------------------------------------------------------------
// Port of AerofoilDefinition::GetGraphData
void GetGraphData(const GAerofoilDef& a, float& angleOfAttack, float& CL, float& flying,
                  float& turbulentDrag, float effectiveAR) {
  // a0 / (1 + a0 / (pi * AR * eff))
  const float CLSlope = 0.1f * 180.0f / PI;
  float CLScale = 1.0f / (1.0f + CLSlope / (PI * effectiveAR));
  const float angleOfAttackScale = ClampToRange(CLScale, 0.3f, 1.0f);
  CLScale = CLScale / angleOfAttackScale;

  float effectiveAoA = angleOfAttack;
  const float THREE_HALVES_PI = HALF_PI * 3.0f;
  if (effectiveAoA < -HALF_PI)
    effectiveAoA += TWO_PI;
  else if (effectiveAoA > THREE_HALVES_PI)
    effectiveAoA -= TWO_PI;

  if (effectiveAoA < HALF_PI)
    effectiveAoA *= angleOfAttackScale;
  else
    effectiveAoA = PI + (effectiveAoA - PI) * angleOfAttackScale;

  effectiveAoA += 8.0f * PI;
  const float deltaAngle = TWO_PI / GRAPH_N;
  const int i = (int)(effectiveAoA / deltaAngle);
  const float fi = (effectiveAoA - i * deltaAngle) / deltaAngle;
  const int i0 = i % GRAPH_N;
  const int i1 = (i0 + 1) % GRAPH_N;

  CL = fi * a.graph[i1][0] + (1.0f - fi) * a.graph[i0][0];
  flying = fi * a.graph[i1][1] + (1.0f - fi) * a.graph[i0][1];
  turbulentDrag = fi * a.graph[i1][2] + (1.0f - fi) * a.graph[i0][2];
  CL *= CLScale;

  angleOfAttack = (i0 + fi) * deltaAngle;
  if (angleOfAttack > PI) angleOfAttack -= TWO_PI;
}

//------------------------------------------------------------------------------
// Port of AerofoilDefinition::GetFlightData
void GetFlightData(const GAerofoilDef& a, const GPanelDef& p, const AerofoilControl& control,
                   float effectiveAR, float speedSq, float speed, float sinBase, float cosBase,
                   float& angleOfAttack, float& CL, float& CD, float& CM, float& flying) {
  const float controlFrac =
      p.controlHalfSpeed > 0.0f ? 1.0f / (1.0f + speedSq / Square(p.controlHalfSpeed)) : 1.0f;

  const float controlDelta = control.extraAngle * controlFrac;
  angleOfAttack += controlDelta;
  float sinAngleOfAttack, sinTwiceAngleOfAttack;
  if (controlDelta == 0.0f) {
    // No flap deflection: the airflow vector already gives sin/cos of the
    // angle of attack, so two sinf calls become two multiplies.
    sinAngleOfAttack = sinBase;
    sinTwiceAngleOfAttack = 2.0f * sinBase * cosBase;
  } else {
    sinAngleOfAttack = Sin(angleOfAttack);
    sinTwiceAngleOfAttack = Sin(2.0f * angleOfAttack);
  }

  float turbulentDrag = 0.0f;
  GetGraphData(a, angleOfAttack, CL, flying, turbulentDrag, effectiveAR);
  const float f = fabsf(flying);

  // CL
  float CLFortyFive = 1.1f;
  CLFortyFive *= 1.0f / (1.0f + 1.0f / effectiveAR);
  CL = f * CL + (1.0f - f) * CLFortyFive * sinTwiceAngleOfAttack;

  const float effectiveness = 1.0f - 0.7f * (1.0f - f);
  CL += control.extraCL * controlFrac * effectiveness;

  // CD (Re-corrected, induced and stalled)
  const float re = speed * p.chord / KINEMATIC_VISCOSITY;
  float reFrac = re / a.refRe;
  reFrac = Maximum(reFrac, a.minReFrac);
  const float reScale = Pow(reFrac, a.CDPower);
  const float CDScale = control.cdScale * reScale;

  const float CDInduced = f * CDScale * CL * CL / (PI * effectiveAR * p.spanEfficiency);
  const float CDControl = f * CDScale * control.extraCD;
  float CDForm = (1.0f - turbulentDrag) * a.CDFlying * CDScale;
  // Stalled drag only contributes when the aerofoil graph reports turbulent
  // flow; in attached cruise turbulentDrag is 0, so the expf/AR stall formula
  // is skipped (exact same result, one fewer expf per panel per step).
  if (turbulentDrag > 0.0f) {
    const float AR = effectiveAR > 1.0f ? effectiveAR : 1.0f / effectiveAR;
    float CDStalled = 2.0f - 0.82f * (1.0f - expf(-17.0f / AR));
    const float extraCDFromCamber = control.extraCamber / (HALF_PI);
    CDStalled += angleOfAttack > 0.0f ? extraCDFromCamber : -extraCDFromCamber;
    const float minStalledCD = 0.1f;
    const float stalledCD = minStalledCD + (a.CDStalled - minStalledCD) * fabsf(sinAngleOfAttack);
    CDForm += turbulentDrag * stalledCD;
  }
  CD = CDForm + CDInduced + CDControl;

  CM = a.CM0 + control.extraCM;
  if (angleOfAttack < HALF_PI && angleOfAttack > -HALF_PI)
    CM += a.CMPerDeg * RadiansToDegrees(angleOfAttack);
  CM *= flying;
}
}  // namespace

//==============================================================================
Vec3 World::WindAt(const Vec3& pos) const {
  Vec3 w = wind;
  // Height above the ground drives both the ridge-lift fade and the thermal
  // profile, so it is computed even when there is no terrain (flat ground).
  float hx = 0.0f, hy = 0.0f;
  const float ground = terrain ? terrain->HeightAndGradient(pos.x, pos.y, &hx, &hy) : 0.0f;
  const float agl = pos.z - ground;
  // Wind shear over the ridge: the air near the surface is slower than the air
  // above it. A glider crossing the gradient in a turn meets faster air each
  // time round, and that difference is the energy a DS lap extracts.
  if (shearSpan > 0.0f) {
    const float t = ClampToRange((pos.z - (shearZ - shearSpan)) / shearSpan, 0.0f, 1.0f);
    const float m = 0.35f + 0.65f * t * t * (3.0f - 2.0f * t);
    w.x *= m;
    w.y *= m;
  }
  // Ridge lift: the air rises where the wind blows into a slope.
  if (terrain != nullptr) {
    // Air rises where the wind runs INTO the slope, i.e. along the gradient
    // (the uphill direction). Positive = lift, negative = the lee.
    const float lift = w.x * hx + w.y * hy;
    const float fade = 1.0f / (1.0f + agl / 40.0f);
    if (lift > 0.0f) {
      w.z += Minimum(lift * fade, 8.0f);
    } else if (leeSink) {
      // Downwind of the crest the flow separates and comes down: a DS site
      // needs that hole in the air, or the far side is just more lift.
      w.z += Maximum(lift * fade, -8.0f);
    }
  }
  // Thermals: rising cores with a sink ring around them.
  if (thermals != nullptr) w.z += thermals->Lift(pos, agl);
  // Light turbulence: cheap pseudo-noise from position and wind strength.
  if (turbulence > 0.0f) {
    const float s = turbulence * 0.5f;
    w.x += s * Sin(pos.x * 0.7f + pos.z * 0.31f) * Cos(pos.y * 0.53f);
    w.y += s * Sin(pos.y * 0.61f - pos.z * 0.23f);
    w.z += s * Sin(pos.x * 0.43f + pos.y * 0.37f);
  }
  return w;
}

//==============================================================================
float World::AirDensity(const Vec3& pos) const {
  // Port of Environment::GetAirDensity
  const float h = pos.z;
  const float p0 = 101.325e3f;
  const float L = 0.0065f;
  const float T0 = 288.15f;
  const float g = 9.81f;
  const float M = 0.0289644f;
  const float R = 8.31447f;
  const float T = T0 - L * h;
  const float p = p0 * Pow(1.0f - L * h / T0, g * M / (R * L));
  return p * M / (R * T);
}

//==============================================================================
float World::TerrainHeight(const Vec3& pos) const {
  return terrain ? terrain->Height(pos.x, pos.y) : 0.0f;
}

//==============================================================================
void RigidBody::Init(const float I[6], const float Iinv[6], float m) {
  mass = m;
  invMass = 1.0f / m;
  inertia = Mat3(Vec3(I[0], I[3], I[4]), Vec3(I[3], I[1], I[5]), Vec3(I[4], I[5], I[2]));
  invInertia = Mat3(Vec3(Iinv[0], Iinv[3], Iinv[4]), Vec3(Iinv[3], Iinv[1], Iinv[5]),
                    Vec3(Iinv[4], Iinv[5], Iinv[2]));
}

//==============================================================================
Transform RigidBody::TM() const { return Transform(rot, pos); }

//==============================================================================
Vec3 RigidBody::VelAtPoint(const Vec3& p) const { return vel + angVel.Cross(p - pos); }

//==============================================================================
void RigidBody::ApplyForceAt(const Vec3& f, const Vec3& p) {
  force += f;
  torque += (p - pos).Cross(f);
}

//==============================================================================
void RigidBody::ApplyTorque(const Vec3& t) { torque += t; }

//==============================================================================
void RigidBody::Step(float dt) {
  if (dt <= 0.0f) return;
  vel += force * (invMass * dt);

  // World inertia inverse: R * I^-1 * R^T (row-vector stored matrices).
  const Mat3 invInertiaWorld = rot * invInertia * rot.Transposed();
  const Mat3 inertiaWorld = rot * inertia * rot.Transposed();
  const Vec3 gyro = angVel.Cross(inertiaWorld.RotateVec(angVel));
  const Vec3 angAcc = invInertiaWorld.RotateVec(torque - gyro);
  angVel += angAcc * dt;

  // Orientation: body-frame increment, applied first (PicaSim's delta * rot).
  const float w = angVel.Length();
  if (w > 1e-6f) {
    const float angle = w * dt;
    const Vec3 localAxis = rot.Transposed().RotateVec(angVel / w);  // world -> body
    rot = Mat3::AxisAngle(localAxis, angle) * rot;
    // Re-orthonormalise against drift.
    const Vec3 rx = rot.RowX().Normalised();
    Vec3 rz = rx.Cross(rot.RowY()).Normalised();
    const Vec3 ry = rz.Cross(rx).Normalised();
    rot = Mat3(rx, ry, rz);
  }

  pos += vel * dt;
  force = Vec3();
  torque = Vec3();
}

//==============================================================================
// Airframe extents used by the ground contact points: the outer wing tip of
// the widest panel and the nose/tail reach. Cached at Init/Relaunch, so the
// per-step contact test is a handful of multiplies.
void Glider::ComputeExtents() {
  halfSpan_ = 0.5f;
  noseLen_ = 0.3f;
  tailLen_ = 0.5f;
  for (int i = 0; i != def_->numPanels; ++i) {
    const GPanelDef& p = def_->panels[i];
    halfSpan_ = Maximum(halfSpan_, fabsf(p.offset.t.y) + 0.5f * p.span);
    noseLen_ = Maximum(noseLen_, p.offset.t.x + 0.5f * p.chord);
    tailLen_ = Maximum(tailLen_, -p.offset.t.x + 0.5f * p.chord);
  }
}

//==============================================================================
void Glider::Init(const GliderDef& def, const Vec3& pos, const Mat3& rot) {
  def_ = &def;
  body_.Init(def.inertia, def.invInertia, def.mass);
  body_.pos = pos;
  body_.rot = rot;
  body_.vel = Vec3();
  body_.angVel = Vec3();
  body_.force = Vec3();
  body_.torque = Vec3();
  crashed_ = false;
  grounded_ = false;
  ComputeExtents();
  elevatorTrim_ = def.elevatorTrim;
  engineOmega_ = 0.0f;
  engineAngle_ = 0.0f;
  engineThrottle_ = 0.0f;
  engineThrust_ = 0.0f;
  for (int i = 0; i != def.numPanels; ++i) {
    panels_[i] = PanelState();
    panels_[i].tm = def.panels[i].offset * body_.TM();
  }
  for (int i = 0; i != 10; ++i) channels_[i] = 0.0f;
}

//==============================================================================
void Glider::SetControls(const float channels[10]) {
  for (int i = 0; i != 10; ++i) channels_[i] = ClampToRange(channels[i], -1.0f, 1.0f);
}

//==============================================================================
void Glider::Relaunch(const Vec3& pos, const Mat3& rot, float speed) {
  body_.pos = pos;
  body_.rot = rot;
  body_.vel = rot.RowX() * speed;  // local +X is forward
  body_.angVel = Vec3();
  body_.force = Vec3();
  body_.torque = Vec3();
  crashed_ = false;
  grounded_ = false;
  ComputeExtents();
  engineOmega_ = 0.0f;
  engineAngle_ = 0.0f;
  engineThrottle_ = 0.0f;
  engineThrust_ = 0.0f;
  for (int i = 0; i != def_->numPanels; ++i) {
    panels_[i] = PanelState();
    panels_[i].tm = def_->panels[i].offset * body_.TM();
  }
}

//==============================================================================
void Glider::Update(float dt, const World& world) {
  if (def_ == nullptr) return;
  if (!crashed_) {
    // Per-wing controls and aerodynamic forces (Wing::UpdatePrePhysics).
    // Air density depends only on altitude and changes by well under a percent
    // across the airframe: computing it once a step instead of once a panel
    // removes 14 powf calls per step, which is a measurable chunk of the frame.
    const float airDensity = world.AirDensity(body_.pos);
    for (int i = 0; i != def_->numPanels; ++i) ApplyPanelForces(dt, world, airDensity, i);

    // Gravity.
    body_.ApplyForceAt(Vec3(0, 0, -9.81f * body_.mass), body_.pos);

    // Propeller engine (PicaSim PropellerEngine ring model); disabled when
    // maxTorque is zero, so all unpowered gliders are unchanged.
    if (def_->engine.maxTorque > 0.0f) ApplyEngine(dt, world, airDensity);

    // Yaw damper / virtual rudder. A crosswind turns an undamped model instead
    // of pushing it sideways; this cancels the sideslip that causes that turn
    // and gives the rudder stick (channel 2) real authority. The moments are
    // scaled by dynamic pressure and the wing's area*span, so the behaviour is
    // the same at any airspeed.
    if (yawDamper_ > 0.0f || channels_[2] != 0.0f) {
      const Vec3 airVel = body_.vel - world.WindAt(body_.pos);
      const float airspeed = airVel.Length();
      if (airspeed > 2.0f) {
        const Vec3 vb = body_.rot.Transposed().RotateVec(airVel);
        const float beta = Atan2(vb.y, vb.x);  // sideslip, 0 in a straight glide
        static float cachedDensity = -1.0f;
        const float q = 0.5f * (cachedDensity > 0.0f ? cachedDensity : world.AirDensity(body_.pos)) *
                        airspeed * airspeed;
        float arm = 0.0f;
        for (int i = 0; i != def_->numPanels; ++i)
          arm += def_->panels[i].area * def_->panels[i].span;
        const float scale = q * arm;
        // Bounded rate controller: ask for a yaw rate that cancels the sideslip
        // (capped, so a gust cannot saturate it), then drive the actual rate
        // towards it. A raw torque feedback diverges here.
        const float b = ClampToRange(beta, -0.35f, 0.35f);
        const float targetRate = -yawDamper_ * 3.0f * b;
        const float err = ClampToRange(targetRate - body_.angVel.z, -5.0f, 5.0f);
        const float torque = 0.010f * err * scale - channels_[2] * 0.050f * scale;
        body_.ApplyTorque(Vec3(0, 0, ClampToRange(torque, -scale, scale)));
      }
    }

    body_.Step(dt);

    // Ground contact. Sample the CG, both wing tips (the real half span) and
    // the nose/tail, take the deepest penetration, and classify it: a hard
    // impact is a crash, anything softer is a landing that rests or rolls on
    // the surface. The body is always pushed out of the ground, so no part can
    // fly below it - the old code only lifted the CG and treated any wing-tip
    // graze at forward speed as a crash, which made landing impossible.
    grounded_ = false;
    {
      Vec3 pts[5];
      float margin[5];
      pts[0] = body_.pos;
      margin[0] = 0.12f;  // fuselage/gear
      pts[1] = body_.pos + body_.rot.RotateVec(Vec3(0, halfSpan_, 0));
      pts[2] = body_.pos + body_.rot.RotateVec(Vec3(0, -halfSpan_, 0));
      margin[1] = margin[2] = 0.03f;
      pts[3] = body_.pos + body_.rot.RotateVec(Vec3(noseLen_, 0, 0));
      pts[4] = body_.pos + body_.rot.RotateVec(Vec3(-tailLen_, 0, 0));
      margin[3] = margin[4] = 0.04f;
      float pen = 0.0f;
      for (int k = 0; k != 5; ++k)
        pen = Maximum(pen, world.TerrainHeight(pts[k]) + margin[k] - pts[k].z);
      if (pen > 0.0f) {
        const float descend = -body_.vel.z;
        const float speed = body_.vel.Length();
        const float bank = acosf(ClampToRange(body_.rot.RowZ().z, -1.0f, 1.0f));
        float slope = 0.0f;
        if (world.terrain) {
          float gx, gy;
          world.terrain->Gradient(body_.pos.x, body_.pos.y, &gx, &gy);
          slope = sqrtf(gx * gx + gy * gy);
        }
        // Hard: coming down fast, way too fast, or fast into a banked/tilted
        // surface (a wing-tip strike or flying into a ridge) rather than
        // settling level onto a runway. Measured: a porpoising hand launch
        // touches at ~4 m/s descent and must land; a hillside skim at 11 m/s
        // on a 20 degree face must crash.
        const bool hard = descend > 4.5f || speed > 22.0f ||
                          (speed > 8.0f && (bank > 0.5f || slope > 0.2f));
#ifdef PICASIM_CONTACT_DEBUG
        printf("[contact] pen %.3f descend %.2f speed %.2f bank %.2f pitch %.2f slope %.2f hard %d\n",
               pen, descend, speed, bank, asinf(ClampToRange(body_.rot.RowX().z, -1.0f, 1.0f)),
               slope, (int)hard);
#endif
        body_.pos.z += pen;
        if (hard) {
          crashed_ = true;
          body_.vel = Vec3();
          body_.angVel = Vec3();
        } else {
          grounded_ = true;
          if (body_.vel.z < 0.0f) body_.vel.z = 0.0f;
          // Constant rolling/sliding resistance (not a speed-proportional
          // drag): light under power so a model can accelerate to takeoff,
          // firm when idle so a landing settles quickly. Rotation is damped
          // either way so a touched-down model does not cartwheel.
          const float hSpeed = sqrtf(body_.vel.x * body_.vel.x + body_.vel.y * body_.vel.y);
          const float decel = (engineThrottle_ > 0.1f ? 0.4f : 6.0f) * dt;
          if (hSpeed > decel && hSpeed > 1e-4f) {
            const float keep = (hSpeed - decel) / hSpeed;
            body_.vel.x *= keep;
            body_.vel.y *= keep;
          } else {
            body_.vel.x = 0.0f;
            body_.vel.y = 0.0f;
          }
          body_.angVel *= expf(-5.0f * dt);
          // With no power, a touched-down model stays on the surface and
          // rolls to a stop instead of bouncing back into the air on residual
          // lift and hitting again harder. Powered models are left free to
          // lift off under throttle.
          if (engineThrottle_ < 0.1f && body_.vel.z > 0.0f) body_.vel.z = 0.0f;
          if (speed < 0.35f && engineThrottle_ < 0.02f) {
            body_.vel = Vec3();
            body_.angVel = Vec3();
          }
        }
      }
    }
  }

  // Update the panel transforms for the next step (Wing::UpdatePostPhysics).
  const Transform bodyTM = body_.TM();
  for (int i = 0; i != def_->numPanels; ++i) {
    PanelState& s = panels_[i];
    const GPanelDef& p = def_->panels[i];
    s.tm = p.offset * bodyTM;
    s.vel = body_.VelAtPoint(s.tm.GetTrans() + s.tm.RowX() * (p.chord * 0.5f * s.prevFlying));
  }
}

//==============================================================================
// PicaSim PropellerEngine::UpdatePrePhysics (ring blade-element model plus
// throttle spool and motor torque limit). The radio's throttle channel is -1
// at idle and +1 at full, so it is remapped to PicaSim's 0..1 engine control.
void Glider::ApplyEngine(float dt, const World& world, float airDensity) {
  const GEngineDef& e = def_->engine;
  engineThrust_ = 0.0f;
  if (e.maxTorque <= 0.0f || e.maxOmega <= 0.0f || e.inertia <= 0.0f || e.numBlades == 0 ||
      e.radius <= 0.0f || e.bladeChord <= 0.0f) {
    return;
  }

  const int channel = e.controlChannel < 10 ? (int)e.controlChannel : 3;
  const float throttleIn = ClampToRange((channels_[channel] + 1.0f) * 0.5f, 0.0f, 1.0f);
  const float exp = e.controlExp > 0.0f ? e.controlExp : 1.0f;
  const float target = Pow(throttleIn, exp);
  const float maxDelta = e.controlRate > 0.0f ? e.controlRate * dt : 1.0f;
  if (target > engineThrottle_)
    engineThrottle_ += Minimum(target - engineThrottle_, maxDelta);
  else
    engineThrottle_ -= Minimum(engineThrottle_ - target, maxDelta);
  engineThrottle_ = ClampToRange(engineThrottle_, 0.0f, 1.0f);

  const Vec3 thrustDir = body_.rot.RowX();
  const Vec3 enginePos = body_.pos + body_.rot.RotateVec(e.position);
  const Vec3 engineVel = body_.VelAtPoint(enginePos);
  const Vec3 wind = world.WindAt(enginePos);
  const float v0 = (engineVel - wind).Dot(thrustDir);
  const float radius = e.radius;
  const float aspectRatio = radius / e.bladeChord;
  const float clPerRadian = e.clPerDegree * (180.0f / PI);
  const float stallHigh = e.stallAngleDeg * PI / 180.0f;
  const float stallRange = 5.0f * PI / 180.0f;
  float propAeroForce = 0.0f;
  float propAeroTorque = 0.0f;
  const int numRings = 4;
  const float dR = radius / (float)numRings;
  for (int ring = 0; ring != numRings; ++ring) {
    const float r = ((float)ring + 0.5f) * radius / (float)numRings;
    const float bladeAngle = Atan2(e.pitch, 2.0f * PI * r);
    const float bladeSpeed = engineOmega_ * r;
    const float airSpeedSq = Square(bladeSpeed) + Square(v0);
    const float airflowAngle = -Atan2(v0, bladeSpeed);
    const float alpha = bladeAngle + airflowAngle;
    float CL = e.cl0 + clPerRadian * alpha;
    const float CDInduced = CL * CL * e.cdInduced / (PI * aspectRatio);
    float CD = e.cd0 + CDInduced;
    float separated = 0.0f;
    if (alpha > stallHigh)
      separated = Minimum((alpha - stallHigh) / stallRange, 1.0f);
    else if (alpha < -stallHigh)
      separated = Minimum(-(alpha + stallHigh) / stallRange, 1.0f);
    if (separated > 0.0f) {
      const float sinTwice = Sin(2.0f * alpha);
      const float sinA = Sin(alpha);
      CL = CL * (1.0f - separated) + separated * 1.1f * sinTwice;
      CD = CD * (1.0f - separated) + separated * fabsf(1.5f * sinA);
    }
    const float dynamicPressure = 0.5f * airDensity * airSpeedSq;
    const float effectiveArea = e.bladeChord * dR;
    const float liftForce = effectiveArea * dynamicPressure * CL;
    const float dragForce = effectiveArea * dynamicPressure * CD;
    const float cosA = Cos(airflowAngle);
    const float sinA = Sin(airflowAngle);
    const float drivingForce = liftForce * cosA + dragForce * sinA;
    const float spinForce = -dragForce * cosA + liftForce * sinA;
    propAeroForce += drivingForce;
    propAeroTorque -= spinForce * r;
  }
  propAeroForce *= (float)e.numBlades;
  propAeroTorque *= (float)e.numBlades;

  float engineTorque = 0.0f;
  const float speedFrac = engineOmega_ / e.maxOmega;
  if (speedFrac < engineThrottle_) {
    const float delta = ClampToRange(engineThrottle_ - speedFrac, -1.0f, 1.0f);
    engineTorque = e.maxTorque * delta * 5.0f;
  }
  float frictionTorque = e.frictionTorque;
  if (dt > 0.0f) {
    const float maxFriction = fabsf(engineOmega_) * e.inertia / dt;
    if (frictionTorque > maxFriction) frictionTorque = maxFriction;
    if (engineTorque > 0.0f) {
      const float required = engineThrottle_ * e.maxOmega - engineOmega_;
      const float maxEngine = required * e.inertia / dt;
      if (engineTorque > maxEngine) engineTorque = maxEngine;
    }
  }
  engineTorque += speedFrac > 0.0f ? -frictionTorque : frictionTorque;
  const float propTorque = engineTorque - propAeroTorque;
  engineOmega_ += (propTorque / e.inertia) * dt;
  if (engineOmega_ < e.minOmega) engineOmega_ = e.minOmega;
  engineAngle_ += engineOmega_ * dt;
  if (engineAngle_ > TWO_PI) engineAngle_ -= TWO_PI;

  body_.ApplyForceAt(thrustDir * propAeroForce, enginePos);
  // The full PicaSim engine also applies the motor reaction torque here.
  // Without the full prop-damping and gyroscopic terms that torque slowly
  // rolls this light aerobatic airframe hands-off, so the CYD model keeps the
  // thrust force and spools the prop but omits the reaction torque.
  engineThrust_ = propAeroForce;
}

//==============================================================================
void Glider::ApplyPanelForces(float dt, const World& world, float airDensity, int i) {
  const GPanelDef& p = def_->panels[i];
  const GAerofoilDef& a = def_->aerofoils[p.aerofoil];
  PanelState& s = panels_[i];

  // --- wing control mixing (Wing::UpdatePrePhysics)
  float control = p.trimControl;
  for (int c = 0; c != AERO_CHANNELS; ++c) {
    const float ch = c == 1 ? (channels_[c] + elevatorTrim_) * elevatorScale_ : channels_[c];
    float v = p.ctrlPer[c] * ch + p.ctrlAbs[c] * fabsf(ch);
    if (v > 0.0f) {
      v = (p.ctrlExp[c] == 1.0f ? v : powf(v, p.ctrlExp[c])) * (1.0f + p.ctrlDiff[c]);
    } else {
      v = -(p.ctrlExp[c] == 1.0f ? -v : powf(-v, p.ctrlExp[c])) * (1.0f - p.ctrlDiff[c]);
    }
    control += v;
  }
  const float maxDelta = p.controlRate * dt;
  if (control > s.control)
    s.control += Minimum(control - s.control, maxDelta);
  else
    s.control -= Minimum(s.control - control, maxDelta);
  s.control = ClampToRange(s.control, -p.controlClamp, p.controlClamp);
  s.flapAngle = s.control * p.degreesPerControl;

  // --- aerofoil control extras (cached while the flap angle is unchanged)
  const float flapAngle = s.flapAngle + s.slopAngle;
  if (flapAngle != s.aeroKey) {
    const float clampedFlap = ClampToRange(flapAngle, -60.0f, 60.0f);
    const float flapRad = DegreesToRadians(flapAngle);
    s.aeroExtraCL = p.CLPerDegree * clampedFlap;
    s.aeroExtraCM = p.CMPerDegree * clampedFlap;
    s.aeroExtraCamber = flapRad * (1.0f - Square(2.0f * p.flapFraction - 1.0f));
    s.aeroExtraCD = p.CDPerDegree * 45.0f * (1.0f - cosf(flapRad));
    s.aeroExtraAngle = asinf(p.flapFraction * sinf(flapRad));
    s.aeroKey = flapAngle;
  }
  AerofoilControl ac;
  ac.extraCL = s.aeroExtraCL;
  ac.extraCM = s.aeroExtraCM;
  ac.extraCamber = s.aeroExtraCamber;
  ac.extraCD = s.aeroExtraCD;
  ac.extraAngle = s.aeroExtraAngle;
  ac.cdScale = def_->dragScale;

  // --- ground effect (AerofoilDefinition::ApplyForces)
  float effectiveAR = p.aspectRatio;
  const Vec3 pos = s.tm.GetTrans();
  if (p.groundEffectSpan > 0.0f) {
    const float height = pos.z - world.TerrainHeight(pos);
    float heightRatio = height / p.groundEffectSpan;
    const float maxHeightRatio = 1.0f / 1.32f;
    const float minHeightRatio = 1.0f / 30.0f;
    if (heightRatio < maxHeightRatio) {
      heightRatio = Maximum(heightRatio, minHeightRatio);
      const float inducedDragFraction =
          1.0f - (1.0f - 1.32f * heightRatio) / (1.05f + 7.4f * heightRatio);
      effectiveAR /= inducedDragFraction;
    }
  }

  // --- airflow in the panel frame
  const Vec3 wind = world.WindAt(pos);
  Vec3 airflow = s.tm.GetTranspose().RotateVec(wind - s.vel);
  const Vec3 airflowDir = airflow.Normalised();
  const float shadowAmount = Minimum(airflowDir.Dot(p.shadow), 1.0f);
  if (shadowAmount > 0.0f) airflow *= 1.0f - shadowAmount;

  float speedSq = Square(airflow.x) + Square(airflow.y) + Square(airflow.z);
  const float minSpeed = 0.000001f;
  if (speedSq < Square(minSpeed)) {
    speedSq = Square(minSpeed);
    airflow.x = -minSpeed;
  }
  const float airspeed = sqrtf(speedSq);

  float tangential = sqrtf(Square(airflow.x) + Square(airflow.y));
  tangential = airflow.x > 0.0f ? tangential : -tangential;
  float freeAirAR = p.aspectRatio;
  {
    // beta = atan2(|y|, |x|) in [0, pi/2]: sin/cos come straight from the
    // airflow components, so no atan2 + trig pair is needed.
    const float ax = fabsf(airflow.x), ay = fabsf(airflow.y);
    const float aplane = fabsf(tangential);
    const float cosBeta = aplane > 0.0f ? ax / aplane : 1.0f;
    const float sinBeta = aplane > 0.0f ? ay / aplane : 0.0f;
    effectiveAR = AspectRatioInSideslip(effectiveAR, p.chord, cosBeta, sinBeta);
    freeAirAR = AspectRatioInSideslip(freeAirAR, p.chord, cosBeta, sinBeta);
  }

  float angleOfAttack = Atan2(airflow.z, -tangential);
  const float invAirspeed = 1.0f / airspeed;
  const float sinBase = airflow.z * invAirspeed;
  const float cosBase = -tangential * invAirspeed;

  float CL, CD, CM, flying;
  GetFlightData(a, p, ac, effectiveAR, speedSq, airspeed, sinBase, cosBase, angleOfAttack, CL, CD,
                CM, flying);
  s.lastAoA = angleOfAttack;
  s.prevFlying = flying;

  // --- force application point
  Vec3 forceApplicationPoint = pos;
  if (flying > 0.0f)
    forceApplicationPoint += s.tm.RowX() * flying * a.liftPosFwd * p.chord * 0.5f;
  else
    forceApplicationPoint -= s.tm.RowX() * flying * a.liftPosRev * p.chord * 0.5f;

  const float dynamicPressure = 0.5f * airDensity * speedSq;
  const float liftForce = p.area * dynamicPressure * CL;
  const float dragForce = p.area * dynamicPressure * CD;
  const float pitchingMoment = -CM * p.area * dynamicPressure * p.chord;

  // airflowDir was already normalised above after the shadow adjustment.
  const Vec3 dragDir = s.tm.RotateVec(airflowDir);
  const Vec3 rightDir = s.tm.RowZ().Cross(dragDir).Normalised();
  Vec3 liftDir = dragDir.Cross(rightDir).Normalised();
  if (airflow.x > 0.0f) liftDir = -liftDir;
  const Vec3 pitchingDir = dragDir.Cross(liftDir);

  const Vec3 force = liftDir * liftForce + dragDir * dragForce;
  const Vec3 moment = pitchingDir * pitchingMoment;

  body_.ApplyForceAt(force, forceApplicationPoint);
  body_.ApplyTorque(moment);

  // Downwash for the next wing's wash interaction (kept for later use).
  const float downwashAngle = (2.0f / PI) * CL / freeAirAR;
  s.lastWash = liftDir * (downwashAngle * airflow.x);
  s.lastForce = force;
}
