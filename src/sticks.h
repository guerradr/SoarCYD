// Stick shaping for the tiny build. Expo keeps the centre of the stick fine
// and still gives full throw at the ends; the menu offers 0 %, 35 % and 60 %.
#ifndef PICASIM_STICKS_H
#define PICASIM_STICKS_H

#include "math3d.h"

inline float StickExpo(float x, float e = 0.35f) {
  return x * (1.0f - e + e * x * x);
}

// Virtual stick from a touch point on the panel. Right is positive aileron
// (roll right), up is positive elevator (climb): the two axes the touch stick
// had backwards in v0.18.
struct TouchAxes {
  float ail, ele;
};

inline TouchAxes TouchStickAxes(int sx, int sy, int cx, int cy, float radius) {
  TouchAxes a;
  a.ail = ClampToRange((sx - cx) / radius, -1.0f, 1.0f);
  a.ele = ClampToRange((cy - sy) / radius, -1.0f, 1.0f);
  return a;
}

#endif
