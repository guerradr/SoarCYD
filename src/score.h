// Flight timer and best-time score. The clock runs from the throw until the
// glider hits something; the best time survives a reboot (main stores it in
// NVS). Pure logic, so the PC tests can drive it.
#ifndef PICASIM_SCORE_H
#define PICASIM_SCORE_H

#include <stdio.h>

struct FlightScore {
  float best = 0.0f;     // longest flight so far, seconds
  float current = 0.0f;  // this flight, seconds
  bool running = false;

  void Start() {
    current = 0.0f;
    running = true;
  }
  void Update(float dt) {
    if (running && dt > 0.0f) current += dt;
  }
  // Ends the flight. Returns true when it beat the best (which is also updated).
  bool Stop() {
    if (!running) return false;
    running = false;
    if (current > best) {
      best = current;
      return true;
    }
    return false;
  }
  bool BeatsBest() const { return running && current > best; }
};

// "1:05" or "0:07" - minutes:seconds, always with a leading zero on seconds.
inline void FormatDuration(char* buf, int n, float seconds) {
  if (seconds < 0.0f) seconds = 0.0f;
  const int total = (int)seconds;
  snprintf(buf, (size_t)n, "%d:%02d", total / 60, total % 60);
}

#endif
