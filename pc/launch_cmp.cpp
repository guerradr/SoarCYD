#include <math.h>
#include <stdio.h>
#include "../src/data/glider_data.h"
using glider_data_ns::kWeasel;
#include "../src/sim/flight.h"
#include "../src/terrain.h"

static void Fly(const char* name, Terrain& t, const Vec3& wind, float headAzDeg) {
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  World w; w.terrain = &t; w.turbulence = 0.0f; w.wind = wind;
  const float hd = headAzDeg * 0.0174533f;
  const Vec3 heading(cosf(hd), sinf(hd), 0);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0,0,1), hd);
  const Vec3 start(site.x, site.y, site.z + t.Style().launchAgl);
  Glider g; g.Init(kWeasel, start, rot);
  float ch[10] = {0}; g.SetControls(ch);
  g.Relaunch(start, rot, 12.0f);
  float clear = 1e9f, best = start.z;
  for (int i = 1; i <= 200 * 20; ++i) {
    g.Update(1.0f/200.0f, w);
    const Vec3& p = g.Body().pos;
    const float c = p.z - t.Height(p.x, p.y);
    if (c < clear) clear = c;
    if (p.z > best) best = p.z;
    if (g.Crashed()) { printf("  %-22s CRASH %.1f s (min clear %+.0f m)\n", name, i*0.005f, clear); return; }
  }
  printf("  %-22s flew 20 s  min clear %+5.1f m  climbed %+5.1f m\n", name, clear, best - start.z);
}

int main() {
  Terrain t; t.SetStyle(5);
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  // PicaSim Panorama.xml windBearing -45 -> wind blows toward az 135.
  const Vec3 picWind(cosf(135.0f*0.0174533f), sinf(135.0f*0.0174533f), 0);
  printf("fall-line uphill az %+.1f, wind=south-east(135) dot upslope %.2f\n",
         atan2f(uphill.y, uphill.x)*57.2958f, picWind.x*uphill.x + picWind.y*uphill.y);
  Fly("pic wind, launch -45", t, picWind * 6.0f, -45.0f);
  Fly("fall line, launch -154.5", t, uphill * 6.0f, -154.5f);
  Fly("fall line, launch +25.5", t, uphill * -6.0f, 25.5f);
  return 0;
}
