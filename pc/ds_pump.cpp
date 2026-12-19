#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
static void Pump(int plane, bool shear) {
  Terrain t; t.SetStyle(4);
  World w; w.terrain = &t; w.turbulence = 0.0f;
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  w.wind = uphill * 8.0f;
  w.shearZ = shear ? t.Style().height : 0.0f;
  w.shearSpan = shear ? 40.0f : 0.0f;
  w.leeSink = true;
  const Vec3 contour(-uphill.y, uphill.x, 0);
  const Vec3 p(site.x, site.y, site.z + 55.0f);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(contour.y, contour.x));
  Glider g; g.Init(PlaneDef(plane), p, rot); g.SetYawDamper(1.0f);
  g.Relaunch(p, rot, PlaneInfo(plane).launchSpeed);
  const float dt = 1.0f / 100.0f;
  float ch[10] = {0};
  float best = 0, zmax = -1e9f, zmin = 1e9f;
  int step = 0;
  for (; step != 100 * 15; ++step) {
    const float tt = step * dt;
    ch[1] = 0.30f * sinf(tt * 1.5708f);  // pump: 4 s dive-and-climb cycle
    g.SetControls(ch);
    g.Update(dt, w);
    if (g.Crashed()) break;
    if (g.Speed() > best) best = g.Speed();
    const float z = g.Body().pos.z;
    if (z > zmax) zmax = z;
    if (z < zmin) zmin = z;
  }
  printf("%-7s shear %d: %s at %.1f s, max speed %5.1f, alt band %.0f..%.0f\n",
         PlaneInfo(plane).name, (int)shear, g.Crashed() ? "crashed" : "flying", step * dt, best,
         zmin, zmax);
}
int main() {
  for (int p = 0; p != PlaneCount(); ++p) { Pump(p, false); Pump(p, true); }
  return 0;
}
