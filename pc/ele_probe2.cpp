#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
// Full-elevator pitch response per plane, at each plane's own trim: the same
// stick in the same air must give a comparable rotation.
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
    // settle 3 s hands-off
    for (int i = 0; i != 300; ++i) { g.SetControls(ch); g.Update(dt, w); }
    const float speed0 = g.Speed();
    const float pitch0 = asinf(fmaxf(-1, fminf(1, g.Body().rot.RowX().z))) * 57.3f;
    ch[1] = 0.5f;
    for (int i = 0; i != 100; ++i) { g.SetControls(ch); g.Update(dt, w); }
    const float pitch1 = asinf(fmaxf(-1, fminf(1, g.Body().rot.RowX().z))) * 57.3f;
    printf("%-7s trim %5.1f m/s  half-stick 1 s: pitch %+5.1f deg  (rate %+5.1f deg/s)\n",
           PlaneInfo(pp).name, speed0, pitch1 - pitch0, (pitch1 - pitch0) / 1.0f);
  }
  return 0;
}
