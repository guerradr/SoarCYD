#include <math.h>
#include <stdio.h>
#include "../src/render/renderer.h"
#include "../src/terrain.h"
int main() {
  Terrain t; t.SetStyle(4);
  Vec3 site, uphill; t.LaunchSite(&site, &uphill);
  printf("site %.1f %.1f %.1f uphill %.2f %.2f\n", site.x, site.y, site.z, uphill.x, uphill.y);
  Camera cam;
  const Vec3 contour(-uphill.y, uphill.x, 0);
  cam.pos = Vec3(site.x, site.y, site.z + 25.0f) - contour * 20.0f + Vec3(0, 0, 10);
  cam.forward = (contour * 1.0f + Vec3(0, 0, -0.35f)).Normalised();
  cam.up = Vec3(0, 0, 1);
  cam.fovY = 0.9f;
  cam.Update();
  Renderer r;
  r.Begin(cam, nullptr);
  r.SetSky(0x1234, 0x5678);
  r.SetGroundBackdrop(0x9abc);
  r.SetSkyline(t.Skyline(), Terrain::kSkylineN);
  t.Render(r, cam, 0x8888, false);
  printf("verts %d tris %d drop %d clipped %d\n", r.NumVertices(), r.NumTriangles(),
         r.DroppedTriangles(), r.ClippedTriangles());
  static uint16_t buf[320 * 240];
  r.FlushTo(buf);
  FILE* f = fopen("pc/mtn_off.ppm", "wb");
  fprintf(f, "P6\n320 240\n255\n");
  for (int i = 0; i < 320 * 240; ++i) {
    const int c = buf[i];
    const unsigned char p[3] = {(unsigned char)(((c >> 11) & 31) * 8), (unsigned char)(((c >> 5) & 63) * 4),
                                (unsigned char)((c & 31) * 8)};
    fwrite(p, 1, 3, f);
  }
  fclose(f);
  return 0;
}
