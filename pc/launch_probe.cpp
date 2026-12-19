#include <math.h>
#include <stdio.h>
#include "../src/data/glider_data.h"
using glider_data_ns::kWeasel;
#include "../src/sim/flight.h"
#include "../src/terrain.h"

static void Fly(const char* name, Terrain& t, const Vec3& site, const Vec3& uphill, const Vec3& heading) {
  World w; w.terrain = &t; w.turbulence = 0.0f;
  w.wind = uphill * 6.0f;  // main.cpp: wind blows "uphill" (upslope flow)
  const Mat3 rot = Mat3::AxisAngle(Vec3(0,0,1), atan2f(heading.y, heading.x));
  Glider g; g.Init(kWeasel, site, rot);
  float ch[10] = {0}; g.SetControls(ch);
  g.Relaunch(site, rot, 12.0f);
  float clear = 1e9f, best = site.z, worstAt = 0;
  for (int i = 1; i <= 200 * 20; ++i) {
    g.Update(1.0f/200.0f, w);
    const Vec3& p = g.Body().pos;
    const float c = p.z - t.Height(p.x, p.y);
    if (c < clear) { clear = c; worstAt = i * 0.005f; }
    if (p.z > best) best = p.z;
    if (g.Crashed()) { printf("  %-9s CRASH at %.1f s\n", name, i*0.005f); return; }
  }
  const Vec3& p = g.Body().pos;
  printf("  %-9s az %+6.1f deg  min clear %+6.1f m at %.1f s  climbed %+5.1f m  end (%+.0f,%+.0f,%+.0f)\n",
         name, atan2f(heading.y, heading.x)*57.2958f, clear, worstAt, best - site.z, p.x, p.y, p.z);
}

int main() {
  Terrain t; t.SetStyle(5);
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  const Vec3 contour(-uphill.y, uphill.x, 0.0f);
  const Vec3 downvalley = -uphill;
  const Vec3 towardCrest = uphill;
  printf("launch %.1f %.1f %.1f  ground %.1f  uphill az %+.1f deg\n", site.x, site.y, site.z,
         t.Height(site.x, site.y), atan2f(uphill.y, uphill.x)*57.2958f);
  const Vec3 start(site.x, site.y, site.z + t.Style().launchAgl);
  Fly("contour", t, start, uphill, contour);
  Fly("downvalley", t, start, uphill, downvalley);
  Fly("uphill", t, start, uphill, towardCrest);
  // Terrain profile along each heading, to see what is in front of the pilot.
  const char* names[3] = {"contour", "downvalley", "uphill"};
  const Vec3 dirs[3] = {contour, downvalley, towardCrest};
  for (int k = 0; k != 3; ++k) {
    printf("  profile %-10s", names[k]);
    for (float r = 100; r <= 900; r += 200) {
      const float h = t.Height(site.x + dirs[k].x * r, site.y + dirs[k].y * r);
      printf("  %.0fm:%+.0f", r, h - site.z);
    }
    printf("\n");
  }
  return 0;
}
