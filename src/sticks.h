// Stick shaping for the tiny build: 35% expo, so the centre of the stick is
// fine and the ends still give full throw.
#ifndef PICASIM_STICKS_H
#define PICASIM_STICKS_H

inline float StickExpo(float x) {
  const float e = 0.35f;
  return x * (1.0f - e + e * x * x);
}

#endif
