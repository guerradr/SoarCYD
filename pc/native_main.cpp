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
    Vec3 uphill(kLaunchGradX, kLaunchGradY, 0);
    if (uphill.LengthSquared() < 1e-6f) uphill = Vec3(1, 0, 0);
    world.wind = uphill.Normalised() * 6.0f;
  }

  const Vec3 start(kLaunchX, kLaunchY, kLaunchZ + 40.0f);
  const Vec3 contour(-kLaunchGradY, kLaunchGradX, 0);
  const Mat3 launchRot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(contour.y, contour.x));
  Glider glider;
  glider.Init(kWeasel, start, launchRot);
  glider.Relaunch(start, launchRot, 9.0f);
  float ch[10] = {0};
  glider.SetControls(ch);
  for (int i = 0; i != 200 * 2; ++i) glider.Update(1.0f / 200.0f, world);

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
  renderer.SetGroundBackdrop(RGB565(125, 140, 125));
  terrain.Render(renderer, camera, glider.Body().pos, 180.0f, RGB565(125, 140, 125));
  DrawGliderShadow(renderer, glider, terrain);
  DrawGlider(renderer, glider);

  // Overlay check: the same HUD pieces the firmware queues.
  const uint16_t black = RGB565(0, 0, 0), white = RGB565(255, 255, 255);
  const uint16_t green = RGB565(0, 255, 0), grey = RGB565(128, 128, 128);
  renderer.FillRect(0, 0, 84, 28, black);
  renderer.Text(3, 2, "12.3 m/s", white, 1);
  renderer.Text(3, 11, "AGL   24 m", white, 1);
  renderer.Text(3, 31, "vario +1.2", green, 1);
  renderer.Text(SCR_W - 3 - 4 * 6, 2, "DSM2", green, 1);
  renderer.Text(SCR_W - 3 - 6 * 6, SCR_H - 9, "20 fps", grey, 1);
  renderer.Ring(86, 168, 40, grey);
  renderer.Ring(86, 168, 6, grey);
  renderer.Dot(86 + 20, 168 - 25, 6, white);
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
