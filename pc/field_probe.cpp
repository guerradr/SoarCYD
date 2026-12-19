#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
#include "../src/thermals.h"
int main() {
  Terrain t; t.SetStyle(3);
  World w; w.terrain = &t; w.turbulence = 0.0f;
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  w.wind = uphill * 6.0f;
  ThermalField f; f.Build(3);
  f.list[0].radius = 170.0f; f.list[0].core = 3.2f;
  w.thermals = &f;
  const Vec3 p(f.list[0].x, f.list[0].y, 40.0f);
  printf("launch site %.1f %.1f %.1f  uphill %.2f %.2f\n", site.x, site.y, site.z, uphill.x, uphill.y);
  printf("thermal at %.1f %.1f r %.1f core %.1f top %.1f count %d\n", f.list[0].x, f.list[0].y,
         f.list[0].radius, f.list[0].core, f.list[0].top, f.count);
  printf("air at start: %+.2f m/s (agl %.1f)\n", w.WindAt(p).z, p.z - t.Height(p.x, p.y));
  const Mat3 rot = Mat3::AxisAngle(Vec3(0,0,1), atan2f(uphill.y, uphill.x));
  Glider g; g.Init(PlaneDef(0), p, rot); g.SetYawDamper(1.0f);
  float ch[10] = {0}; g.SetControls(ch);
  g.Relaunch(p, rot, 12.0f);
  const float dt = 1.0f/200.0f;
  for (int i = 0; i <= 200*20; ++i) {
    if (i % 400 == 0) {
      const Vec3 q = g.Body().pos;
      printf("t %4.1f z %6.1f vz %+5.2f air %+5.2f spd %5.1f crashed %d\n", i*dt, q.z,
             g.Body().vel.z, w.WindAt(q).z, g.Speed(), (int)g.Crashed());
    }
    if (g.Crashed()) break;
    f.Update(dt, w.wind);
    g.Update(dt, w);
  }
  return 0;
}
