// Camera maths, ported from PicaSim's ground view.
//
// PicaSim source (fetched 2026-12, branch main):
//   source/PicaSim/PicaSim.cpp        - which camera settings each view uses
//   source/PicaSim/Aeroplane.cpp      - GetCameraTargetPosition(), the aim
//   source/Framework/Camera.cpp       - SetupCameraProjection(), the auto zoom
//   source/PicaSim/GameSettings.cpp   - the defaults below
//
// The ground view is an Observer standing on the terrain (1.65 m eye), looking
// at the aeroplane. Two mechanisms make that usable, and neither is a
// distance-driven zoom:
//
//  1. Auto zoom is a BLEND between the view's field of view and the lens that
//     would just cover the aeroplane. PicaSim:
//         autoZoomFOV = 2*atan(radius / distance);
//         FOV = FOV*(1-a) + autoZoomFOV*a;          // a = mGroundViewAutoZoom
//     with radius = boundingRadius / mGroundViewAutoZoomScale, so the model is
//     drawn a bit larger than exactly fitting.
//  2. The aim is LOWERED toward the horizon by a fraction of the model's
//     height above the eye, so the horizon stays in the frame and the model
//     sits high in it:
//         scale = mGroundViewHorizonAmount * (1 - a);
//         target.z -= (target.z - eye.z) * scale;
//
// Defaults from GameSettings.cpp: FOV 70 deg, autoZoom 0.65, autoZoomScale 0.4,
// horizonAmount 0.6, lag 0.1 s.
#ifndef PICASIM_CAMERAS_H
#define PICASIM_CAMERAS_H

#include <math.h>

#include "math3d.h"

// PicaSim's ground view settings, with its defaults.
struct GroundView {
  float fieldOfView = 1.2217305f;  // 70 degrees, vertical
  // PicaSim uses 0.65. On a 2.4 inch panel that leaves a 25 degree lens at long
  // range, which loses the ground as soon as the model is 15 degrees off the
  // eye, so it is eased to 0.55 (a 32-47 degree lens) here.
  float autoZoom = 0.55f;          // 0 = fixed lens, 1 = model just fills it
  float autoZoomScale = 0.4f;      // divides the bounding radius
  float horizonAmount = 0.6f;      // how far to aim below the model
  float lag = 0.1f;                // aim smoothing, seconds
};

// The lens PicaSim's auto zoom produces for a target of `radius` at `distance`.
inline float AutoZoomFov(const GroundView& v, float radius, float distance) {
  if (distance < 0.1f) distance = 0.1f;
  const float zoomRadius = radius / (v.autoZoomScale > 0.01f ? v.autoZoomScale : 0.01f);
  const float zoomFov = 2.0f * atanf(zoomRadius / distance);
  const float a = v.autoZoom < 0.0f ? 0.0f : (v.autoZoom > 1.0f ? 1.0f : v.autoZoom);
  return v.fieldOfView * (1.0f - a) + zoomFov * a;
}

// Where the ground camera looks: the model, pulled down toward the horizon.
inline Vec3 GroundAimPoint(const GroundView& v, const Vec3& eye, const Vec3& target) {
  Vec3 aim = target;
  const float a = v.autoZoom < 0.0f ? 0.0f : (v.autoZoom > 1.0f ? 1.0f : v.autoZoom);
  const float scale = v.horizonAmount * (1.0f - a);
  aim.z -= (target.z - eye.z) * scale;
  return aim;
}

// Direction from an eye to a target, as yaw (about +Z) and pitch (radians).
// Overhead targets keep the last heading so the view cannot spin.
inline void AimAngles(const Vec3& eye, const Vec3& target, float yawHint, float* yaw,
                      float* pitch) {
  const Vec3 d = target - eye;
  const float horiz = sqrtf(d.x * d.x + d.y * d.y);
  if (horiz < 0.05f) {
    *yaw = yawHint;
    *pitch = d.z >= 0.0f ? 1.5533f : -1.5533f;  // 89 degrees up/down
    return;
  }
  *yaw = atan2f(d.y, d.x);
  *pitch = atan2f(d.z, horiz);
}

// Unit forward vector for a yaw/pitch pair (no roll).
inline Vec3 ForwardFromYawPitch(float yaw, float pitch) {
  const float cp = cosf(pitch);
  return Vec3(cp * cosf(yaw), cp * sinf(yaw), sinf(pitch));
}

// Frame-rate independent smoothing factor for a lag in seconds.
inline float LagBlend(float lag) { return lag <= 0.0f ? 1.0f : lag; }

// The ground (pilot) view: PicaSim's Observer plus its ground-view lens and
// horizon aim. `radius` is the model's bounding radius in metres.
struct PilotAim {
  Vec3 forward;
  float fovY;
  float pitch;
};

inline PilotAim AimPilotCamera(const Vec3& eye, const Vec3& target, float radius,
                               const GroundView& v, float yawHint) {
  PilotAim a;
  const Vec3 aimPoint = GroundAimPoint(v, eye, target);
  float yaw, pitch;
  AimAngles(eye, aimPoint, yawHint, &yaw, &pitch);
  a.pitch = pitch;
  a.forward = ForwardFromYawPitch(yaw, pitch);
  a.fovY = AutoZoomFov(v, radius, (target - eye).Length());
  return a;
}

// The attitude window: PicaSim's zoom viewport sets auto zoom to 1 with an
// object size of twice the bounding radius, so the model just fills the frame.
inline float ZoomViewFov(float radius, float distance) {
  if (distance < 0.1f) distance = 0.1f;
  return 2.0f * atanf((2.0f * radius) / distance);
}

// Same idea, but framed by the WING SPAN across the window's width: a glider is
// wide and thin, so a lens that fits its bounding ball leaves the wing as a few
// pixels in a wide window. Filling the width makes the wing line, and therefore
// the roll, readable at any distance.
inline float ZoomViewFovForSpan(float span, float distance, float aspect, float fill = 0.9f) {
  if (distance < 0.1f) distance = 0.1f;
  const float halfAngle = atanf((span * 0.5f) / (distance * fill));
  const float fovH = 2.0f * halfAngle;
  return fovH / aspect;  // vertical field of view
}

#endif
