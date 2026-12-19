#include <math.h>
#include <stdio.h>
#include <initializer_list>
#include "../src/photofield.h"
#include "../src/render/renderer.h"

int main() {
  Photofield pf; pf.Build();
  Renderer::PhotoFieldData d;
  d.cell = pf.cell; d.palette = pf.palette;
  d.az = Photofield::kAz; d.el = Photofield::kEl;
  d.elTop = Photofield::kElTop; d.elBottom = Photofield::kElBottom;

  Camera cam;
  cam.pos = Vec3(0, 0, 25);
  cam.fovY = 0.9f;
  cam.up = Vec3(0, 0, 1);
  for (float pitchDeg : {0.0f, -10.0f}) {
    cam.forward = Vec3(cosf(pitchDeg * 3.14159f / 180.0f), 0,
                       sinf(pitchDeg * 3.14159f / 180.0f));
    cam.Update();
    Renderer r;
    r.Begin(cam, nullptr);
    r.SetSky(0x1234, 0x5678);
    r.SetGroundBackdrop(0x9ABC);
    r.SetSkyline(nullptr, 0);
    r.SetPhotofield(&d);
    static uint16_t buf[320 * 240];
    r.FlushTo(buf);
    printf("pitch %+.0f deg: rows (x=160)\n", pitchDeg);
    unsigned prev = 0xFFFFFFFF;
    for (int y = 0; y < 240; ++y) {
      unsigned c = buf[y * 320 + 160];
      if (c != prev) { printf("  y %3d -> %04x\n", y, c); prev = c; }
    }
  }
  return 0;
}
