#include <math.h>
#include <stdio.h>
#include <initializer_list>
#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
// Full-stick pitch response at several launch speeds, so a sluggish result can
// be told apart from "it was near stall".
static void Run(int pp, float speed) {
  Terrain t; t.SetStyle(0);
  World w; w.terrain = &t; w.turbulence = 0.0f;
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  w.wind = uphill * 0.0f;
  const Vec3 contour(-uphill.y, uphill.x, 0);
  const Vec3 p(site.x, site.y, site.z + 60.0f);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(contour.y, contour.x));
  Glider g; g.Init(PlaneDef(pp), p, rot); g.SetYawDamper(1.0f);
  g.SetElevatorScale(PlaneElevatorScale(pp));
  g.Relaunch(p, rot, speed);
  const float dt = 1.0f / 100.0f;
  float ch[10] = {0};
  ch[1] = 1.0f;
  float prev = asinf(fmaxf(-1, fminf(1, g.Body().rot.RowX().z))) * 57.3f;
  float at02 = 0, at10 = 0;
  const float v0 = g.Speed();
  for (int i = 1; i <= 100; ++i) {
    g.SetControls(ch);
    g.Update(dt, w);
    const float now = asinf(fmaxf(-1, fminf(1, g.Body().rot.RowX().z))) * 57.3f;
    const float rate = (now - prev) / dt; prev = now;
    if (i == 20) at02 = rate;
    if (i == 100) at10 = rate;
    if (g.Crashed()) { at10 = -999.0f; break; }
  }
  printf("  %-7s start %4.0f m/s: 0.2 s %+6.1f  1.0 s %+6.1f deg/s\n", PlaneInfo(pp).name, v0, at02, at10);
}
int main() {
  for (int pp = 0; pp != PlaneCount(); ++pp) {
    for (float s : {16.0f, 20.0f, 24.0f, 28.0f}) Run(pp, s);
  }
  return 0;
}
