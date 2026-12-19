// Throwaway: what every plane does on every site with the corrected wind
// convention (wind = up the face, launch = into the wind), compared with the
// old contour launch. Decides how C1 should throw the model.
#include <math.h>
#include <stdio.h>

#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
#include "../src/ui/menu.h"

static void Fly(int plane, int scenery, bool intoWind) {
  Terrain terrain;
  terrain.SetStyle(scenery);
  World world;
  world.terrain = &terrain;
  world.turbulence = 0.3f;
  Vec3 site, uphill;
  terrain.LaunchSite(&site, &uphill);
  world.wind = terrain.WindDirection() * 6.0f;
  const Vec3 p(site.x, site.y, site.z + terrain.Style().launchAgl);
  Vec3 dir = intoWind ? -terrain.WindDirection()
                      : Vec3(-uphill.y, uphill.x, 0);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(dir.y, dir.x));

  Glider g;
  g.Init(PlaneDef(plane), p, rot);
  g.SetYawDamper(1.0f);
  float ch[10] = {0};
  g.SetControls(ch);
  g.Relaunch(p, rot, PlaneInfo(plane).launchSpeed);
  float t = 20.0f;
  bool crashed = false;
  for (int i = 1; i <= 200 * 20; ++i) {
    g.Update(1.0f / 200.0f, world);
    if (g.Crashed()) {
      crashed = true;
      t = i * 0.005f;
      break;
    }
  }
  printf("  %-7s %-9s %-9s %s %5.1f s  speed %5.1f  hdg %+6.1f (launch %+6.1f)\n",
         PlaneInfo(plane).name, Terrain::StyleAt(scenery).name,
         intoWind ? "into wind" : "contour", crashed ? "crashed" : "flew", t,
         g.Speed(), atan2f(g.Body().rot.RowX().y, g.Body().rot.RowX().x) * 57.2958f,
         atan2f(dir.y, dir.x) * 57.2958f);
}

int main() {
  for (int into = 1; into >= 0; --into) {
    printf("=== %s ===\n", into ? "into wind" : "contour");
    for (int p = 0; p != PlaneCount(); ++p)
      for (int s = 0; s != Terrain::kStyleCount; ++s) Fly(p, s, into != 0);
  }
  return 0;
}
