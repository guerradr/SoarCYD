#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
#include "../src/thermals.h"
static void Run(int plane, float agl) {
  Terrain t; t.SetStyle(4);
  World w; w.terrain = &t; w.turbulence = 0.3f;
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  w.wind = uphill * 6.0f;
  w.shearHeight = 25.0f; w.leeSink = true;
  ThermalField f; f.Build(4); w.thermals = &f;
  const Vec3 contour(-uphill.y, uphill.x, 0);
  const Vec3 p(site.x, site.y, site.z + agl);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(contour.y, contour.x));
  Glider g; g.Init(PlaneDef(plane), p, rot); g.SetYawDamper(1.0f);
  float ch[10] = {0}; g.SetControls(ch);
  g.Relaunch(p, rot, PlaneInfo(plane).launchSpeed);
  const float dt = 1.0f / 100.0f;
  float tsec = 0;
  for (int i = 0; i != 100 * 20; ++i) {
    f.Update(dt, w.wind);
    g.Update(dt, w);
    tsec += dt;
    if (g.Crashed()) break;
  }
  printf("%-7s agl %2.0f: %s at %.1f s, pos %.0f %.0f %.0f speed %.1f\n", PlaneInfo(plane).name,
         agl, g.Crashed() ? "crashed" : "flying", tsec, g.Body().pos.x, g.Body().pos.y,
         g.Body().pos.z, g.Speed());
}
int main() {
  for (int p = 0; p != PlaneCount(); ++p) { Run(p, 25); Run(p, 45); Run(p, 65); }
  return 0;
}
