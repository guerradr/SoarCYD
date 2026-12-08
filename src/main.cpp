// PicaSim CYD port - entry point.
// v0.4: flyable Weasel on the Meadow slope: PicaSim flight model, banded 3D
// renderer, touch stick and S.Bus input, HUD.
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>

#include "config.h"
#include "data/glider_data.h"
#include "data/terrain_data.h"
#include "host/dsm.h"
#include "host/sbus.h"
#include "math3d.h"
#include "render/glider_view.h"
#include "render/renderer.h"
#include "sim/flight.h"
#include "terrain.h"

static TFT_eSPI tft;
static SPIClass touchSpi(VSPI);
static XPT2046_Touchscreen touch(TOUCH_SPI_CS, TOUCH_IRQ);

BandDisplay* CreateTftBandDisplay(TFT_eSPI& tft);

static Terrain terrain;
static Renderer renderer;
static BandDisplay* display = nullptr;
static Camera camera;
static Glider glider;
static World world;
static SbusState sbus;
static dsm_state dsm;
static const char* inputName = "touch";

static float channels[10] = {0};
static bool rcValid = false;
static Vec3 touchStick(0, 0, 0);  // ail, ele, rud in -1..1
static bool touchActive = false;

static const float PHYS_DT = 1.0f / 200.0f;

//------------------------------------------------------------------------------
static void launch() {
  const Vec3 p(kTerrainCameraX, kTerrainCameraY,
               terrain.Height(kTerrainCameraX, kTerrainCameraY) + 40.0f);
  Mat3 rot;  // +X forward
  glider.Relaunch(p, rot, kWeasel.launchSpeed);
  camera.pos = p - rot.RowX() * 6.0f + Vec3(0, 0, 2.0f);
  camera.forward = rot.RowX();
}

//------------------------------------------------------------------------------
static void init_world() {
  world.terrain = &terrain;
  world.turbulence = 0.3f;
  // Blow the wind uphill at the launch point so the slope gives lift.
  const float e = 4.0f;
  const float hx = (terrain.Height(kTerrainCameraX + e, kTerrainCameraY) -
                    terrain.Height(kTerrainCameraX - e, kTerrainCameraY)) / (2 * e);
  const float hy = (terrain.Height(kTerrainCameraX, kTerrainCameraY + e) -
                    terrain.Height(kTerrainCameraX, kTerrainCameraY - e)) / (2 * e);
  Vec3 uphill(hx, hy, 0);
  if (uphill.LengthSquared() < 1e-6f) uphill = Vec3(1, 0, 0);
  world.wind = uphill.Normalised() * 6.0f;
  Serial.printf("[wind] %.2f %.2f 0\n", world.wind.x, world.wind.y);
}

//------------------------------------------------------------------------------
static void touch_map(int rx, int ry, int* sx, int* sy) {
  const int x = (int)ClampToRange(rx, 200, 3900);
  const int y = (int)ClampToRange(ry, 200, 3900);
  *sx = (x - 200) * (SCR_W - 1) / 3700;
  *sy = (y - 200) * (SCR_H - 1) / 3700;
}

//------------------------------------------------------------------------------
static void read_input(bool crashed) {
  // DSM2 satellite on GPIO 27 first, then S.Bus on GPIO 22, then touch.
  DsmPoll(&dsm);
  SbusPoll(&sbus);
  channels[0] = channels[1] = channels[2] = channels[3] = 0.0f;
  rcValid = false;
  uint16_t raw[4] = {992, 992, 992, 992};
  if (dsm.valid) {
    rcValid = true;
    inputName = "DSM2";
    for (int i = 0; i != 4; ++i) raw[i] = dsm.ch[i];
  } else if (sbus.valid) {
    rcValid = true;
    inputName = "S.Bus";
    for (int i = 0; i != 4; ++i) raw[i] = sbus.ch[i];
  }
  if (rcValid) {
    channels[0] = -SbusMap(raw[0]) / 1024.0f;  // aileron
    channels[1] = SbusMap(raw[1]) / 1024.0f;   // elevator
    channels[3] = SbusMap(raw[2]) / 1024.0f;   // throttle
    channels[2] = SbusMap(raw[3]) / 1024.0f;   // rudder
  }

  touchActive = false;
  if (touch.touched()) {
    const TS_Point p = touch.getPoint();
    int sx, sy;
    touch_map(p.x, p.y, &sx, &sy);
    if (crashed) {
      launch();
      return;
    }
    // Virtual stick: centre (86, 168), full deflection at 64 px.
    // The dot follows the finger: up is positive.
    touchStick.x = ClampToRange((168 - sy) / 64.0f, -1.0f, 1.0f);
    touchStick.y = ClampToRange((sx - 86) / 64.0f, -1.0f, 1.0f);
    touchActive = true;
    if (!rcValid) {
      channels[0] = -touchStick.y;  // same sign as the RC mapping
      channels[1] = touchStick.x;
    }
  }
}

//------------------------------------------------------------------------------
static void update_camera(float dt) {
  const Vec3 forward = glider.Body().rot.RowX();
  const Vec3 want = glider.Body().pos - forward * 7.0f + Vec3(0, 0, 2.5f);
  const float k = 1.0f - expf(-dt * 6.0f);
  camera.pos += (want - camera.pos) * k;
  camera.forward = (glider.Body().pos + forward * 2.0f - camera.pos).Normalised();
  camera.up = Vec3(0, 0, 1);
  camera.Update();
}

