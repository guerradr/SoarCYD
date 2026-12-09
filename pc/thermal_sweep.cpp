// Temporary: sweep thermal core/radius to find columns a hands-off model can
// enter without stalling. Not part of the checks.
#include <math.h>
#include <stdio.h>

#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
#include "../src/thermals.h"

static void Run(float core, float radius, float* vz, float* seconds, bool* crashed) {
  Terrain terrain;
  terrain.SetStyle(0);
  Vec3 sitePos, uphill;
  terrain.LaunchSite(&sitePos, &uphill);
  const Vec3 contour(-uphill.y, uphill.x, 0);

  World world;
  world.terrain = &terrain;
  world.turbulence = 0.0f;
  world.wind = uphill * 6.0f;
  ThermalField f;
  f.Build(0);
  f.count = 1;
  f.list[0].x = sitePos.x + contour.x * 30.0f;
  f.list[0].y = sitePos.y + contour.y * 30.0f;
  f.list[0].core = core;
  f.list[0].radius = radius;
  world.thermals = &f;

  const Vec3 p(sitePos.x, sitePos.y, sitePos.z + 25.0f);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(contour.y, contour.x));
  Glider g;
  g.Init(PlaneDef(0), p, rot);
  g.SetYawDamper(1.0f);
  float ch[10] = {0};
  g.SetControls(ch);
  g.Relaunch(p, rot, 10.0f);

  const float dt = 1.0f / 200.0f;
  float sum = 0;
  int n = 0;
  int i = 0;
  *crashed = false;
  for (; i != 200 * 20; ++i) {
    f.Update(dt, world.wind);
    g.Update(dt, world);
    if (g.Crashed()) {
      *crashed = true;
      break;
    }
    if (i > 200) {
      sum += g.Body().vel.z;
      ++n;
    }
  }
  *seconds = i * dt;
  *vz = n ? sum / n : 0.0f;
}

int main() {
  printf("%6s %6s %8s %8s %s\n", "core", "radius", "vz", "seconds", "crashed");
  const float cores[] = {1.5f, 2.0f, 2.5f, 3.0f, 3.6f};
  const float radii[] = {30.0f, 45.0f, 60.0f, 80.0f, 110.0f};
  for (int c = 0; c != 5; ++c) {
    for (int r = 0; r != 5; ++r) {
      float vz = 0, secs = 0;
      bool crashed = false;
      Run(cores[c], radii[r], &vz, &secs, &crashed);
      printf("%6.1f %6.0f %+8.2f %8.1f %s\n", cores[c], radii[r], vz, secs,
             crashed ? "CRASH" : "ok");
    }
  }
  return 0;
}
