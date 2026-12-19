#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/render/renderer.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
static void Run(int style) {
  Terrain t; t.SetStyle(style);
  Camera cam;
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  cam.pos = Vec3(site.x, site.y, site.z + 30.0f);
  cam.forward = Vec3(1, 0, -0.26f).Normalised();
  cam.up = Vec3(0, 0, 1);
  cam.fovY = 0.9f;
  cam.Update();
  Renderer r;
  r.Begin(cam, nullptr);
  r.SetSky(0, 0);
  r.SetGroundBackdrop(0);
  r.SetSkyline(t.Skyline(), Terrain::kSkylineN);
  t.Render(r, cam, 0, false);
  printf("style %d (%s): verts %d tris %d drop %d\n", style, Terrain::StyleAt(style).name,
         r.NumVertices(), r.NumTriangles(), r.DroppedTriangles());
}
int main() { for (int s = 0; s != Terrain::kStyleCount; ++s) Run(s); return 0; }
