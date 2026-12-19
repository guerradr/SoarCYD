#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
int main() {
  for (int pp = 0; pp != PlaneCount(); ++pp) {
    Terrain t; t.SetStyle(0);
    World w; w.terrain = &t; w.turbulence = 0.0f;
    Vec3 site, uphill; t.LaunchSite(&site, &uphill);
    w.wind = uphill * 6.0f;
    const Vec3 contour(-uphill.y, uphill.x, 0);
    const Vec3 p(site.x, site.y, site.z + 25.0f);
    const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(contour.y, contour.x));
    Glider g; g.Init(PlaneDef(pp), p, rot); g.SetYawDamper(1.0f);
    g.Relaunch(p, rot, PlaneInfo(pp).launchSpeed);
    const float dt = 1.0f / 100.0f;
    float ch[10] = {0};
    for (int i = 0; i != 300; ++i) { g.SetControls(ch); g.Update(dt, w); }
    const float speed0 = g.Speed();
    ch[1] = 1.0f;
    ApplyControlThrows(pp, ch);
    float prev = asinf(fmaxf(-1, fminf(1, g.Body().rot.RowX().z))) * 57.3f;
    float at02 = 0, at05 = 0, at10 = 0;
    for (int i = 1; i <= 100; ++i) {
      g.SetControls(ch); g.Update(dt, w);
      const float now = asinf(fmaxf(-1, fminf(1, g.Body().rot.RowX().z))) * 57.3f;
      const float rate = (now - prev) / dt; prev = now;
      if (i == 20) at02 = rate;
      if (i == 50) at05 = rate;
      if (i == 100) at10 = rate;
    }
    printf("%-7s trim %5.1f  full stick pitch rate deg/s: 0.2 s %+6.1f  0.5 s %+6.1f  1.0 s %+6.1f\n",
           PlaneInfo(pp).name, speed0, at02, at05, at10);
  }
  return 0;
}
