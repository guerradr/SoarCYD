// Throwaway: the photofield launch at the pilot's own eye height (PicaSim puts
// the aeroplane at the observer camera position, so launchAgl must be 0 there).
// Reports clearance and climb for the two defensible winds.
#include <math.h>
#include <stdio.h>

#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
#include "../src/ui/menu.h"

static void Fly(const char* name, const Vec3& wind, float headingAz, float agl) {
  Terrain t;
  t.SetStyle(5);
  Vec3 site, uphill;
  t.LaunchSite(&site, &uphill);
  World w;
  w.terrain = &t;
  w.turbulence = 0.3f;
  w.wind = wind;
  const float hd = headingAz * 0.0174533f;
  const Vec3 heading(cosf(hd), sinf(hd), 0);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), hd);
  const Vec3 start(site.x, site.y, site.z + agl);
  Glider g;
  g.Init(PlaneDef(0), start, rot);
  g.SetYawDamper(1.0f);
  float ch[10] = {0};
  g.SetControls(ch);
  g.Relaunch(start, rot, 10.0f);
  float clear = 1e9f, best = start.z, worstT = 0;
  float first10 = 1e9f;
  for (int i = 1; i <= 200 * 20; ++i) {
    g.Update(1.0f / 200.0f, w);
    const Vec3& p = g.Body().pos;
    const float c = p.z - t.Height(p.x, p.y);
    if (c < clear) { clear = c; worstT = i * 0.005f; }
    if (i <= 200 * 10 && c < first10) first10 = c;
    if (p.z > best) best = p.z;
    if (g.Crashed()) {
      printf("  %-26s CRASH %.1f s  min clear %+.1f m (at %.1f s)\n", name, i * 0.005f, clear, worstT);
      return;
    }
  }
  printf("  %-26s 20 s ok  min clear %+5.1f m (10 s: %+5.1f)  climbed %+5.1f m\n", name, clear,
         first10, best - start.z);
}

int main() {
  Terrain t;
  t.SetStyle(5);
  Vec3 site, uphill;
  t.LaunchSite(&site, &uphill);
  const float upAz = atan2f(uphill.y, uphill.x) * 57.2958f;
  // PicaSim Panorama.xml windBearing -45 -> air moves toward az 135.
  const Vec3 picWind(cosf(135.0f * 0.0174533f), sinf(135.0f * 0.0174533f), 0);
  printf("camera ground %.1f, eye %.1f, uphill az %+.1f\n", site.z, t.PhotoCamera().z, upAz);
  for (float agl = 0.0f; agl <= 8.0f; agl += 8.0f) {
    printf("launchAgl %.0f:\n", agl);
    Fly("pica wind, throw az -45", picWind * 6.0f, -45.0f, agl);
    Fly("fall-line wind, throw -154.5", uphill * 6.0f, upAz - 180.0f, agl);
    Fly("fall-line wind, throw +25.5", uphill * 6.0f, upAz, agl);
  }
  return 0;
}
