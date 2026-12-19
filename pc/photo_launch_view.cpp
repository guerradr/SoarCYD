// PC-side pilot view of the photofield: draws the photograph as the renderer
// will, then overlays the heightfield silhouette in red. If the two agree, the
// red line sits on the photograph's skyline - which is what makes the crash
// plane and the picture the same place.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/data/ds_panorama.h"
#include "../src/render/renderer.h"
#include "../src/terrain.h"

int main(int argc, char** argv) {
  const char* out = argc > 1 ? argv[1] : "pc/photo_launch.ppm";
  const float pitchDeg = argc > 2 ? (float)atof(argv[2]) : 0.0f;
  const float yawDeg = argc > 3 ? (float)atof(argv[3]) : 0.0f;

  static uint8_t cells[pica_ds_photo::kPanW * pica_ds_photo::kPanH];
  for (int e = 0; e != pica_ds_photo::kPanH; ++e)
    for (int a = 0; a != pica_ds_photo::kPanW; ++a)
      cells[e * pica_ds_photo::kPanW + a] = pica_ds_photo::kCells[e][a];

  Terrain terrain;
  terrain.SetStyle(5);
  Vec3 site, uphill;
  terrain.LaunchSite(&site, &uphill);
  (void)uphill;
  // The game's throw: into the wind (main.cpp launch()).
  const Vec3 windDir = terrain.WindDirection();
  const Vec3 heading(-windDir.x, -windDir.y, 0);
  const float yaw = atan2f(heading.y, heading.x) + yawDeg * 0.0174533f;

  Renderer::PhotoFieldData d;
  d.cell = cells;
  d.palette = pica_ds_photo::kPalette;
  d.az = pica_ds_photo::kPanW;
  d.el = pica_ds_photo::kPanH;
  d.elTop = pica_ds_photo::kElTop;
  d.elBottom = pica_ds_photo::kElBottom;
  d.azOffset = Terrain::StyleAt(5).photoAzOffset;

  Camera cam;
  cam.pos = Vec3(site.x, site.y, site.z);
  cam.fovY = 0.9f;
  cam.up = Vec3(0, 0, 1);
  const float pitch = pitchDeg * 0.0174533f;
  cam.forward = Vec3(cosf(pitch) * cosf(yaw), cosf(pitch) * sinf(yaw), sinf(pitch));
  cam.Update();

  Renderer r;
  r.Begin(cam, nullptr);
  r.SetSky(0x1234, 0x5678);
  r.SetGroundBackdrop(0x9abc);
  r.SetSkyline(nullptr, 0);
  r.SetPhotofield(&d);
  static uint16_t buf[320 * 240];
  r.FlushTo(buf);

  // Heightfield silhouette, projected with the same atan the sampler uses.
  const float focal = (240 * 0.5f) / tanf(cam.fovY * 0.5f);
  for (int x = 0; x != 320; ++x) {
    const float az = yaw + atanf(((float)x + 0.5f - 160.0f) / focal);
    const float c = cosf(az), s = sinf(az);
    float best = -1.6f;
    for (float rad = 8.0f; rad < 1400.0f; rad *= 1.12f) {
      const float h = terrain.Height(cam.pos.x + c * rad, cam.pos.y + s * rad);
      const float el = atan2f(h - cam.pos.z, rad);
      if (el > best) best = el;
    }
    const int y = (int)(120.0f - focal * tanf(best - pitch));
    for (int dy = -1; dy <= 1; ++dy) {
      const int yy = y + dy;
      if (yy >= 0 && yy < 240) buf[yy * 320 + x] = 0xF800;  // red
    }
  }

  FILE* f = fopen(out, "wb");
  if (!f) return 1;
  fprintf(f, "P6\n320 240\n255\n");
  for (int i = 0; i != 320 * 240; ++i) {
    const int c = buf[i];
    const unsigned char p[3] = {(unsigned char)(((c >> 11) & 31) * 255 / 31),
                                (unsigned char)(((c >> 5) & 63) * 255 / 63),
                                (unsigned char)((c & 31) * 255 / 31)};
    fwrite(p, 1, 3, f);
  }
  fclose(f);
  printf("%s: yaw %.1f deg, eye %.1f %.1f %.1f, launch heading %.1f deg\n", out,
         yaw * 57.2958f, cam.pos.x, cam.pos.y, cam.pos.z,
         atan2f(heading.y, heading.x) * 57.2958f);
  return 0;
}
