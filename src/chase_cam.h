// Chase camera: follows the direction of TRAVEL (not the body attitude), so
// the view can never tumble with roll or pitch, and the horizon stays level.
#ifndef PICASIM_CHASE_CAM_H
#define PICASIM_CHASE_CAM_H

#include <math.h>

#include "math3d.h"
#include "render/renderer.h"

struct ChaseCam {
  float yaw = 0.0f;   // radians, screen heading
  bool valid = false;  // false until the first update snaps the yaw

  static constexpr float kYawRate = 2.5f;   // 1/s, exponential smoothing
  static constexpr float kPosRate = 6.0f;   // 1/s
  static constexpr float kPitch = 0.26f;    // ~15 degrees down
  // Distance is a member so it can follow the model's size: a 0.9 m Weasel at
  // 7 m was a speck, while a 5 m ASW15 at the same distance fills the frame.
  float dist = 4.2f;    // metres behind the glider (set per plane)
  float height = 2.3f;  // metres above it

  // Heading to use: the horizontal velocity, or the nose when too slow.
  static float TravelYaw(const Vec3& vel, const Vec3& nose) {
    Vec3 travel = vel;
    travel.z = 0.0f;
    if (travel.LengthSquared() < 4.0f) {
      travel = nose;
      travel.z = 0.0f;
    }
    if (travel.LengthSquared() < 1e-4f) travel = Vec3(1, 0, 0);
    return atan2f(travel.y, travel.x);
  }

  // Shortest signed difference between two angles.
  static float AngleDelta(float to, float from) {
    float d = to - from;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    return d;
  }

  // Smoothing factor for a given rate, frame-rate independent.
  static float Blend(float rate, float dt) { return 1.0f - expf(-dt * rate); }

  void Reset(const Camera& cam) {
    yaw = atan2f(cam.forward.y, cam.forward.x);
    valid = true;
  }

  void Update(const Vec3& bodyPos, const Vec3& vel, const Vec3& nose, float dt,
              Camera* cam) {
    const float target = TravelYaw(vel, nose);
    if (!valid) {
      yaw = target;
      valid = true;
    }
    yaw += AngleDelta(target, yaw) * Blend(kYawRate, dt);

    const Vec3 heading(cosf(yaw), sinf(yaw), 0.0f);
    const Vec3 want = bodyPos - heading * dist + Vec3(0, 0, height);
    cam->pos += (want - cam->pos) * Blend(kPosRate, dt);
    cam->forward = Vec3(heading.x * cosf(kPitch), heading.y * cosf(kPitch), -sinf(kPitch));
    cam->up = Vec3(0, 0, 1);
    cam->Update();
  }
};

#endif
