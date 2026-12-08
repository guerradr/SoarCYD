// PicaSim CYD port - entry point.
// v0.2: banded software 3D renderer on the CYD display.
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>

#include "config.h"
#include "math3d.h"
#include "render/mesh.h"
#include "render/renderer.h"
#include "terrain.h"

static TFT_eSPI tft;
static SPIClass touchSpi(VSPI);
static XPT2046_Touchscreen touch(TOUCH_SPI_CS, TOUCH_IRQ);

BandDisplay* CreateTftBandDisplay(TFT_eSPI& tft);

static Terrain terrain;
static Renderer renderer;
static BandDisplay* display = nullptr;
static Camera camera;

// A tiny glider drawn from boxes, in PicaSim's local frame (X forward, Y left, Z up).
static void draw_glider(Renderer& r, const Transform& tm) {
  MeshPaint paint(r, tm, Vec3(-0.5f, -0.4f, 0.8f));
  const uint16_t white = RGB565(230, 230, 225);
  const uint16_t red = RGB565(200, 60, 50);
  const uint16_t dark = RGB565(60, 60, 70);
  paint.Box(Vec3(0, 0, 0), Vec3(0.36f, 0.035f, 0.045f), white);        // fuselage
  paint.Box(Vec3(0.12f, 0, 0.01f), Vec3(0.1f, 0.42f, 0.008f), red);     // wing
  paint.Box(Vec3(-0.3f, 0, 0.07f), Vec3(0.05f, 0.006f, 0.06f), white); // fin
  paint.Box(Vec3(-0.3f, 0, 0.025f), Vec3(0.05f, 0.12f, 0.005f), white);// tailplane
  paint.Box(Vec3(0.3f, 0, 0.01f), Vec3(0.05f, 0.03f, 0.03f), dark);    // nose
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("=== PicaSim CYD 0.2 ===");
  Serial.printf("chip=%s cores=%d cpu=%u MHz flash=%u MB heap=%u\n", ESP.getChipModel(),
                ESP.getChipCores(), getCpuFrequencyMhz(), ESP.getFlashChipSize() / (1024 * 1024),
                ESP.getFreeHeap());

  tft.init();
  tft.setRotation(1);
  tft.invertDisplay(false);
  tft.setSwapBytes(true);

  touchSpi.begin(TOUCH_SPI_SCLK, TOUCH_SPI_MISO, TOUCH_SPI_MOSI, TOUCH_SPI_CS);
  touch.begin(touchSpi);
  touch.setRotation(1);

  display = CreateTftBandDisplay(tft);

  terrain.LoadProcedural();
  Serial.printf("terrain height at 0,0 = %.1f m\n", terrain.Height(0, 0));

  camera.fovY = 0.9f;
  camera.nearZ = 0.3f;
  camera.farZ = 400.0f;
  camera.up = Vec3(0, 0, 1);
}

void loop() {
  static uint32_t frames = 0;
  static uint32_t last_ms = 0;
  static float t = 0.0f;
  t += 0.016f;

  // Orbit the camera around the hill, looking at it.
  const Vec3 focus(0, 0, terrain.Height(0, 0) * 0.6f);
  camera.pos = focus + Vec3(cosf(t * 0.4f) * 55.0f, sinf(t * 0.4f) * 55.0f, 18.0f);
  camera.forward = focus - camera.pos;
  camera.Update();

  renderer.Begin(camera, display);
  renderer.SetSky(RGB565(40, 90, 180), RGB565(170, 200, 230));
  terrain.Render(renderer, camera, focus, 44.0f);

  Transform planeTM;
  planeTM.t = Vec3(0, 0, terrain.Height(0, 0) + 8.0f);
  planeTM.m = Mat3::AxisAngle(Vec3(0, 0, 1), t * 0.5f);
  draw_glider(renderer, planeTM);

  const uint32_t renderStart = micros();
  renderer.Flush();
  const uint32_t renderUs = micros() - renderStart;

  frames++;
  const uint32_t now = millis();
  if (now - last_ms >= 1000) {
    Serial.printf("[fps] %lu frames/s, %d tris, flush %lu us, heap %u\n", (unsigned long)frames,
                  renderer.NumTriangles(), (unsigned long)renderUs, ESP.getFreeHeap());
    frames = 0;
    last_ms = now;
  }
}
