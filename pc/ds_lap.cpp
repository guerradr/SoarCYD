#include <math.h>
#include <stdio.h>
#include <initializer_list>
#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
#include "../src/thermals.h"
static float Lap(int plane, bool shear, float bank) {
  Terrain t; t.SetStyle(4);
  World w; w.terrain = &t; w.turbulence = 0.0f;
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  w.wind = uphill * 8.0f;
  w.shearHeight = shear ? 25.0f : 0.0f;
  w.leeSink = true;
  const Vec3 contour(-uphill.y, uphill.x, 0);
  const Vec3 p(site.x, site.y, site.z + 35.0f);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(contour.y, contour.x));
  Glider g; g.Init(PlaneDef(plane), p, rot); g.SetYawDamper(1.0f);
  float ch[10] = {0};
  ch[0] = bank;
  g.SetControls(ch);
  g.Relaunch(p, rot, PlaneInfo(plane).launchSpeed);
  const float dt = 1.0f / 100.0f;
  float best = 0.0f;
  for (int i = 0; i != 100 * 12; ++i) {
    g.SetControls(ch);
    g.Update(dt, w);
    if (g.Crashed()) return -1.0f;
    if (g.Speed() > best) best = g.Speed();
  }
  return best;
}
int main() {
  for (int p = 0; p != PlaneCount(); ++p) {
    for (float b : {0.2f, 0.4f, 0.6f}) {
      printf("%-7s bank %.1f: no shear %6.1f m/s   shear %6.1f m/s\n", PlaneInfo(p).name, b,
             Lap(p, false, b), Lap(p, true, b));
    }
  }
  return 0;
}
