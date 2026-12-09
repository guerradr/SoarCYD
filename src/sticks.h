// Stick shaping for the tiny build. Expo keeps the centre of the stick fine
// and still gives full throw at the ends; the menu offers 0 %, 35 % and 60 %.
#ifndef PICASIM_STICKS_H
#define PICASIM_STICKS_H

#include "math3d.h"

inline float StickExpo(float x, float e = 0.35f) {
  return x * (1.0f - e + e * x * x);
}

// The baked wing model takes a POSITIVE elevator channel as nose-down (measured
// with pc/ele_probe.cpp: channel +0.3 pitches to -83 degrees in one second,
// channel -0.3 to +80). So "up" on any stick has to become a negative channel;
// without this, pulling the stick back dives.
// The throw is also reduced: at full stick the model rotates 35 degrees in half
// a second, which is far too twitchy for a touch stick or a thumb. 0.65 puts
// 30 % stick at about 23 degrees in half a second (Q3b).
constexpr float kElevatorRate = 0.65f;

inline float StickElevator(float up) { return -up * kElevatorRate; }

// Transmitter elevator direction. A radio whose elevator channel is reversed
// sends "pull back" as a falling value, so the sim has to flip it before the
// model's own convention is applied. `inverted` is the TX ELEV menu setting.
inline float StickElevatorTx(float stickUp, bool inverted) {
  return StickElevator(inverted ? -stickUp : stickUp);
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
