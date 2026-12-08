// Camera maths for the two RC views. Kept out of main.cpp so the PC tests can
// check it: a ground-based pilot eye that tracks the model, and the rule that
// keeps the horizon inside the frame while it zooms.
#ifndef PICASIM_CAMERAS_H
#define PICASIM_CAMERAS_H

#include <math.h>

#include "math3d.h"

// Vertical field of view that keeps a target of `span` metres a fixed fraction
// of the frame height: angular size ~ span/distance, so fov = span/(frac*dist).
inline float ZoomFov(float span, float fraction, float distance, float minFov, float maxFov) {
  if (distance < 1e-3f) distance = 1e-3f;
  if (fraction < 1e-3f) fraction = 1e-3f;
  float f = span / (fraction * distance);
  if (f < minFov) f = minFov;
  if (f > maxFov) f = maxFov;
  return f;
}

// A camera with no roll shows the horizon at row h/2 + focal*tan(pitch). This is
// the largest pitch (radians) that still leaves `margin` pixels of ground on
// screen for a given fov.
inline float MaxPitchForHorizon(float fovY, int h, float margin) {
  const float focal = (h * 0.5f) / tanf(fovY * 0.5f);
  return atanf((h * 0.5f - 1.0f - margin) / focal);
}

// Smallest fov that lets a camera aimed `pitch` radians up or down keep the
// horizon row inside the frame. Used by the tests to show that the clamp, not
// the lens, is what guarantees the ground stays visible.
inline float FovForPitch(float pitch, int h, float margin) {
  const float half = h * 0.5f;
  const float den = half - 1.0f - margin;
  if (den < 1.0f) return 3.0f;  // degenerate frame; caller clamps anyway
  const float num = half * fabsf(tanf(pitch));
  return 2.0f * atanf(num / den);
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

// The pilot camera: a fixed eye on the ground that tracks the model. The fov
// comes from the distance, then the aim is clamped so the horizon row always
// stays inside the frame - the ground is the hard requirement, and a model
// thrown steeply overhead simply rides high in the frame instead of dragging
// the view into empty sky.
struct PilotAim {
  Vec3 forward;
  float fovY;
  float pitch;
  bool clamped;  // true when the horizon limit stopped the aim short
};

inline PilotAim AimPilotCamera(const Vec3& eye, const Vec3& target, float span, float fraction,
                               float minFov, float maxFov, int h, float margin, float yawHint) {
  PilotAim a;
  float yaw, pitchModel;
  AimAngles(eye, target, yawHint, &yaw, &pitchModel);

  const float dist = (target - eye).Length();
  a.fovY = ZoomFov(span, fraction, dist, minFov, maxFov);

  // Widen the lens just enough that the clamped aim still frames the model,
  // then re-derive the limit for that lens. Three passes converge: each one
  // only ever widens, so this cannot oscillate.
  float lim = MaxPitchForHorizon(a.fovY, h, margin);
  float pitch = pitchModel;
  for (int it = 0; it != 3; ++it) {
    lim = MaxPitchForHorizon(a.fovY, h, margin);
    pitch = pitchModel > lim ? lim : (pitchModel < -lim ? -lim : pitchModel);
    const float need = 2.1f * fabsf(pitchModel - pitch) + 0.04f;
    if (need <= a.fovY) break;
    const float want = need < maxFov ? need : maxFov;
    if (want <= a.fovY) break;
    a.fovY = want;
  }
  lim = MaxPitchForHorizon(a.fovY, h, margin);
  pitch = pitchModel > lim ? lim : (pitchModel < -lim ? -lim : pitchModel);

  a.clamped = fabsf(pitchModel) > lim + 1e-6f;
  a.pitch = pitch;
  a.forward = ForwardFromYawPitch(yaw, pitch);
  return a;
}

#endif
