// Trace: pitch after a +0.3 and a -0.3 elevator step from trim.
#include <math.h>
#include <stdio.h>

#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"

static void Run(float ele, const char* label) {
  Terrain terrain;
  terrain.SetStyle(0);
  World world;
  world.terrain = &terrain;
  world.turbulence = 0.0f;
  Vec3 sitePos, uphill;
  terrain.LaunchSite(&sitePos, &uphill);
  world.wind = uphill * 6.0f;
  const Vec3 p(sitePos.x, sitePos.y, sitePos.z + 25.0f);
  const Vec3 contour(-uphill.y, uphill.x, 0);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(contour.y, contour.x));
  Glider g;
  g.Init(PlaneDef(0), p, rot);
  g.SetYawDamper(1.0f);
  float ch[10] = {0};
  g.SetControls(ch);
  g.Relaunch(p, rot, 10.0f);
  const float dt = 1.0f / 200.0f;
  for (int i = 0; i != 400; ++i) g.Update(dt, world);
  printf("%s (elevator %+.1f)\n", label, ele);
  printf("  t     pitch     vz    spd\n");
  ch[1] = ele;
  g.SetControls(ch);
  for (int i = 0; i != 200 * 2; ++i) {
    g.Update(dt, world);
    if (i % 40 == 0) {
      const float pitch = asinf(fmaxf(-1.0f, fminf(1.0f, g.Body().rot.RowX().z))) * 57.2958f;
      printf("  %.1f  %7.1f %6.2f %6.1f\n", i * dt, pitch, g.Body().vel.z, g.Speed());
    }
    if (g.Crashed()) {
      printf("  crashed at %.2f s\n", i * dt);
      break;
    }
  }
}

int main() {
  Run(0.3f, "up");
  Run(-0.3f, "down");
  return 0;
}
