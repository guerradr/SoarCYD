#include <math.h>
#include <stdio.h>
#include "../src/data/glider_data.h"
using glider_data_ns::kWeasel;
#include "../src/sim/flight.h"
#include "../src/terrain.h"
static void Run(const char* name, float wx, float wy, float hdg) {
  Terrain t; World w; w.terrain = &t; w.wind = Vec3(wx, wy, 0); w.turbulence = 0.0f;
  const Vec3 start(0, -400, 300);
  Glider g; g.Init(kWeasel, start, Mat3());
  g.SetYawDamper(1.0f);
  float ch[10] = {0}; g.SetControls(ch);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0,0,1), hdg * 0.0174533f);
  g.Relaunch(start, rot, 12.0f);
  float sx = 0, sy = 0; int n = 0;
  for (int i = 1; i <= 200*20; ++i) {
    g.Update(1.0f/200.0f, w);
    if (i > 200*4) { sx += g.Body().vel.x; sy += g.Body().vel.y; ++n; }
    if (g.Crashed()) { printf("  %s crashed %.1f\n", name, i*0.005f); return; }
  }
  const Vec3 d = g.Body().pos - start;
  printf("  %-14s mean v %+5.2f %+5.2f  drift %+6.1f %+6.1f\n", name, sx/n, sy/n, d.x, d.y);
}
int main() {
  Run("calm north", 0.0f, 0.0f, 90.0f);
  Run("east 6 north", 6.0f, 0.0f, 90.0f);
  Run("east 6 east", 6.0f, 0.0f, 0.0f);
  Run("up 6 north", -6.0f, 0.0f, 90.0f);
  return 0;
}
