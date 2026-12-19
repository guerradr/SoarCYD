#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/render/renderer.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
int main() {
  for (int style = 0; style != Terrain::kStyleCount; ++style) {
    printf("style %d...", style); fflush(stdout);
    Terrain t; t.SetStyle(style);
    Vec3 site, uphill; t.LaunchSite(&site, &uphill);
    printf(" site %.1f %.1f %.1f uphill %.2f %.2f...", site.x, site.y, site.z, uphill.x, uphill.y);
    fflush(stdout);
    const int16_t* sk = t.Skyline();
    printf(" skyline[0] %d...", sk[0]);
    fflush(stdout);
    Camera cam;
    cam.pos = Vec3(site.x, site.y, site.z + 30.0f);
    cam.forward = Vec3(1, 0, -0.26f).Normalised();
    cam.up = Vec3(0, 0, 1);
    cam.fovY = 0.9f;
    cam.Update();
    Renderer r;
    r.Begin(cam, nullptr);
    r.SetSky(0, 0);
    r.SetGroundBackdrop(0);
    r.SetSkyline(sk, Terrain::kSkylineN);
    t.Render(r, cam, 0, false);
    printf(" verts %d tris %d drop %d\n", r.NumVertices(), r.NumTriangles(), r.DroppedTriangles());
    fflush(stdout);
  }
  return 0;
}
