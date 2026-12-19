#include <math.h>
#include <stdio.h>
#include "../src/terrain.h"
int main() {
  Terrain t; t.SetStyle(5);
  const Vec3 cam = t.PhotoCamera();
  printf("cam %.3f %.3f %.3f  ground %.2f\n", cam.x, cam.y, cam.z, t.Height(cam.x, cam.y));
  float rs[64]; int n = 0; for (float r = 8.0f; r < 1400.0f; r *= 1.12f) rs[n++] = r;
  int bestAz = 0; float bestEl = -99;
  for (int a = 0; a < 360; ++a) {
    const float th = a * 0.0174533f;
    const float c = cosf(th), sn = sinf(th);
    float e = -99;
    for (int i = 0; i != n; ++i) {
      const float h = t.Height(cam.x + c * rs[i], cam.y + sn * rs[i]);
      const float el = atan2f(h - cam.z, rs[i]);
      if (el > e) e = el;
    }
    if (e > bestEl) { bestEl = e; bestAz = a; }
    if (a == 212 || a == 210 || a == 148) printf("az %d el %.2f deg\n", a, e * 57.2958f);
  }
  printf("best az %d el %.2f\n", bestAz, bestEl * 57.2958f);
  return 0;
}