//------------------------------------------------------------------------------
static const uint16_t SKY_TOP = RGB565(38, 92, 176);
static const uint16_t SKY_HORIZON = RGB565(176, 206, 232);

static void queue_hud(Renderer& r, float fps, float vario) {
  char buf[64];
  const uint16_t bg = TFT_BLACK;
  r.FillRect(0, 0, 150, 34, bg);
  snprintf(buf, sizeof buf, "%4.1f m/s", glider.Speed());
  r.Text(4, 2, buf, TFT_WHITE, 2);
  snprintf(buf, sizeof buf, "AGL %4.0f m",
           glider.Altitude() - terrain.Height(glider.Body().pos.x, glider.Body().pos.y));
  r.Text(4, 18, buf, TFT_WHITE, 2);

  r.FillRect(0, 40, 150, 16, bg);
  snprintf(buf, sizeof buf, "vario %+4.1f m/s", vario);
  r.Text(4, 42, buf, vario >= 0 ? TFT_GREEN : TFT_ORANGE, 2);

  r.FillRect(SCR_W - 150, 0, 150, 16, bg);
  r.Text(SCR_W - 8 - (int)strlen(inputName) * 12, 2, inputName,
         rcValid ? TFT_GREEN : TFT_YELLOW, 2);

  r.FillRect(SCR_W - 78, SCR_H - 16, 78, 14, bg);
  snprintf(buf, sizeof buf, "%.0f fps", fps);
  r.Text(SCR_W - 4 - (int)strlen(buf) * 12, SCR_H - 16, buf, TFT_DARKGREY, 2);

  if (touchActive) {
    r.Ring(86, 168, 40, TFT_DARKGREY);
    r.Ring(86, 168, 6, TFT_DARKGREY);
    r.Dot(86 + (int)(touchStick.y * 40), 168 - (int)(touchStick.x * 40), 8, TFT_WHITE);
  }
}

//------------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("=== PicaSim CYD 0.5 ===");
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

  SbusBegin();
  DsmBegin(PPM_RX_PIN);

  display = CreateTftBandDisplay(tft);
  terrain.LoadBaked();
  init_world();

  camera.fovY = 0.9f;
  camera.nearZ = 0.3f;
  camera.farZ = 500.0f;

  glider.Init(kWeasel, Vec3(kTerrainCameraX, kTerrainCameraY, terrain.Height(kTerrainCameraX, kTerrainCameraY) + 30.0f), Mat3());
  launch();

  Serial.printf("[sim] %s, mass %.3f kg, %d panels, heap %u\n", kWeasel.name, kWeasel.mass,
                kWeasel.numPanels, ESP.getFreeHeap());
}

//------------------------------------------------------------------------------
void loop() {
  static uint32_t lastUs = micros();
  static float accum = 0;
  static float fps = 0, fpsAccum = 0;
  static uint32_t fpsFrames = 0;
  static float vario = 0;

  const uint32_t nowUs = micros();
  float dt = (nowUs - lastUs) * 1e-6f;
  lastUs = nowUs;
  dt = ClampToRange(dt, 0.0f, 0.05f);

  read_input(glider.Crashed());
  glider.SetControls(channels);

  accum += dt;
  int steps = 0;
  while (accum >= PHYS_DT && steps < 10) {
    glider.Update(PHYS_DT, world);
    accum -= PHYS_DT;
    ++steps;
  }
  if (steps == 0 && accum > PHYS_DT * 10) accum = 0;  // fell behind: drop time

  vario = vario * 0.95f + glider.Body().vel.z * 0.05f;
  update_camera(dt);

  fpsAccum += dt;
  fpsFrames++;
  if (fpsAccum > 0.5f) {
    fps = fpsFrames / fpsAccum;
    fpsAccum = 0;
    fpsFrames = 0;
  }

  renderer.Begin(camera, display);
  renderer.SetSky(SKY_TOP, SKY_HORIZON);
  terrain.Render(renderer, camera, glider.Body().pos, 44.0f, SKY_HORIZON);
  DrawGlider(renderer, glider);
  queue_hud(renderer, fps, vario);

  bool showCrash = glider.Crashed();
  if (showCrash) {
    // With no one at the screen (or a TX in hand) keep the demo flying.
    static uint32_t crashedSince = 0;
    if (crashedSince == 0) crashedSince = millis();
    if (millis() - crashedSince > 2000) {
      crashedSince = 0;
      launch();
      showCrash = false;
    } else {
      const char* msg = "CRASHED - tap to relaunch";
      renderer.FillRect(0, SCR_H / 2 - 20, SCR_W, 40, TFT_BLACK);
      renderer.Text((SCR_W - (int)strlen(msg) * 12) / 2, SCR_H / 2 - 8, msg, TFT_RED, 2);
    }
  }
  renderer.Flush();

#ifdef PICASIM_RELEASE
  // nothing
#else
  static uint32_t lastLog = 0;
  if (millis() - lastLog > 1000) {
    lastLog = millis();
    Serial.printf("[sim] pos %.1f %.1f %.1f speed %.1f heap %u | %s frames %u resync %u hi %d ch %u %u %u %u\n",
                  glider.Body().pos.x, glider.Body().pos.y, glider.Body().pos.z, glider.Speed(),
                  ESP.getFreeHeap(), inputName, (unsigned)dsm.frames,
                  (unsigned)dsm.resync, (int)dsm.hi_res, dsm.ch[0], dsm.ch[1], dsm.ch[2],
                  dsm.ch[3]);
  }
#endif
}
