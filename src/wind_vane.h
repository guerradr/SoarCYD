// Wind vane geometry, kept out of main so the projection can be tested.
#ifndef PICASIM_WIND_VANE_H
#define PICASIM_WIND_VANE_H

#include <math.h>

#include "math3d.h"

// Screen-space unit vector of the air flow for a vane oriented to the view:
// +x is right on the panel and +y is down. The arrow points where the air is
// going, so its tail sits where the wind comes from. Returns false in calm air.
inline bool WindVaneDir(const Vec3& wind, const Vec3& forward, float* sx, float* sy) {
  const float speed = sqrtf(wind.x * wind.x + wind.y * wind.y);
  if (speed < 0.3f) return false;
  const float heading = atan2f(forward.y, forward.x);
  const float windDir = atan2f(wind.y, wind.x);
  const float rel = windDir - heading;
  // forward is up the screen; screen-right is forward rotated by -90 degrees,
  // hence the minus on both components.
  *sx = -sinf(rel);
  *sy = -cosf(rel);
  return true;
}

#endif
