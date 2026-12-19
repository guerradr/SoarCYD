#include <stdio.h>
#include <math.h>
#include "../src/sim/flight.h"
#include "../src/terrain.h"
int main() {
  Terrain t; t.SetStyle(0);
  World w; w.terrain = &t; w.wind = Vec3(6, 0, 0); w.turbulence = 0;
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  printf("launch %.1f %.1f %.1f  uphill %.2f %.2f  height %.1f\n", site.x, site.y, site.z,
         uphill.x, uphill.y, t.Height(site.x, site.y));
  for (float x = -200; x <= 200; x += 40) {
    const float h = t.Height(x, 0);
    const Vec3 p(x, 0, h + 20.0f);
    printf("x %+6.0f h %6.1f agl 20 wind %.2f %.2f %.2f\n", x, h, w.WindAt(p).x, w.WindAt(p).y,
           w.WindAt(p).z);
  }
  return 0;
}
