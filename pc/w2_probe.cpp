#include <math.h>
#include <stdio.h>
#include "../src/data/glider_data.h"
using glider_data_ns::kWeasel;
#include "../src/sim/flight.h"
#include "../src/terrain.h"
int main() {
  Terrain terrain;
  Vec3 site, uphill; terrain.LaunchSite(&site, &uphill);
  World world; world.terrain = &terrain; world.wind = uphill * 6.0f; world.turbulence = 0.3f;
  const Vec3 p(site.x, site.y, site.z + 25.0f);
  const Vec3 contour(-uphill.y, uphill.x, 0);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0,0,1), atan2f(contour.y, contour.x));
  Glider g; g.Init(kWeasel, p, rot); g.SetYawDamper(1.0f);
  float ch[10] = {0}; g.SetControls(ch); g.Relaunch(p, rot, 10.0f);
  printf("wind %.2f %.2f  heading az %.1f  contour %.2f %.2f\n", world.wind.x, world.wind.y,
         atan2f(contour.y, contour.x)*57.2958f, contour.x, contour.y);
  for (int i = 1; i <= 200*20; ++i) {
    g.Update(1.0f/200.0f, world);
    if (i % 400 == 0) {
      const RigidBody& b = g.Body();
      printf("  t=%4.1f  drift %+6.1f %+6.1f  z %+6.1f  hdg %+6.1f\n", i*0.005f,
             b.pos.x - site.x, b.pos.y - site.y, b.pos.z - site.z,
             atan2f(b.rot.RowX().y, b.rot.RowX().x)*57.2958f);
    }
    if (g.Crashed()) { printf("  crash %.1f s\n", i*0.005f); break; }
  }
  return 0;
}
