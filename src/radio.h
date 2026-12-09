// Radio setup: which RC channel feeds which axis, whether an axis is inverted,
// and the centre trim. Ported from the owner's StickTime CYD port
// (StickTime/src/main.cpp: axisCh / axisInv / axisTrim), where the same three
// things are only reachable over the serial console.
//
// Axis order matches the model's channel array:
//   0 = aileron, 1 = elevator, 2 = rudder, 3 = throttle
// The default channel order is AETR: AIL <- ch1, ELE <- ch2, RUD <- ch4,
// THR <- ch3 (zero-based 0, 1, 3, 2).
#ifndef PICASIM_RADIO_H
#define PICASIM_RADIO_H

#include <stdint.h>

struct RadioSettings {
  uint8_t ch[4] = {0, 1, 3, 2};
  // Elevator inverted by default: this transmitter's elevator channel reads the
  // other way round, which is why the fixed mapping felt inverted.
  uint8_t inv[4] = {0, 1, 0, 0};
  int16_t trim[4] = {0, 0, 0, 0};
};

// One axis in -1024..1024, from channels already mapped to -1024..1024
// (the S.Bus mapping does that). Invert, then remove the centre trim, then
// clamp. Throttle is never trimmed, exactly as in StickTime.
inline int RadioAxis(const RadioSettings& r, int axis, const int mapped[4]) {
  if (axis < 0 || axis > 3) return 0;
  const uint8_t c = r.ch[axis] & 3;
  int v = mapped[c];
  if (r.inv[axis]) v = -v;
  if (axis != 3) v -= r.trim[axis];
  if (v < -1024) v = -1024;
  if (v > 1024) v = 1024;
  return v;
}

// Captures the current stick positions as centres. Only the three stick axes:
// a throttle is never centred.
inline void RadioCaptureTrim(RadioSettings& r, const int mapped[4]) {
  for (int i = 0; i != 3; ++i) {
    int v = mapped[r.ch[i] & 3];
    if (r.inv[i]) v = -v;
    r.trim[i] = (int16_t)v;
  }
}

#endif
