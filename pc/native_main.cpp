// PC-side render check: flies the Weasel with the port's flight model, then
// draws the integrated scene (terrain + glider + chase camera) as a PPM image.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/config.h"
#include "../src/data/glider_data.h"
#include "../src/data/terrain_data.h"
#include "../src/math3d.h"
#include "../src/render/glider_view.h"
#include "../src/render/renderer.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"

class FrameDisplay : public BandDisplay {
 public:
  uint16_t frame[SCR_W * SCR_H];
  void PushBand(int y, int h, const uint16_t* pixels) override {
    memcpy(&frame[y * SCR_W], pixels, SCR_W * h * sizeof(uint16_t));
  }
};

int main(int argc, char** argv) {
  const char* out = argc > 1 ? argv[1] : "frame.ppm";

  Terrain terrain;
  terrain.LoadBaked();

  World world;
  world.terrain = &terrain;
  world.turbulence = 0.3f;
  {
    const float e = 4.0f;
    const float hx = (terrain.Height(kTerrainCameraX + e, kTerrainCameraY) -
                      terrain.Height(kTerrainCameraX - e, kTerrainCameraY)) / (2 * e);
    const float hy = (terrain.Height(kTerrainCameraX, kTerrainCameraY + e) -
                      terrain.Height(kTerrainCameraX, kTerrainCameraY - e)) / (2 * e);
    Vec3 uphill(hx, hy, 0);
    if (uphill.LengthSquared() < 1e-6f) uphill = Vec3(1, 0, 0);
    world.wind = uphill.Normalised() * 6.0f;
  }

  const Vec3 start(kTerrainCameraX, kTerrainCameraY,
                   terrain.Height(kTerrainCameraX, kTerrainCameraY) + 30.0f);
  Glider glider;
  glider.Init(kWeasel, start, Mat3());
  glider.Relaunch(start, Mat3(), 9.0f);
  float ch[10] = {0};
  glider.SetControls(ch);
  for (int i = 0; i != 200 * 3; ++i) glider.Update(1.0f / 200.0f, world);

  Camera camera;
  camera.fovY = 0.9f;
  camera.nearZ = 0.3f;
  camera.farZ = 500.0f;
  camera.up = Vec3(0, 0, 1);
  const Vec3 fwd = glider.Body().rot.RowX();
  camera.pos = glider.Body().pos - fwd * 7.0f + Vec3(0, 0, 2.5f);
  camera.forward = (glider.Body().pos + fwd * 2.0f - camera.pos).Normalised();
  camera.Update();

  Renderer renderer;
  FrameDisplay display;
  renderer.Begin(camera, &display);
  renderer.SetSky(RGB565(38, 92, 176), RGB565(176, 206, 232));
  terrain.Render(renderer, camera, glider.Body().pos, 44.0f, RGB565(176, 206, 232));
  DrawGlider(renderer, glider);

  // Overlay check: the same HUD pieces the firmware queues.
  const uint16_t black = RGB565(0, 0, 0), white = RGB565(255, 255, 255);
  const uint16_t green = RGB565(0, 255, 0), grey = RGB565(128, 128, 128);
  renderer.FillRect(0, 0, 150, 34, black);
  renderer.Text(4, 2, "12.3 m/s", white, 2);
  renderer.Text(4, 18, "AGL   24 m", white, 2);
  renderer.Text(4, 42, "vario +1.2 m/s", green, 2);
  renderer.Text(SCR_W - 8 - 4 * 12, 2, "DSM2", green, 2);
  renderer.Text(SCR_W - 4 - 6 * 12, SCR_H - 16, "20 fps", grey, 2);
  renderer.Ring(86, 168, 40, grey);
  renderer.Ring(86, 168, 6, grey);
  renderer.Dot(86 + 20, 168 - 25, 8, white);
  renderer.Flush();

  FILE* f = fopen(out, "wb");
  if (!f) return 1;
  fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
  for (int i = 0; i != SCR_W * SCR_H; ++i) {
    const uint16_t c = display.frame[i];
    const unsigned char rgb[3] = {(unsigned char)(((c >> 11) & 0x1F) * 255 / 31),
                                 (unsigned char)(((c >> 5) & 0x3F) * 255 / 63),
                                 (unsigned char)((c & 0x1F) * 255 / 31)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
  printf("wrote %s (%d triangles), plane at %.1f %.1f %.1f speed %.1f\n", out,
         renderer.NumTriangles(), glider.Body().pos.x, glider.Body().pos.y, glider.Body().pos.z,
         glider.Speed());
  return 0;
}
