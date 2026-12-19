#include <math.h>
#include <stdio.h>
#include "../src/data/ds_panorama.h"
#include "../src/render/renderer.h"
int main() {
  static uint8_t cells[pica_ds_photo::kPanW * pica_ds_photo::kPanH];
  for (int e = 0; e != pica_ds_photo::kPanH; ++e)
    for (int a = 0; a != pica_ds_photo::kPanW; ++a)
      cells[e * pica_ds_photo::kPanW + a] = pica_ds_photo::kCells[e][a];
  Renderer::PhotoFieldData d;
  d.cell = cells; d.palette = pica_ds_photo::kPalette;
  d.az = pica_ds_photo::kPanW; d.el = pica_ds_photo::kPanH;
  d.elTop = pica_ds_photo::kElTop; d.elBottom = pica_ds_photo::kElBottom;
  Camera cam;
  cam.pos = Vec3(0, 0, 1.65f);
  cam.fovY = 0.9f;
  cam.up = Vec3(0, 0, 1);
  const float yaws[3] = {0.0f, 1.5708f, 3.14159f};
  for (int k = 0; k != 3; ++k) {
    cam.forward = Vec3(cosf(yaws[k]), sinf(yaws[k]), 0);
    cam.Update();
    Renderer r;
    r.Begin(cam, nullptr);
    r.SetSky(0x1234, 0x5678);
    r.SetGroundBackdrop(0x9abc);
    r.SetSkyline(nullptr, 0);
    r.SetPhotofield(&d);
    static uint16_t buf[320 * 240];
    r.FlushTo(buf);
    char name[64];
    snprintf(name, sizeof name, "pc/photo_yaw%d.ppm", (int)(yaws[k] * 57.3f));
    FILE* f = fopen(name, "wb");
    fprintf(f, "P6\n320 240\n255\n");
    for (int i = 0; i != 320 * 240; ++i) {
      const int c = buf[i];
      const unsigned char p[3] = {(unsigned char)(((c >> 11) & 31) * 8), (unsigned char)(((c >> 5) & 63) * 4),
                                  (unsigned char)((c & 31) * 8)};
      fwrite(p, 1, 3, f);
    }
    fclose(f);
    printf("%s\n", name);
  }
  return 0;
}
