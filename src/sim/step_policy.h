// Real-time physics stepping policy for the main loop.
//
// The simulation advances by PHYS_DT fixed steps so the flight model stays
// deterministic, but it must keep real time at low frame rates: at 15 fps the
// old loop clamped dt to 0.05 s, so the aeroplane flew at 75% speed. Here the
// full wall-clock frame time is accumulated (capped at kMaxFrameDt only to
// avoid a spiral after a long stall) and the fixed steps are taken from it.
#ifndef PICASIM_STEP_POLICY_H
#define PICASIM_STEP_POLICY_H

#include <math.h>

struct PhysicsStepper {
  static constexpr float kMaxFrameDt = 0.25f;  // cap a long stall (spiral guard)
  static constexpr int kMaxSteps = 30;         // 0.30 s at 100 Hz
  float accum = 0.0f;

  void Reset() { accum = 0.0f; }

  // Plans the fixed steps for one rendered frame, updating the accumulator.
  // Returns the number of PHYS_DT updates the caller must run; *dropped (if
  // non-null) receives whole steps dropped when the cap was reached.
  int Advance(float realDt, float physDt, int* dropped = nullptr) {
    if (dropped) *dropped = 0;
    if (realDt < 0.0f) realDt = 0.0f;
    if (realDt > kMaxFrameDt) realDt = kMaxFrameDt;
    accum += realDt;
    int steps = 0;
    while (accum >= physDt && steps < kMaxSteps) {
      accum -= physDt;
      ++steps;
    }
    if (accum >= physDt) {
      // Still behind after the cap: drop whole steps rather than carrying an
      // ever-growing backlog (spiral of death). Fractional remainder is kept.
      const int drop = (int)(accum / physDt);
      accum -= (float)drop * physDt;
      if (dropped) *dropped = drop;
    }
    return steps;
  }
};

#endif
