#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
int main() {
  Terrain t; t.SetStyle(0);
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  const Vec3 contour(-uphill.y, uphill.x, 0);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0,0,1), atan2f(contour.y, contour.x));
  printf("%8s %8s %8s %8s %s\n", "throw", "t(s)", "spd", "sink", "note");
  for (float throwSpeed = 10.0f; throwSpeed <= 34.0f; throwSpeed += 3.0f) {
    World w; w.terrain = &t; w.turbulence = 0.0f; w.wind = uphill * 6.0f;
    Glider g; g.Init(PlaneDef(3), Vec3(site.x, site.y, site.z + 25.0f), rot);
    g.SetYawDamper(1.0f);
    float ch[10] = {0}; g.SetControls(ch);
    g.Relaunch(Vec3(site.x, site.y, site.z + 25.0f), rot, throwSpeed);
    const float dt = 1.0f/200.0f;
    float vSum = 0, sinkSum = 0; int n = 0; bool crashed = false; int i = 0;
    for (; i != 200*20; ++i) {
      g.Update(dt, w);
      if (g.Crashed()) { crashed = true; break; }
      if (i > 400) { vSum += g.Speed(); sinkSum += g.Body().vel.z; ++n; }
    }
    printf("%8.1f %8.1f %8.1f %8.2f %s\n", throwSpeed, i*dt, n?vSum/n:0.0f, n?sinkSum/n:0.0f,
           crashed ? "CRASH" : "ok");
  }
  return 0;
}
