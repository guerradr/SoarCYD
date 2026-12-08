// PC-side render check: draws one frame with the same renderer and terrain
// code the CYD firmware uses and writes it as a PPM image.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/config.h"
#include "../src/math3d.h"
#include "../src/render/mesh.h"
#include "../src/render/renderer.h"
#include "../src/terrain.h"

class FrameDisplay : public BandDisplay {
 public:
  uint16_t frame[SCR_W * SCR_H];
  void PushBand(int y, int h, const uint16_t* pixels) override {
    memcpy(&frame[y * SCR_W], pixels, SCR_W * h * sizeof(uint16_t));
  }
};

static void draw_glider(Renderer& r, const Transform& tm) {
  MeshPaint paint(r, tm, Vec3(-0.5f, -0.4f, 0.8f));
  const uint16_t white = RGB565(230, 230, 225);
  const uint16_t red = RGB565(200, 60, 50);
  const uint16_t dark = RGB565(60, 60, 70);
  paint.Box(Vec3(0, 0, 0), Vec3(0.36f, 0.035f, 0.045f), white);
  paint.Box(Vec3(0.12f, 0, 0.01f), Vec3(0.1f, 0.42f, 0.008f), red);
  paint.Box(Vec3(-0.3f, 0, 0.07f), Vec3(0.05f, 0.006f, 0.06f), white);
  paint.Box(Vec3(-0.3f, 0, 0.025f), Vec3(0.05f, 0.12f, 0.005f), white);
  paint.Box(Vec3(0.3f, 0, 0.01f), Vec3(0.05f, 0.03f, 0.03f), dark);
}

int main(int argc, char** argv) {
  const char* out = argc > 1 ? argv[1] : "frame.ppm";
  const float t = argc > 2 ? (float)atof(argv[2]) : 0.8f;

  Terrain terrain;
  terrain.LoadProcedural();
  Renderer renderer;
  FrameDisplay display;
  Camera camera;
  camera.fovY = 0.9f;
  camera.nearZ = 0.3f;
  camera.farZ = 400.0f;
  camera.up = Vec3(0, 0, 1);

  const Vec3 focus(0, 0, terrain.Height(0, 0) * 0.6f);
  camera.pos = focus + Vec3(cosf(t * 0.4f) * 55.0f, sinf(t * 0.4f) * 55.0f, 18.0f);
  camera.forward = focus - camera.pos;
  camera.Update();

  renderer.Begin(camera, &display);
  renderer.SetSky(RGB565(40, 90, 180), RGB565(170, 200, 230));
  terrain.Render(renderer, camera, focus, 44.0f);

  Transform planeTM;
  planeTM.t = Vec3(0, 0, terrain.Height(0, 0) + 8.0f);
  planeTM.m = Mat3::AxisAngle(Vec3(0, 0, 1), t * 0.5f);
  draw_glider(renderer, planeTM);

  renderer.Flush();

  FILE* f = fopen(out, "wb");
  if (!f) return 1;
  fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
  for (int i = 0; i != SCR_W * SCR_H; ++i) {
    const uint16_t c = display.frame[i];
    const unsigned char rgb[3] = {
        (unsigned char)(((c >> 11) & 0x1F) * 255 / 31),
        (unsigned char)(((c >> 5) & 0x3F) * 255 / 63),
        (unsigned char)((c & 0x1F) * 255 / 31)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
  printf("wrote %s (%d triangles)\n", out, renderer.NumTriangles());
  return 0;
}
