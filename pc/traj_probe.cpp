// Temporary trajectory probe: prints reference states before/after physics work.
#include <math.h>
#include <stdio.h>

#include "../src/content.h"
#include "../src/terrain.h"
#include "../src/thermals.h"
#include "../src/sim/flight.h"

struct Scenario {
  int plane, site;
  float ail, ele, rud;
  const char* name;
};

int main() {
  const Scenario sc[] = {
      {0, 0, 0.0f, 0.0f, 0.0f, "Weasel Meadow"},
      {0, 1, 0.0f, 0.0f, 0.0f, "Weasel Alpine"},
      {1, 2, 0.0f, 0.0f, 0.0f, "Ridge Coast"},
      {2, 4, 0.0f, 0.0f, 0.0f, "Micro Mountains"},
      {3, 0, 0.0f, 0.0f, 0.0f, "ASW15 Meadow"},
      {0, 0, 0.25f, -0.15f, 0.2f, "Weasel Meadow input"},
      {0, 5, 0.0f, 0.0f, 0.0f, "Weasel MtnPhoto"},
  };
  const int n = (int)(sizeof(sc) / sizeof(sc[0]));
  for (int k = 0; k != n; ++k) {
    Terrain t;
    t.SetStyle(sc[k].site);
    World w;
    w.terrain = &t;
    w.turbulence = 0.3f;
    w.wind = t.WindDirection() * 6.0f;
    const TerrainStyle& st = t.Style();
    w.shearZ = st.dynamicSoaring ? st.height : 0.0f;
    w.shearSpan = st.dynamicSoaring ? 40.0f : 0.0f;
    w.leeSink = st.dynamicSoaring;
    ThermalField tf;
    tf.Build(sc[k].site);
    w.thermals = &tf;

    Vec3 site, uphill;
    t.LaunchSite(&site, &uphill);
    const Vec3 p(site.x, site.y, site.z + st.launchAgl);
    const Vec3 wd = t.WindDirection();
    const Vec3 heading(-wd.x, -wd.y, 0.0f);
    const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(heading.y, heading.x));
    Glider g;
    g.Init(PlaneDef(sc[k].plane), p, rot);
    g.SetYawDamper(1.0f);
    g.SetElevatorScale(PlaneElevatorScale(sc[k].plane));
    g.Relaunch(p, rot, PlaneInfo(sc[k].plane).launchSpeed);
    float ch[10] = {sc[k].ail, sc[k].ele, sc[k].rud, 0};
    g.SetControls(ch);
    printf("SC %s\n", sc[k].name);
    for (int s = 1; s <= 2000; ++s) {
      g.Update(1.0f / 100.0f, w);
      if (s % 500 == 0) {
        const RigidBody& b = g.Body();
        printf("  t=%2d pos %.4f %.4f %.4f vel %.4f %.4f %.4f speed %.4f crash %d\n", s / 100,
               b.pos.x, b.pos.y, b.pos.z, b.vel.x, b.vel.y, b.vel.z, g.Speed(),
               (int)g.Crashed());
      }
    }
  }
  return 0;
}
