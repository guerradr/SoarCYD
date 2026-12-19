// SoarCYD - PicaSim CYD port - entry point.
// v0.4: flyable Weasel on the Meadow slope: PicaSim flight model, banded 3D
// renderer, touch stick and S.Bus input, HUD.
// v0.19: touch menu for plane, scenery, wind, turbulence and expo.
#include <Arduino.h>
#include <Preferences.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <esp_system.h>

#include "config.h"
#include "cameras.h"
#include "data/ds_panorama.h"
#include "data/flatland_panorama.h"
#include "data/mountains_panorama.h"
#include "photofield.h"
#include "radio.h"
#include "score.h"
#include "thermals.h"
#include "chase_cam.h"
#include "content.h"
#include "sticks.h"
#include "data/glider_data.h"
#include "host/dsm.h"
#include "host/sbus.h"
#include "math3d.h"
#include "render/glider_view.h"
#include "render/renderer.h"
#include "sim/flight.h"
#include "sim/step_policy.h"
#include "terrain.h"
#include "ui/hud.h"
#include "ui/magnifier.h"
#include "ui/menu.h"
#include "ui/radio_page.h"
#include "ui/start_screen.h"
#include "wind_vane.h"

static TFT_eSPI tft;
static SPIClass touchSpi(VSPI);
static XPT2046_Touchscreen touch(TOUCH_SPI_CS, TOUCH_IRQ);

BandDisplay* CreateTftBandDisplay(TFT_eSPI& tft);
void RequestFrameDump();
bool FrameDumpPending();
void StartFrameIdentityCheck(int frames);

static Terrain terrain;
static Renderer renderer;
static BandDisplay* display = nullptr;
static Camera camera;
static Glider glider;
static World world;
static SbusState sbus;
static dsm_state dsm;
static Preferences prefs;
static Menu menu;
static StartScreen startScreen;
static Settings settings;
static const char* inputName = "touch";
static bool uiDirty = true;            // start screen needs a redraw
static int soakFrames = 0;             // identity soak: force this many static renders
static uint32_t lastTouchMs = 0;       // last finger/serial tap acted
static uint32_t flightHintUntil = 0;   // boot hint deadline after FLY

static float channels[10] = {0};
static float debugThrottle = -1.0f;  // serial T override, -1 = use radio/touch
static bool rcValid = false;
static TouchAxes touchStick = {0.0f, 0.0f};  // ail, ele in -1..1
static bool touchActive = false;

// Chase-camera yaw, smoothed so the view can never tumble: it follows the
// direction of travel, not the body attitude (which swings with roll/pitch).
static ChaseCam chase;

// Pilot view: the fixed eye on the ground the model is flown from: the upper
// forward slope for analytic sites, the photograph camera point for heightfield
// photos. It never moves during a flight, so the hill can hide the model as it
// would in life.
static Vec3 pilotEye;
static float pilotYaw = 0.0f;    // smoothed aim heading
static float pilotPitch = 0.0f;  // smoothed aim pitch

// One shared offscreen lens buffer serves whichever lens is active (PIP or
// MAG); only one is ever shown and it is rendered every frame at full rate.
// 64x64 words holds both the 80x48 PIP and the 64x64 centre magnifier.
static const int PIP_W = 80, PIP_H = 48;
static const int MAG_W = MagnifierLayout::kSize, MAG_H = MagnifierLayout::kSize;
static const int LENS_WORDS = (PIP_W * PIP_H > MAG_W * MAG_H) ? (PIP_W * PIP_H)
                                                             : (MAG_W * MAG_H);
static const uint16_t kLensKey = RGB565(255, 0, 255);  // transparency key
static uint16_t* lensBuf = nullptr;  // allocated at boot: .bss is the scarce resource
static const int PIP_X = SCR_W - PIP_W - 4, PIP_Y = 2;

static const char* const kRadioAxisNames[4] = {"AIL", "ELE", "RUD", "THR"};
static Photofield photofield;
static Renderer::PhotoFieldData photoData;
// Palette copied into RAM (at most 512 bytes): the baked photographs keep
// their palette in flash, and the per-pixel read is hot in Flush().
static uint16_t photoPalette[256];
// One panorama buffer serves every photo site: 512 x 256 bytes is the largest,
// and only the selected site's table lives in it (allocated once, on heap).
static uint8_t* photoBuf = nullptr;
static size_t photoBufBytes = 0;
// Debug F: draw the plain backdrop instead of the panorama, to measure its cost.
// Reset on a site change so it cannot outlive one measurement.
static bool photoOff = false;
static RadioSettings radio;
static RadioPage radioPage;
static int radioMapped[4] = {0, 0, 0, 0};  // live channel values for the page
// The DSM satellite bind wizard: owned here, driven every loop (or every 1 ms
// while the data line is watched), so the radio page never blocks on a bind.
static dsm_bind bindWiz;
static bool bindDirty = false;  // redraw once after a wizard state change
static ThermalField thermals;
static FlightScore score;

// Points the renderer's backdrop at the right panorama for a site: the flat
// field's procedural palette table, PicaSim's Mountains heightfield strip, or
// its MountainsDynamicSoaring photographic cubemap. The table is copied out of
// flash into RAM once per selection: a per-pixel flash read measured 29 ms of
// raster.
static void configure_photo(const TerrainStyle& st) {
  photoData.cell = nullptr;
  photoData.palette = nullptr;
  photoData.az = photoData.el = 0;
  photoData.elTop = photoData.elBottom = 0.0f;
  photoData.azOffset = st.photoAzOffset;
  if (st.photo == 0) {
    // No panorama on this site: give the memory back. One live panorama at most.
    free(photoBuf);
    photoBuf = nullptr;
    photoBufBytes = 0;
    return;
  }
  if (st.photo == 3) {
    // A baked photograph is sampled straight from flash: it is half a megabyte
    // at full panel resolution, far beyond the largest block the heap can give
    // (measured 110 KB), and a flash read costs only about half a millisecond a
    // frame more than a RAM copy. Free any RAM panorama from the previous site
    // so Mountains -> MtnPhoto -> Mountains leaves the heap flat.
    free(photoBuf);
    photoBuf = nullptr;
    photoBufBytes = 0;
    photoData.cell = &pica_ds_photo::kCells[0][0];
    photoData.palette = pica_ds_photo::kPalette;
    photoData.az = pica_ds_photo::kPanW;
    photoData.el = pica_ds_photo::kPanH;
    photoData.elTop = pica_ds_photo::kElTop;
    photoData.elBottom = pica_ds_photo::kElBottom;
    memcpy(photoPalette, photoData.palette, sizeof(photoPalette));
    photoData.palette = photoPalette;
    return;
  }
  if (st.photo == 4) {
    // Flatland's six /1 cubemap faces baked to 512x256, sampled from flash for
    // the same reason as MtnPhoto (and leaving the whole heap free).
    free(photoBuf);
    photoBuf = nullptr;
    photoBufBytes = 0;
    photoData.cell = &pica_flatland_photo::kCells[0][0];
    photoData.palette = pica_flatland_photo::kPalette;
    photoData.az = pica_flatland_photo::kPanW;
    photoData.el = pica_flatland_photo::kPanH;
    photoData.elTop = pica_flatland_photo::kElTop;
    photoData.elBottom = pica_flatland_photo::kElBottom;
    memcpy(photoPalette, photoData.palette, sizeof(photoPalette));
    photoData.palette = photoPalette;
    return;
  }
  if (st.photo == 2) {
    // Mountains panorama also lives in flash: with the v0.43 double band
    // buffer and DMA descriptors, copying 128 KB into RAM left Mountains at
    // ~139 KB free heap. Direct flash sampling keeps the same pixels and
    // matches the already-proven MtnPhoto path, freeing the whole panorama.
    free(photoBuf);
    photoBuf = nullptr;
    photoBufBytes = 0;
    photoData.cell = &pica_mountains::kCells[0][0];
    photoData.palette = pica_mountains::kPalette;
    photoData.az = pica_mountains::kPanW;
    photoData.el = pica_mountains::kPanH;
    photoData.elTop = pica_mountains::kElTop;
    photoData.elBottom = pica_mountains::kElBottom;
    memcpy(photoPalette, photoData.palette, sizeof(photoPalette));
    photoData.palette = photoPalette;
    return;
  }
  size_t need = 0;
  if (st.photo == 1) {
    need = (size_t)Photofield::kAz * Photofield::kEl;
  } else {
    need = (size_t)pica_mountains::kPanW * pica_mountains::kPanH;
  }
  if (!photoBuf || photoBufBytes < need) {
    free(photoBuf);
    photoBuf = (uint8_t*)malloc(need);
    photoBufBytes = photoBuf ? need : 0;
    Serial.printf("[photo] alloc %u bytes -> %p (heap %u, max block %u)\n", (unsigned)need,
                  (void*)photoBuf, ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  }
  if (!photoBuf) return;
  if (st.photo == 1) {
    photofield.Build(photoBuf);
    photoData.cell = photoBuf;
    photoData.palette = photofield.palette;
    photoData.az = Photofield::kAz;
    photoData.el = Photofield::kEl;
    photoData.elTop = Photofield::kElTop;
    photoData.elBottom = Photofield::kElBottom;
  } else if (st.photo == 2) {
    memcpy(photoBuf, &pica_mountains::kCells[0][0], need);
    photoData.cell = photoBuf;
    photoData.palette = pica_mountains::kPalette;
    photoData.az = pica_mountains::kPanW;
    photoData.el = pica_mountains::kPanH;
    photoData.elTop = pica_mountains::kElTop;
    photoData.elBottom = pica_mountains::kElBottom;
  } else {
    memcpy(photoBuf, &pica_mountains::kCells[0][0], need);
    photoData.cell = photoBuf;
    photoData.palette = pica_mountains::kPalette;
    photoData.az = pica_mountains::kPanW;
    photoData.el = pica_mountains::kPanH;
    photoData.elTop = pica_mountains::kElTop;
    photoData.elBottom = pica_mountains::kElBottom;
  }
  if (photoData.palette) {
    const size_t n = st.photo == 1 ? (size_t)Photofield::kPalette : (size_t)256;
    memcpy(photoPalette, photoData.palette, n * sizeof(uint16_t));
    photoData.palette = photoPalette;
  }
}

// Physics at 100 Hz: the glider model is stable there (quality_test Q1b flies
// every plane on every site for 20 s at this rate) and it halves the cost of
// the step loop, which was starving the frame: at 200 Hz the loop needed more
// steps than the 10-step cap allowed, so the whole simulation ran in slow
// motion on the panel.
static const float PHYS_DT = 1.0f / 100.0f;
static const float kChaseFov = 0.9f;  // ~51 degrees vertical, the tuned chase lens

//------------------------------------------------------------------------------
static void launch() {
  Vec3 site, uphill;
  terrain.LaunchSite(&site, &uphill);
  // Throw into the wind, exactly as PicaSim does everywhere:
  // Aeroplane::LaunchNormal takes the launch direction as -GetWindDirection(),
  // so the model starts with airspeed, not groundspeed. On a photofield this is
  // also what makes the launch read correctly - the scene's own wind bearing
  // (Panorama.xml) puts the throw out over the photographed valley.
  const Vec3 windDir = terrain.WindDirection();
  const Vec3 heading(-windDir.x, -windDir.y, 0);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(heading.y, heading.x));
  // A powered model on a flat site starts on the ground, stationary: the
  // runway takeoff. Everywhere else (ridge and photo slopes) it is thrown into
  // the air with the usual hand-launch speed.
  const bool groundStart = GroundStartFor(settings.plane, settings.scenery);
  Vec3 p;
  Mat3 launchRot = rot;
  float launchSpeed = PlaneInfo(settings.plane).launchSpeed;
  if (groundStart) {
    p = Vec3(site.x, site.y, terrain.Height(site.x, site.y) + 0.16f);
    launchSpeed = 0.0f;
    // Taildragger stance: a few degrees nose up, so the wing can carry the
    // model off as it accelerates instead of being pinned flat.
    const float a = 0.14f;
    launchRot = Mat3(Vec3(cosf(a), 0, sinf(a)), Vec3(0, 1, 0), Vec3(-sinf(a), 0, cosf(a)));
  } else {
    p = Vec3(site.x, site.y, site.z + terrain.Style().launchAgl);
  }
  glider.Relaunch(p, launchRot, launchSpeed);
  // The flight clock starts with the throw.
  score.Start();
  camera.pos = p - rot.RowX() * 6.0f + Vec3(0, 0, 2.0f);
  camera.forward = rot.RowX();
  camera.up = Vec3(0, 0, 1);
  camera.Update();
  chase.Reset(camera);

  // The pilot stands part-way down the upper forward slope for analytic sites,
  // or at the photograph's own camera point for a heightfield photo (PicaSim
  // pins its observer the same way). The glider still launches from the
  // steepest windward slope point above, so flight physics are unchanged.
  pilotEye = terrain.PilotStand();
  pilotYaw = atan2f(rot.RowX().y, rot.RowX().x);
  pilotPitch = 0.0f;
}

//------------------------------------------------------------------------------
static void init_world() {
  world.terrain = &terrain;
  world.turbulence = kTurbulenceLevels[settings.turbulence];
  // Wind direction: the scene's own bearing if it has one (PicaSim's
  // Panorama.xml), otherwise up the fall line at the launch point. Either way
  // the air climbs the face the glider launches over.
  world.wind = terrain.WindDirection() * kWindSpeeds[settings.wind];
  // Dynamic soaring needs a shear layer and a lee: both are site properties.
  const TerrainStyle& siteStyle = Terrain::StyleAt(settings.scenery);
  world.shearZ = siteStyle.dynamicSoaring ? siteStyle.height : 0.0f;
  world.shearSpan = siteStyle.dynamicSoaring ? 40.0f : 0.0f;
  world.leeSink = siteStyle.dynamicSoaring;
  // Thermals are a property of the site; they drift with the wind in the loop.
  thermals.Build(settings.scenery);
  world.thermals = &thermals;
  Serial.printf("[wind] %.2f %.2f 0 (%.0f m/s uphill, turb %.1f)\n", world.wind.x,
                world.wind.y, kWindSpeeds[settings.wind],
                kTurbulenceLevels[settings.turbulence]);
  for (int i = 0; i != thermals.count; ++i) {
    const Thermal& t = thermals.list[i];
    Serial.printf("[thermal] %d at %.0f %.0f r %.0f core %.1f top %.0f\n", i, t.x, t.y, t.radius,
                  t.core, t.top);
  }
}

//------------------------------------------------------------------------------
static void load_settings() {
  prefs.begin("picasim", false);
  settings.plane = prefs.getUChar("plane", settings.plane);
  settings.scenery = prefs.getUChar("scenery", settings.scenery);
  settings.wind = prefs.getUChar("wind", settings.wind);
  settings.turbulence = prefs.getUChar("turb", settings.turbulence);
  settings.expo = prefs.getUChar("expo", settings.expo);
  settings.view = prefs.getUChar("view", settings.view);
  // v0.45 combines the old ATTITUDE (pip) and MAG keys into one LENS setting.
  // Migrate once: both On -> Auto, MAG On -> MAG, PIP On -> PIP, else Off.
  if (prefs.isKey("lens")) {
    settings.lens = prefs.getUChar("lens", settings.lens);
  } else {
    const bool oldPipOn = prefs.getUChar("pip", 0) == 0;  // old 0 = On
    const bool oldMagOn = prefs.getUChar("mag", 0) == 0;
    if (oldPipOn && oldMagOn)
      settings.lens = kLensAuto;
    else if (oldMagOn)
      settings.lens = kLensMag;
    else if (oldPipOn)
      settings.lens = kLensPip;
    else
      settings.lens = kLensOff;
    Serial.printf("[menu] migrated lens %s from pip/mag\n",
                  kLensNames[ClampToRange(settings.lens, 0, kLensAuto)]);
  }
  settings.hud = prefs.getUChar("hud", settings.hud);
  settings.aa = prefs.getUChar("aa", settings.aa);
  score.best = (float)prefs.getUShort("best", 0);
  // Guard against a stale or hand-edited NVS blob.
  settings.plane = ClampToRange(settings.plane, 0, PlaneCount() - 1);
  settings.scenery = ClampToRange(settings.scenery, 0, Terrain::kStyleCount - 1);
  settings.wind = ClampToRange(settings.wind, 0, 4);
  settings.turbulence = ClampToRange(settings.turbulence, 0, 2);
  settings.expo = ClampToRange(settings.expo, 0, 2);
  settings.view = ClampToRange(settings.view, 0, 1);
  settings.lens = ClampToRange(settings.lens, 0, kLensAuto);
  settings.hud = ClampToRange(settings.hud, 0, 1);
  settings.aa = ClampToRange(settings.aa, 0, 1);
}

//------------------------------------------------------------------------------
static void save_settings() {
  prefs.putUChar("plane", (uint8_t)settings.plane);
  prefs.putUChar("scenery", (uint8_t)settings.scenery);
  prefs.putUChar("wind", (uint8_t)settings.wind);
  prefs.putUChar("turb", (uint8_t)settings.turbulence);
  prefs.putUChar("expo", (uint8_t)settings.expo);
  prefs.putUChar("view", (uint8_t)settings.view);
  prefs.putUChar("lens", (uint8_t)settings.lens);
  prefs.putUChar("hud", (uint8_t)settings.hud);
  prefs.putUChar("aa", (uint8_t)settings.aa);
  prefs.putUShort("best", (uint16_t)(score.best + 0.5f));
}

// Elevator inverted and aileron inverted by default: that is what this
// transmitter needed before the radio page existed, so the defaults leave the
// owner's flying unchanged until they edit it. Order defaults to TAER (the
// effective v0.36 behaviour for a TAER satellite transmitter); the owner can
// select AETR once in Radio Setup or with serial O.
RadioSettings radioDefaults() {
  RadioSettings r;
  r.inv[0] = 1;
  r.inv[1] = 1;
  return r;
}

static void save_radio();

static void load_radio() {
  prefs.begin("picasim", false);
  radio = radioDefaults();
  for (int i = 0; i != 4; ++i) {
    char k[8];
    snprintf(k, sizeof k, "i%d", i);
    radio.inv[i] = (uint8_t)(prefs.getUChar(k, radio.inv[i]) & 1);
    snprintf(k, sizeof k, "t%d", i);
    radio.trim[i] = (int16_t)ClampToRange((int)prefs.getShort(k, radio.trim[i]), -1024, 1024);
  }
  const bool hasOrder = prefs.isKey("rord");
  bool hasLegacy = false;
  for (int i = 0; i != 4; ++i) {
    char k[8];
    snprintf(k, sizeof k, "m%d", i);
    if (prefs.isKey(k)) hasLegacy = true;
  }
  if (hasOrder) {
    const uint8_t ord = (uint8_t)(prefs.getUChar("rord", radio.order) % kRadioOrderCount);
    RadioSetOrder(radio, ord);
    if (ord == kRadioOrderCustom) {
      for (int i = 0; i != 4; ++i) {
        char k[8];
        snprintf(k, sizeof k, "m%d", i);
        radio.ch[i] = (uint8_t)(prefs.getUChar(k, radio.ch[i]) & 3);
      }
    }
  } else if (hasLegacy) {
    // Pre-v0.38 stored m0..m3 as indices into the satellite decoder's old
    // pre-sorted array. Migrate once to physical channels, choose the matching
    // preset (or CUSTOM) and save the new key so the old mapping is not applied
    // twice on the next boot.
    static const uint8_t kOldDefault[4] = {0, 1, 3, 2};
    uint8_t legacy[4], raw[4], ord = kRadioOrderCustom;
    for (int i = 0; i != 4; ++i) {
      char k[8];
      snprintf(k, sizeof k, "m%d", i);
      legacy[i] = (uint8_t)(prefs.getUChar(k, kOldDefault[i]) & 3);
    }
    RadioMigrateLegacyChannels(legacy, &ord, raw);
    radio.order = ord;
    for (int i = 0; i != 4; ++i) radio.ch[i] = raw[i];
    save_radio();
    Serial.printf("[radio] migrated legacy mapping to %s (ch %u %u %u %u)\n",
                  RadioOrderName(radio.order), (unsigned)(radio.ch[0] + 1),
                  (unsigned)(radio.ch[1] + 1), (unsigned)(radio.ch[2] + 1),
                  (unsigned)(radio.ch[3] + 1));
  }
}

static void save_radio() {
  prefs.putUChar("rord", radio.order);
  for (int i = 0; i != 4; ++i) {
    char k[8];
    snprintf(k, sizeof k, "m%d", i);
    prefs.putUChar(k, radio.ch[i]);
    snprintf(k, sizeof k, "i%d", i);
    prefs.putUChar(k, radio.inv[i]);
    snprintf(k, sizeof k, "t%d", i);
    prefs.putShort(k, radio.trim[i]);
  }
}

//------------------------------------------------------------------------------
static void start_flight() {
  Vec3 site, uphill;
  terrain.LaunchSite(&site, &uphill);
  glider.Init(PlaneDef(settings.plane), Vec3(site.x, site.y, site.z + 30.0f), Mat3());
  // Yaw damper: the baked model is elevon-only (no rudder panel), so without
  // it a 6 m/s crosswind turns the glider instead of pushing it across the
  // slope, and the rudder stick does nothing.
  glider.SetYawDamper(1.0f);
  // Per-plane elevator throw: the ASW15 is a 9 kg sailplane and needed more
  // than the baked airframe gives (measured, see the content table).
  glider.SetElevatorScale(PlaneElevatorScale(settings.plane));
  launch();
}

//------------------------------------------------------------------------------
static void apply_settings(int action) {
  if (action == kMenuNone) return;
  uiDirty = true;
  // Anything that reaches here can set these, so clamp before indexing.
  settings.plane = ClampToRange(settings.plane, 0, PlaneCount() - 1);
  settings.scenery = ClampToRange(settings.scenery, 0, Terrain::kStyleCount - 1);
  settings.wind = ClampToRange(settings.wind, 0, 4);
  settings.turbulence = ClampToRange(settings.turbulence, 0, 2);
  settings.expo = ClampToRange(settings.expo, 0, 2);
  settings.view = ClampToRange(settings.view, 0, 1);
  settings.lens = ClampToRange(settings.lens, 0, kLensAuto);
  settings.hud = ClampToRange(settings.hud, 0, 1);
  settings.aa = ClampToRange(settings.aa, 0, 1);
  // FXAA is a renderer switch, not a scene rebuild: apply it immediately.
  renderer.SetFxaa(settings.aa == 1);
  // Photofield sites are flown from the pilot's eye only: the photograph was
  // taken from one point, so there is nothing sensible for a chase camera to
  // show. Selecting one forces pilot view, leaves it locked, and the view you
  // had comes back when you leave (PicaSim pins its observer the same way).
  static int viewBeforePhoto = -1;
  const bool pilotLocked = ViewLockedForScenery(settings.scenery);
  if (action & (kMenuScenery | kMenuReset)) {
    if (pilotLocked && viewBeforePhoto < 0) {
      viewBeforePhoto = settings.view;  // remembered before the lock forces pilot
    } else if (!pilotLocked && viewBeforePhoto >= 0) {
      settings.view = viewBeforePhoto;
      viewBeforePhoto = -1;
    }
  }
  if (pilotLocked) {
    // The VIEW row still mutates the setting before we see it, so it is put
    // back here rather than merely ignored: a locked site can never render
    // from a chase camera.
    settings.view = 1;
    action &= ~kMenuView;
  }
  // Main-menu RESET restores flight settings only. Radio setup (channel order,
  // invert, trim and bind protocol) is owned by the Radio Setup page and must
  // survive a RESET.
  if (action & kMenuRadio) {
    // The radio page owns the screen while it is up; close the drawer behind it.
    menu.Close();
    radioPage.Open();
    Serial.println("[radio] page open");
    return;
  }
  if (action & (kMenuScenery | kMenuReset)) {
    terrain.SetStyle(settings.scenery);
    configure_photo(Terrain::StyleAt(settings.scenery));
    photoOff = false;
  }
  if (action & (kMenuScenery | kMenuWind | kMenuTurbulence | kMenuReset)) init_world();
  if (action & (kMenuPlane | kMenuReset)) {
    start_flight();
  } else if (action & (kMenuScenery | kMenuWind | kMenuTurbulence)) {
    launch();
  } else if (action & kMenuView) {
    // The chase camera must not jump when its smoothing restarts; the pilot eye
    // is already fixed from the launch.
    chase.Reset(camera);
  }
  save_settings();
  Serial.printf("[menu] plane %s, view %s, lens %s, hud %s, aa %s, scene %s, wind %.0f, turb %.1f, expo %.2f\n",
                PlaneInfo(settings.plane).name, kViewNames[settings.view],
                kLensNames[ClampToRange(settings.lens, 0, kLensAuto)], kHudNames[settings.hud],
                kAaNames[settings.aa], Terrain::StyleAt(settings.scenery).name,
                kWindSpeeds[settings.wind], kTurbulenceLevels[settings.turbulence],
                kExpoLevels[settings.expo]);
}

//------------------------------------------------------------------------------
static void handle_start_action(int action) {
  if (action == kStartFly && startScreen.IsOpen()) {
    startScreen.Close();
    launch();
    flightHintUntil = millis() + 6000;
    lastTouchMs = millis();
    uiDirty = true;
    Serial.println("[start] FLY");
  } else if (action == kStartSetup && startScreen.IsOpen()) {
    menu.SetOpen(true);
    lastTouchMs = millis();
    uiDirty = true;
    Serial.println("[start] SETUP");
  } else if (action == kStartRadio && startScreen.IsOpen()) {
    radioPage.Open();
    lastTouchMs = millis();
    uiDirty = true;
    Serial.println("[start] RADIO");
  }
}

//------------------------------------------------------------------------------
static void touch_map(int rx, int ry, int* sx, int* sy) {
  const int x = (int)ClampToRange(rx, 200, 3900);
  const int y = (int)ClampToRange(ry, 200, 3900);
  *sx = (x - 200) * (SCR_W - 1) / 3700;
  *sy = (y - 200) * (SCR_H - 1) / 3700;
}

//------------------------------------------------------------------------------
// Everything one finger contact does, from both the real panel and the
// synthetic serial point used by the tools (S x y / X).

// Synthetic serial tap (S x y) and single-tap radio handling. Real panel
// touches use the Press/Move/Release sequence in read_input so a drag can
// scroll the menu and a setup tap only opens the menu on release.
static void touch_point(int sx, int sy, bool fresh, bool crashed) {
  (void)fresh;
  lastTouchMs = millis();
  uiDirty = true;
  if (radioPage.IsOpen()) {
    bool changed = false;
    radioPage.Touch(sx, sy, &radio, radioMapped, &changed);
    if (radioPage.TakeBindRequest()) {
      DsmBindBegin(&bindWiz, radioPage.BindPulses());
      bindDirty = true;
    }
    if (radioPage.TakeBindCancel()) {
      DsmBindAbort(&bindWiz);
      bindDirty = true;
    }
    if (changed) {
      save_radio();
      const int a = radioPage.Selected();
      Serial.printf("[radio] order %s, %s: ch %u, %s, trim %d\n", RadioOrderName(radio.order),
                    kRadioAxisNames[a], (unsigned)(radio.ch[a] + 1),
                    radio.inv[a] ? "inv" : "normal", (int)radio.trim[a]);
    }
    return;
  }
  if (menu.IsOpen()) {
    bool consumed = false;
    const int action = menu.Touch(sx, sy, &settings, &consumed);
    apply_settings(action);
    return;
  }
  if (startScreen.IsOpen()) {
    bool consumed = false;
    const int action = startScreen.Touch(sx, sy, &consumed);
    handle_start_action(action);
    return;
  }
  if (crashed) {
    launch();
    return;
  }
  if (Menu::InStickZone(sx, sy)) {
    // Virtual stick: centre (86, 168), full deflection at 64 px. Right is
    // positive aileron, up is positive elevator (the dot follows the finger).
    touchStick = TouchStickAxes(sx, sy, 86, 168, 64.0f);
    touchActive = true;
    if (!rcValid) {
      channels[0] = touchStick.ail;
      channels[1] = touchStick.ele;
    }
  } else {
    // A single tap outside the stick zone opens SETUP (no always-drawn button).
    menu.SetOpen(true);
    Serial.println("[menu] opened by setup tap");
  }
}

static bool heldStick = false;  // synthetic finger held down (serial tool)
static TouchAxes heldAxes = {0.0f, 0.0f};

//------------------------------------------------------------------------------
static void read_input(bool crashed) {
  // DSM2 satellite on GPIO 27 first, then S.Bus on GPIO 22, then touch.
  // While DSM frames are live the unused S.Bus UART is shut down: a floating
  // RX pin otherwise generates interrupts/bytes and costs ~2.5 ms a frame.
  DsmPoll(&dsm);
  static bool sbusOn = true;
  if (dsm.valid) {
    if (sbusOn) {
      SbusEnd();
      sbusOn = false;
      sbus.valid = false;
    }
  } else {
    if (!sbusOn) {
      SbusBegin();
      sbusOn = true;
    }
    SbusPoll(&sbus);
  }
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
    const float expo = kExpoLevels[settings.expo];
    // The radio page decides which channel feeds which axis, whether an axis is
    // inverted, and the centre trim. Defaults reproduce what worked on this
    // transmitter before the page existed (aileron and elevator inverted in the
    // radio), so nothing changes until the pilot edits it.
    int mapped[4];
    for (int i = 0; i != 4; ++i) mapped[i] = SbusMap(raw[i]);
    for (int i = 0; i != 4; ++i) radioMapped[i] = mapped[i];
    channels[0] = RadioAxis(radio, 0, mapped) / 1024.0f;                     // aileron
    channels[1] = StickElevator(RadioAxis(radio, 1, mapped) / 1024.0f);      // elevator
    channels[2] = RadioAxis(radio, 2, mapped) / 1024.0f;                     // rudder
    channels[3] = RadioAxis(radio, 3, mapped) / 1024.0f;                     // throttle
    // Expo: finer near centre, full throw at the ends.
    for (int i = 0; i != 4; ++i) channels[i] = StickExpo(channels[i], expo);
  }

  touchActive = heldStick;
  if (heldStick) {
    touchStick = heldAxes;
    if (!rcValid) {
      channels[0] = touchStick.ail;
      channels[1] = StickElevator(touchStick.ele);
    }
  }
  if (debugThrottle >= 0.0f) channels[3] = debugThrottle * 2.0f - 1.0f;
  const bool down = touch.touched();
  static bool wasDown = false;
  static bool setupTapPending = false, setupTapMoved = false, stickOwned = false;
  static int setupTapX = 0, setupTapY = 0;
  static int lastSx = 0, lastSy = 0;

  if (!down) {
    if (wasDown) {
      lastTouchMs = millis();
      uiDirty = true;
      if (radioPage.IsOpen()) {
        // Radio page taps are handled on press; release does nothing.
      } else if (menu.IsOpen()) {
        bool consumed = false;
        const int action = menu.Release(&settings, &consumed);
        apply_settings(action);
      } else if (startScreen.IsOpen()) {
        bool consumed = false;
        const int action = startScreen.Release(lastSx, lastSy, &consumed);
        handle_start_action(action);
      } else if (setupTapPending && !setupTapMoved && !crashed) {
        menu.SetOpen(true);
        Serial.println("[menu] opened by setup tap");
      }
    }
    wasDown = false;
    setupTapPending = setupTapMoved = stickOwned = false;
    return;
  }

  const TS_Point p = touch.getPoint();
  int sx, sy;
  touch_map(p.x, p.y, &sx, &sy);
  lastSx = sx;
  lastSy = sy;
  uiDirty = true;
  if (!wasDown) {
    // Finger down.
    lastTouchMs = millis();
    setupTapPending = setupTapMoved = stickOwned = false;
    if (radioPage.IsOpen()) {
      touch_point(sx, sy, true, crashed);
    } else if (menu.IsOpen()) {
      bool consumed = false;
      menu.Press(sx, sy, &settings, &consumed);
    } else if (startScreen.IsOpen()) {
      bool consumed = false;
      startScreen.Press(sx, sy, &consumed);
    } else if (crashed) {
      launch();
    } else if (Menu::InStickZone(sx, sy)) {
      stickOwned = true;
      touchStick = TouchStickAxes(sx, sy, 86, 168, 64.0f);
      touchActive = true;
      if (!rcValid) {
        channels[0] = touchStick.ail;
        channels[1] = touchStick.ele;
      }
    } else {
      setupTapPending = true;
      setupTapX = sx;
      setupTapY = sy;
    }
  } else {
    // Finger drag/continue.
    lastTouchMs = millis();
    if (radioPage.IsOpen()) {
      // Only taps act on the radio page.
    } else if (menu.IsOpen()) {
      bool consumed = false;
      menu.Move(sx, sy, &consumed);
    } else if (startScreen.IsOpen()) {
      bool consumed = false;
      startScreen.Move(sx, sy, &consumed);
    } else if (stickOwned) {
      touchStick = TouchStickAxes(sx, sy, 86, 168, 64.0f);
      touchActive = true;
      if (!rcValid) {
        channels[0] = touchStick.ail;
        channels[1] = touchStick.ele;
      }
    } else if (setupTapPending) {
      if (!Menu::TapOpensSetup(setupTapX, setupTapY, sx, sy)) setupTapMoved = true;
    }
  }
  wasDown = true;
}

//------------------------------------------------------------------------------
static void update_camera(float dt) {
  const Vec3 target = glider.Body().pos;
  if (settings.view == 1) {
    // PicaSim's ground view: a fixed 1.65 m eye, a lens that blends from 70 deg
    // toward "just covers the model", and an aim lowered by a fraction of the
    // model's height so the horizon stays in the frame (see src/cameras.h).
    GroundView gv;
    PilotAim aim =
        AimPilotCamera(pilotEye, target, GliderRadius(glider), gv, pilotYaw);
    if (terrain.Style().photoHeightfield) {
      // A photograph is only correct at the lens it was taken with. PicaSim
      // draws the panorama as a skybox at the camera's own field of view, so
      // the ground view keeps that lens here instead of zooming in on the
      // model: auto-zoom magnifies a blurry 1024-pixel strip and makes the
      // picture sweep about three times too fast for the aeroplane's movement,
      // which is exactly what reads as "the photo does not follow the model".
      aim.fovY = kChaseFov;
    }

    // PicaSim smooths the camera target with mGroundViewLag (0.1 s).
    const float k = LagBlend(gv.lag);
    pilotYaw += ChaseCam::AngleDelta(atan2f(aim.forward.y, aim.forward.x), pilotYaw) *
                (1.0f - expf(-dt / k));
    pilotPitch += (aim.pitch - pilotPitch) * (1.0f - expf(-dt / k));

    camera.pos = pilotEye;
    camera.forward = ForwardFromYawPitch(pilotYaw, pilotPitch);
    camera.up = Vec3(0, 0, 1);
    camera.fovY = aim.fovY;
    camera.Update();
    return;
  }
  // Chase distance follows the airframe size, so a small slope soarer is not a
  // speck and a 5 m scale sailplane does not fill the frame.
  const float radius = GliderRadius(glider);
  chase.dist = 3.2f + 2.2f * radius;
  chase.height = 0.55f * chase.dist;
  chase.Update(target, glider.Body().vel, glider.Body().rot.RowX(), dt, &camera);
  camera.fovY = kChaseFov;
}

//------------------------------------------------------------------------------
// Renders the attitude window from the pilot eye: model only, flat background,
// no ground and no horizon. Uses the frame's own renderer before the main
// geometry is collected, so no second copy of its arrays is needed.
static void render_pip(Renderer& r) {
  if (!lensBuf) return;
  Camera pc;
  pc.pos = pilotEye;
  const float gliderSpan = 2.0f * GliderRadius(glider) * 0.9f;  // ~wing span
  float yaw, pitch;
  AimAngles(pilotEye, glider.Body().pos, pilotYaw, &yaw, &pitch);
  const float dist = (glider.Body().pos - pilotEye).Length();
  pc.forward = ForwardFromYawPitch(yaw, pitch);
  pc.up = Vec3(0, 0, 1);
  // Strong zoom: the model fills about half the little window at any range.
  pc.fovY = ZoomViewFovForSpan(gliderSpan, dist, (float)PIP_W / (float)PIP_H);
  pc.Update();

  r.BeginOffscreen(pc, PIP_W, PIP_H);
  // Magenta is the transparency key: the blit skips it so the main scene shows
  // through the window. No aeroplane colour comes close to it.
  r.SetSky(kLensKey, kLensKey);
  r.ClearGroundBackdrop();
  const PlaneStyle& plane = PlaneInfo(settings.plane);
  DrawGlider(r, glider, PlaneMesh(settings.plane), plane.wing, plane.fuselage);
  r.FlushTo(lensBuf);
}

//------------------------------------------------------------------------------
// Centre magnifier: the same kind of offscreen model-only view as the attitude
// window, zoomed so the distant glider fills the little centre lens.
static void render_mag(Renderer& r) {
  if (!lensBuf) return;
  Camera pc;
  pc.pos = pilotEye;
  float yaw, pitch;
  AimAngles(pilotEye, glider.Body().pos, pilotYaw, &yaw, &pitch);
  const float dist = (glider.Body().pos - pilotEye).Length();
  const float gliderSpan = 2.0f * GliderRadius(glider) * 0.9f;
  pc.forward = ForwardFromYawPitch(yaw, pitch);
  pc.up = Vec3(0, 0, 1);
  pc.fovY = ZoomViewFovForSpan(gliderSpan, dist, (float)MAG_W / (float)MAG_H);
  pc.Update();
  r.BeginOffscreen(pc, MAG_W, MAG_H);
  r.SetSky(kLensKey, kLensKey);
  r.ClearGroundBackdrop();
  const PlaneStyle& plane = PlaneInfo(settings.plane);
  DrawGlider(r, glider, PlaneMesh(settings.plane), plane.wing, plane.fuselage);
  r.FlushTo(lensBuf);
}

//------------------------------------------------------------------------------
static void blit_pip(Renderer& r) {
  if (!lensBuf) return;
  // Border first (a frame, not a backing), then the keyed blit over the scene.
  r.FillRect(PIP_X - 1, PIP_Y - 1, PIP_W + 2, 1, RGB565(205, 215, 225));
  r.FillRect(PIP_X - 1, PIP_Y + PIP_H, PIP_W + 2, 1, RGB565(205, 215, 225));
  r.FillRect(PIP_X - 1, PIP_Y - 1, 1, PIP_H + 2, RGB565(205, 215, 225));
  r.FillRect(PIP_X + PIP_W, PIP_Y - 1, 1, PIP_H + 2, RGB565(205, 215, 225));
  r.Image(PIP_X, PIP_Y, PIP_W, PIP_H, lensBuf, kLensKey, true);
}

//------------------------------------------------------------------------------
// The touch-stick ring is an input cue, not HUD data: it stays visible while
// the HUD toggle is Off (and is drawn under the menu panel if that is open).
static void queue_touch_ring(Renderer& r) {
  if (!touchActive) return;
  r.Ring(86, 168, 40, TFT_DARKGREY);
  r.Ring(86, 168, 6, TFT_DARKGREY);
  r.Dot(86 + (int)(touchStick.ail * 40), 168 - (int)(touchStick.ele * 40), 6, TFT_WHITE);
}

//------------------------------------------------------------------------------
// Paints solid full-screen colours straight through TFT_eSPI. If these look
// clean on the panel, the display path is fine and any artifacts come from the
// renderer; if not, the panel/SPI setup is the problem. Serial command: T.
static void display_self_test() {
  if (display) display->Wait();
  const uint16_t cols[] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_WHITE, TFT_BLACK};
  for (int i = 0; i != 5; ++i) {
    tft.fillScreen(cols[i]);
    delay(400);
  }
}

//------------------------------------------------------------------------------
// Paints colour bars through the SAME band push the game uses (unlike T, which
// goes through fillScreen). If the game looks garbled but these bars are clean,
// the fault is upstream of the push; if the bars are also broken, the push or
// the panel wiring is at fault. Serial command: Y.
static void fill_bar_band(uint16_t* buf, const uint16_t* bars) {
  for (int row = 0; row != BAND_HEIGHT; ++row) {
    uint16_t* dst = buf + row * SCR_W;
    for (int x = 0; x != SCR_W; ++x) {
      // Eight equal bars, plus a one-pixel white line at the left edge so a
      // horizontal shift is obvious too.
      dst[x] = (x < 2) ? RGB565(255, 255, 255) : bars[x * 8 / SCR_W];
    }
  }
}

static uint32_t bar_readback_hash() {
  delay(5);  // let the ST7789 finish latching the last band before reading GRAM
  (void)tft.readPixel(SCR_W / 2, SCR_H / 2);  // discard the first ST7789 read transaction
  uint32_t h = 2166136261u;
  for (int band = 0; band != NUM_BANDS; ++band) {
    const int y = band * BAND_HEIGHT + BAND_HEIGHT / 2;
    for (int bar = 0; bar != 8; ++bar) {
      const int x = bar * (SCR_W / 8) + (SCR_W / 16);
      h = (h ^ tft.readPixel(x, y)) * 16777619u;
    }
  }
  return h;
}

static void push_bars_frame(uint16_t* buf, const uint16_t* bars) {
  if (!display) return;
  display->Wait();
  for (int band = NUM_BANDS - 1; band >= 0; --band) {
    fill_bar_band(buf, bars);
    // The test reuses one buffer, so wait after each band even with DMA overlap.
    display->PushBand(band * BAND_HEIGHT, BAND_HEIGHT, buf);
    display->Wait();
  }
}

static void band_self_test() {
  static uint16_t buf[SCR_W * BAND_HEIGHT];
  const uint16_t bars[8] = {RGB565(255, 0, 0),   RGB565(0, 255, 0),  RGB565(0, 0, 255),
                            RGB565(255, 255, 255), RGB565(255, 255, 0), RGB565(0, 255, 255),
                            RGB565(255, 0, 255), RGB565(40, 40, 40)};
  if (!display) return;
  const bool dma = display->DmaActive();
  push_bars_frame(buf, bars);
  const uint32_t first = bar_readback_hash();
  if (dma) {
    display->SetDma(false);
    push_bars_frame(buf, bars);
    const uint32_t block = bar_readback_hash();
    display->SetDma(true);
    push_bars_frame(buf, bars);  // leave the bars on screen via the active path
    const uint32_t again = bar_readback_hash();
    const bool match = first == block && again == block;
    Serial.printf("[disp] band self-test bars pushed (%s)\n",
                  match ? "dma==blocking panel readback" : "READBACK MISMATCH");
    Serial.printf("[disp] bar readback hash dma %08x block %08x dma2 %08x\n",
                  (unsigned)first, (unsigned)block, (unsigned)again);
  } else {
    Serial.printf("[disp] band self-test bars pushed (blocking readback %08x)\n",
                  (unsigned)first);
  }
}

//------------------------------------------------------------------------------
// Panel push verification: drives one known 15-band frame through the same
// BandDisplay PushBand/Wait path the game uses (DMA overlap or blocking) and
// reads sample pixels back from the ST7789 (TFT_MISO on GPIO 12). This proves
// the rendered buffer actually reached the glass in the right byte order, not
// just the serial frame-dump copy.
static uint16_t push_check_colour(int x) {
  const int bar = (x * 8) / SCR_W;
  switch (bar) {
    case 0: return RGB565(255, 0, 0);
    case 1: return RGB565(0, 255, 0);
    case 2: return RGB565(0, 0, 255);
    case 3: return RGB565(255, 255, 255);
    case 4: return RGB565(255, 255, 0);
    case 5: return RGB565(0, 255, 255);
    case 6: return RGB565(255, 0, 255);
    default: return RGB565(160, 160, 160);
  }
}

static void push_readback_check() {
  if (display) display->Wait();
  uint16_t* bufs[2] = {(uint16_t*)malloc(sizeof(uint16_t) * SCR_W * BAND_HEIGHT),
                       (uint16_t*)malloc(sizeof(uint16_t) * SCR_W * BAND_HEIGHT)};
  if (!bufs[0] || !bufs[1]) {
    free(bufs[0]);
    free(bufs[1]);
    Serial.println("[disp] push check: no memory");
    return;
  }
  int slot = 0;
  for (int band = NUM_BANDS - 1; band >= 0; --band) {
    uint16_t* buf = bufs[slot];
    slot ^= 1;
    const int y0 = band * BAND_HEIGHT;
    for (int row = 0; row != BAND_HEIGHT; ++row) {
      uint16_t* dst = buf + row * SCR_W;
      const int y = y0 + row;
      for (int x = 0; x != SCR_W; ++x) {
        uint16_t c = push_check_colour(x);
        // Vary the lower two bits per row band so a stale/duplicated band
        // cannot pass the sample check.
        if (((x >> 3) + (y >> 4)) & 1) c = ScaleColour(c, 0.75f);
        dst[x] = c;
      }
    }
    if (display) display->PushBand(y0, BAND_HEIGHT, buf);
  }
  if (display) display->Wait();
  delay(5);
  (void)tft.readPixel(SCR_W / 2, SCR_H / 2);  // discard the first ST7789 read transaction
  // TFT_eSPI's generic readPixel reads 3 RGB bytes; the ST7789 returns its
  // 16-bit GRAM in a shifted form, so compare this raw hash between DMA and
  // blocking mode (and across repeats) instead of against RGB565 directly.
  uint32_t rawHash = 2166136261u;
  for (int band = 0; band != NUM_BANDS; ++band) {
    const int y = band * BAND_HEIGHT + BAND_HEIGHT / 2;
    for (int bar = 0; bar != 8; ++bar) {
      const int x = bar * (SCR_W / 8) + (SCR_W / 16);
      rawHash = (rawHash ^ tft.readPixel(x, y)) * 16777619u;
    }
  }
  Serial.printf("[disp] push check raw-hash %08x (%s)\n", (unsigned)rawHash,
                display && display->DmaActive() ? "dma-overlap" : "blocking");
  free(bufs[0]);
  free(bufs[1]);
}

//------------------------------------------------------------------------------
static const char* ResetReasonName(int r) {
  switch (r) {
    case 1: return "power-on";
    case 3: return "software";
    case 4: return "PANIC";
    case 5: return "interrupt watchdog";
    case 6: return "task watchdog";
    case 7: return "watchdog";
    case 8: return "brownout";
    case 9: return "sdio";
    case 12: return "deep sleep";
    default: return "unknown";
  }
}

//------------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.printf("=== %s %s ===\n", PICASIM_PRODUCT, PICASIM_VERSION);
  Serial.printf("chip=%s cores=%d cpu=%u MHz flash=%u MB heap=%u\n", ESP.getChipModel(),
                ESP.getChipCores(), getCpuFrequencyMhz(), ESP.getFlashChipSize() / (1024 * 1024),
                ESP.getFreeHeap());
  // Why did the last run end? A panic or watchdog here is the difference
  // between a firmware fault and the glider hitting the hill.
  const int rr = (int)esp_reset_reason();
  Serial.printf("[boot] last reset %d (%s), stack free %u B\n", rr, ResetReasonName(rr),
                (unsigned)uxTaskGetStackHighWaterMark(NULL));

  tft.init();
  tft.setRotation(1);
  tft.invertDisplay(false);
  // TFT_eSPI swaps the bytes of pushed pixels itself (the v0.18 behaviour that
  // was confirmed on this panel). v0.43's DMA overlap keeps that proven byte
  // order: initDMA() must be called (v0.19 forgot it), and the display class
  // holds CS low with startWrite() across the asynchronous transfer.
  tft.setSwapBytes(true);
#ifdef PICASIM_PUSH_OVERLAP
  const bool dmaOk = tft.initDMA();
  Serial.printf("[disp] initDMA %s\n", dmaOk ? "ok" : "unavailable");
#else
  Serial.println("[disp] push overlap not compiled");
#endif

  touchSpi.begin(TOUCH_SPI_SCLK, TOUCH_SPI_MISO, TOUCH_SPI_MOSI, TOUCH_SPI_CS);
  touch.begin(touchSpi);
  touch.setRotation(1);

  SbusBegin();
  DsmBegin(PPM_RX_PIN);
  DsmBindReset(&bindWiz);

  lensBuf = (uint16_t*)malloc(sizeof(uint16_t) * LENS_WORDS);
  Serial.printf("[mem] lens buffer %s (%u bytes, shared PIP/MAG), heap %u\n",
                lensBuf ? "ok" : "FAILED", (unsigned)(sizeof(uint16_t) * LENS_WORDS),
                ESP.getFreeHeap());
  display = CreateTftBandDisplay(tft);
  Serial.printf("[disp] push %s\n", display->DmaActive() ? "dma-overlap" : "blocking");
  load_settings();
  load_radio();
  renderer.SetFxaa(settings.aa == 1);
  terrain.SetStyle(settings.scenery);
  // A photofield is flown from the pilot's eye, including across a reboot.
  if (ViewLockedForScenery(settings.scenery)) settings.view = 1;
  configure_photo(Terrain::StyleAt(settings.scenery));
  init_world();

  camera.fovY = kChaseFov;
  camera.nearZ = 0.3f;
  camera.farZ = 500.0f;
  start_flight();
  startScreen.Open();
  uiDirty = true;
  Serial.println("[start] screen open");

  Serial.printf("[sim] %s %.3f kg, %d panels, scene %s %.0f m, heap %u\n",
                PlaneDef(settings.plane).name, PlaneDef(settings.plane).mass,
                PlaneDef(settings.plane).numPanels, Terrain::StyleAt(settings.scenery).name,
                Terrain::StyleAt(settings.scenery).height, ESP.getFreeHeap());
  Serial.printf("[score] best %u s loaded from NVS\n", (unsigned)score.best);
}

//------------------------------------------------------------------------------
void loop() {
  // Serial commands: D = dump one frame, R = relaunch, T = display self test,
  // W = wireframe, G = per-cell checker debug, M = menu, P = next plane,
  // 1/2/3 = scenery, A = radio page, B/C = start/cancel a DSM satellite bind.
  static bool wireDebug = false;
  static bool checkerDebug = false;
  while (Serial.available() > 0) {
    const int c = Serial.read();
    uiDirty = true;
    if (c == 'D') {
      RequestFrameDump();
      uiDirty = true;
    }
    if (c == 'R') launch();
    if (c == 'T') display_self_test();
    if (c == 'Y') band_self_test();
    if (c == 'W') wireDebug = !wireDebug;
    if (c == 'G') checkerDebug = !checkerDebug;
    if (c == 'F') {
      photoOff = !photoOff;  // debug: backdrop without the panorama
      Serial.printf("[photo] backdrop %s\n", photoOff ? "off" : "on");
    }
    if (c == 'M') {
      menu.Toggle();
      lastTouchMs = millis();
    }
    if (c == 'V') {
      settings.view = (settings.view + 1) % 2;
      apply_settings(kMenuView);
    }
    if (c == 'Z') {  // cycle the Pilot-view lens: Off / PIP / MAG / Auto
      settings.lens = (settings.lens + 1) % (kLensAuto + 1);
      apply_settings(kMenuLens);
    }
    if (c == 'J') {  // FXAA on/off (instant, no relaunch)
      settings.aa = (settings.aa + 1) % 2;
      apply_settings(kMenuAa);
    }
    if (c == 'S') {
      // Synthetic finger: S <x> <y> in screen pixels, same path as a tap.
      const int sx = Serial.parseInt();
      const int sy = Serial.parseInt();
      if (sx >= 0 && sx < SCR_W && sy >= 0 && sy < SCR_H) {
        const bool wasMenu = menu.IsOpen();
        const bool wasRadio = radioPage.IsOpen();
        const bool wasStart = startScreen.IsOpen();
        touch_point(sx, sy, true, glider.Crashed());
        // Only start a synthetic drag when the tap was not eaten by a panel.
        if (!wasMenu && !wasRadio && !wasStart && !menu.IsOpen() && !radioPage.IsOpen() &&
            !startScreen.IsOpen() && !glider.Crashed()) {
          heldStick = true;
          heldAxes = touchStick;
        }
        Serial.printf("[touch] %d %d -> ail %.2f ele %.2f held %d\n", sx, sy, touchStick.ail,
                      touchStick.ele, (int)heldStick);
      }
    }
    if (c == 'A') {  // axes / radio page, like StickTime's serial 'a'
      menu.Close();
      radioPage.Open();
      lastTouchMs = millis();
    }
    if (c == 'B') {  // start a bind: the same wizard as the Radio Setup BIND row
      menu.Close();
      radioPage.Open();
      if (!DsmBindActive(&bindWiz)) {
        DsmBindBegin(&bindWiz, radioPage.BindPulses());
        bindDirty = true;
      }
      lastTouchMs = millis();
    }
    if (c == 'C') {  // cancel a running bind
      if (DsmBindActive(&bindWiz)) DsmBindAbort(&bindWiz);
      bindDirty = true;
      lastTouchMs = millis();
    }
    if (c == 'E') {
      radio.inv[1] ^= 1;  // quick flip of the elevator direction
      save_radio();
      apply_settings(kMenuNone);
      Serial.printf("[radio] ELE %s\n", radio.inv[1] ? "inverted" : "normal");
    }
    if (c == 'O') {
      RadioSetOrder(radio, (uint8_t)((radio.order + 1) % kRadioOrderCount));
      save_radio();
      Serial.printf("[radio] order %s, ch %u %u %u %u\n", RadioOrderName(radio.order),
                    (unsigned)(radio.ch[0] + 1), (unsigned)(radio.ch[1] + 1),
                    (unsigned)(radio.ch[2] + 1), (unsigned)(radio.ch[3] + 1));
    }
    if (c == 'Q') {
      Serial.printf("[radio] order %s, ch %u %u %u %u, inv %u %u %u %u, trim %d %d %d\n",
                    RadioOrderName(radio.order), (unsigned)(radio.ch[0] + 1),
                    (unsigned)(radio.ch[1] + 1), (unsigned)(radio.ch[2] + 1),
                    (unsigned)(radio.ch[3] + 1), (unsigned)radio.inv[0], (unsigned)radio.inv[1],
                    (unsigned)radio.inv[2], (unsigned)radio.inv[3], (int)radio.trim[0],
                    (int)radio.trim[1], (int)radio.trim[2]);
    }
    if (c == '[' && menu.IsOpen()) {
      menu.ScrollBy(-1);
      Serial.printf("[menu] scroll %d\n", menu.Scroll());
    }
    if (c == ']' && menu.IsOpen()) {
      menu.ScrollBy(1);
      Serial.printf("[menu] scroll %d\n", menu.Scroll());
    }
    if (c == 'H') push_readback_check();
    if (c == 'I') {  // 200-frame static identity soak (start screen open)
      if (startScreen.IsOpen()) {
        soakFrames = 200;
        uiDirty = true;
        StartFrameIdentityCheck(200);
        Serial.println("[soak] 200 identical frames started");
      } else {
        Serial.println("[soak] needs start screen");
      }
    }
    if (c == 'K' && display) {  // runtime push-path toggle for A/B checks
      const bool next = !display->DmaActive();
      display->SetDma(next);
      Serial.printf("[disp] push %s\n", display->DmaActive() ? "dma-overlap" : "blocking");
    }
    if (c == 'X') {
      heldStick = false;
      Serial.printf("[touch] released\n");
    }
    if (c == 'T') {
      const int pct = Serial.parseInt();
      if (pct >= 0 && pct <= 100) {
        debugThrottle = (float)pct / 100.0f;
        Serial.printf("[input] throttle override %d%%\n", pct);
      } else if (pct < 0) {
        debugThrottle = -1.0f;
        Serial.println("[input] throttle radio");
      }
    }
    if (c == 'P') {
      settings.plane = (settings.plane + 1) % PlaneCount();
      apply_settings(kMenuPlane);
    }
    if (c >= '1' && c <= '7') {
      settings.scenery = c - '1';
      apply_settings(kMenuScenery);
    }
  }

  // The radio page shows the live wizard state, so it points at it every loop
  // (before read_input, which can hit the panel through touch_point).
  radioPage.SetBind(&bindWiz);

  static uint32_t lastUs = micros();
  static float fps = 0, fpsAccum = 0;
  static uint32_t fpsFrames = 0;
  static float vario = 0;
  static uint32_t buildUs = 0, flushUs = 0, timedFrames = 0;
  static uint32_t rasterUs = 0, pushUs = 0, pipUs = 0, inputUs = 0, loopUs = 0;
  static uint32_t physUs = 0, physSteps = 0;
  static PhysicsStepper stepper;

  const uint32_t nowUs = micros();
  const float realDt = (nowUs - lastUs) * 1e-6f;
  lastUs = nowUs;
  // Camera/visual smoothing uses the frame time (capped); flight physics takes
  // fixed 100 Hz steps from the full wall time via PhysicsStepper.
  const float frameDt = ClampToRange(realDt, 0.0f, PhysicsStepper::kMaxFrameDt);

  const uint32_t tIn0 = micros();
  read_input(glider.Crashed());
  glider.SetControls(channels);
  inputUs += micros() - tIn0;

  // Bind wizard: poll the satellite's data line every 1 ms while it waits for
  // the power cycle.  A render costs about 40 ms and would push the pulse group
  // out of the satellite's bind window, so the last frame stays on screen until
  // the state changes (the panel is static in that phase).
  if (DsmBindActive(&bindWiz)) {
    if (DsmBindService(&bindWiz, &dsm)) bindDirty = bindWiz.state != DSM_BIND_SETTLE;
    if (DsmBindWatchingLine(&bindWiz) && !bindDirty && !FrameDumpPending()) {
      delay(1);
      return;
    }
  }

  // The menu pauses the flight: nothing crashes while a setting is being
  // changed, which matters on a small resistive panel. It closes itself when
  // the finger stops, so the game can never look frozen.
  if ((menu.IsOpen() || radioPage.IsOpen()) && !DsmBindActive(&bindWiz) &&
      Menu::IdleExpired(millis(), lastTouchMs)) {
    menu.Close();
    radioPage.Close();
    uiDirty = true;
    Serial.println("[menu] closed after idle");
  }
  // The start screen pauses the flight and is only redrawn on input (or for a
  // serial frame dump); between inputs the panel keeps its last frame. The
  // identity soak forces a fixed number of otherwise-identical static frames.
  if (startScreen.IsOpen() && soakFrames > 0) uiDirty = true;
  const bool needRender = !startScreen.IsOpen() || uiDirty || FrameDumpPending() || bindDirty ||
                          DsmBindActive(&bindWiz);
  if (!needRender) {
    lastUs = micros();
    delay(5);
    return;
  }
  if (!menu.IsOpen() && !radioPage.IsOpen() && !startScreen.IsOpen()) {
    const int steps = stepper.Advance(realDt, PHYS_DT);
    const uint32_t tPhys0 = micros();
    for (int i = 0; i != steps; ++i) glider.Update(PHYS_DT, world);
    physUs += micros() - tPhys0;
    physSteps += (uint32_t)steps;
    const float simDt = (float)steps * PHYS_DT;

    vario = vario * 0.95f + glider.Body().vel.z * 0.05f;
    update_camera(frameDt);
    // The air moves with the wind, and the flight clock runs while flying.
    thermals.Update(simDt, world.wind);
    score.Update(simDt);
    if (glider.Crashed() && score.running) {
      const bool beat = score.Stop();
      save_settings();
      Serial.printf("[score] flight %.0f s, best %.0f s%s\n", score.current, score.best,
                    beat ? " NEW BEST" : "");
    }
    // A glider that lands has ended its flight: relaunch after a short pause
    // (no crash banner). A powered model stays on the ground so the pilot can
    // throttle up and take off again.
    static uint32_t landedSince = 0;
    const bool landed = !glider.Crashed() && glider.OnGround() && glider.Speed() < 1.0f &&
                        PlaneDef(settings.plane).engine.maxTorque == 0.0f;
    if (landed) {
      if (landedSince == 0) landedSince = millis();
      if (millis() - landedSince > 2000) {
        landedSince = 0;
        launch();
      }
    } else {
      landedSince = 0;
    }
  }

  loopUs += (uint32_t)(realDt * 1e6f);
  fpsAccum += realDt;
  fpsFrames++;
  if (fpsAccum > 0.5f) {
    fps = fpsFrames / fpsAccum;
    fpsAccum = 0;
    fpsFrames = 0;
  }

  const TerrainStyle& style = terrain.Style();
  const uint32_t tBuild = micros();
  // One Pilot-view lens is active at most: LENS selects Off/PIP/MAG/Auto, and
  // Auto swaps PIP for MAG while the model is below the small-model threshold.
  // The active lens renders every frame into the one shared buffer. Nothing is
  // rendered or shown while a panel/start screen is up or after a crash.
  const bool lensAllowed = settings.view == 1 && lensBuf != nullptr && !startScreen.IsOpen() &&
                           !glider.Crashed() && !menu.IsOpen() && !radioPage.IsOpen();
  int lensDisplay = kLensDisplayNone;
  static LensLatch lensLatch;
  if (!lensAllowed) lensLatch.active = false;
  if (lensAllowed) {
    const float focal = (SCR_H * 0.5f) / tanf(ClampToRange(camera.fovY, 0.05f, 3.0f) * 0.5f);
    const float dist = (glider.Body().pos - pilotEye).Length();
    const float spanPx = dist > 0.1f ? focal * GliderSpan(glider) / dist : 1e9f;
    const bool modelSmall = lensLatch.Update(spanPx);
    lensDisplay = LensDisplayFor(settings.lens, modelSmall);
  }
  const uint32_t tPip0 = micros();
  if (lensDisplay == kLensDisplayPip)
    render_pip(renderer);
  else if (lensDisplay == kLensDisplayMag)
    render_mag(renderer);
  pipUs += micros() - tPip0;
  renderer.Begin(camera, display);
  renderer.SetSky(style.skyTop, style.skyHorizon);
  renderer.SetGroundBackdrop(style.photo ? style.valley : style.haze);
  renderer.SetWireframe(wireDebug);
  terrain.Render(renderer, camera, style.haze, checkerDebug);
  DrawGliderShadow(renderer, glider, terrain);
  const PlaneStyle& plane = PlaneInfo(settings.plane);
  DrawGlider(renderer, glider, PlaneMesh(settings.plane), plane.wing, plane.fuselage);
  // Start screen (paused preview + buttons) or the flight HUD. HUD Off hides
  // the flight HUD layer; the attitude window, touch ring and crash message
  // have their own independent flags.
  if (startScreen.IsOpen()) {
    startScreen.Draw(renderer, settings, score.best);
  } else {
    const Vec3 gpos = glider.Body().pos;
    HudData hd;
    hd.speed = glider.Speed();
    hd.agl = gpos.z - terrain.Height(gpos.x, gpos.y);
    hd.vario = vario;
    hd.fps = fps;
    hd.lift = world.thermals ? world.thermals->Lift(gpos, hd.agl) : 0.0f;
    hd.timeSec = score.current;
    hd.bestSec = score.best;
    hd.beatsBest = score.BeatsBest();
    hd.inputName = inputName;
    hd.rcValid = rcValid;
    hd.wind = world.wind;
    hd.camForward = camera.forward;
#ifdef PICASIM_RELEASE
    const bool devBuild = false;
#else
    const bool devBuild = true;
#endif
    const uint32_t hudFlags =
        HudVisibleFlags(settings.hud == 0, devBuild, touchActive, glider.Crashed(),
                        lensDisplay == kLensDisplayPip, hd.lift);
    DrawHud(renderer, hd, hudFlags);
    if (hudFlags & kHudStickRing) queue_touch_ring(renderer);
    if (hudFlags & kHudPip) blit_pip(renderer);
    if (lensDisplay == kLensDisplayMag) DrawMagnifier(renderer, lensBuf, kLensKey);
    if (!menu.IsOpen() && !radioPage.IsOpen() && (int32_t)(flightHintUntil - millis()) > 0)
      DrawBootHint(renderer);
  }
  menu.Draw(renderer, settings, score.best);
  radioPage.Draw(renderer, radio, radioMapped, rcValid);

  bool showCrash = glider.Crashed() && !menu.IsOpen() && !radioPage.IsOpen() &&
                   !startScreen.IsOpen();
  if (showCrash) {
    // With no one at the screen (or a TX in hand) keep the demo flying.
    static uint32_t crashedSince = 0;
    if (crashedSince == 0) crashedSince = millis();
    if (millis() - crashedSince > 2000) {
      crashedSince = 0;
      launch();
      showCrash = false;
    } else {
      char msg[48], t[8], b[8];
      FormatDuration(t, sizeof t, score.current);
      FormatDuration(b, sizeof b, score.best);
      const bool record = score.current >= score.best - 0.01f && score.current > 0.0f;
      snprintf(msg, sizeof msg, record ? "CRASHED %s  BEST %s" : "CRASHED %s  best %s", t, b);
      DrawCrashBanner(renderer, msg, record);
    }
  }
  // The backdrop is selected here, after the attitude window: that pass runs on
  // this same renderer and clears its panorama for the flat offscreen target.
  if (style.photo && !photoOff) {
    renderer.SetSkyline(nullptr, 0);
    renderer.SetPhotofield(&photoData);
  } else if (style.photo) {
    // Debug F: the same backdrop with no image, so the difference is exactly the
    // panorama fill (the analytic skyline is not a like-for-like baseline).
    renderer.SetPhotofield(nullptr);
    renderer.SetSkyline(nullptr, 0);
  } else {
    renderer.SetPhotofield(nullptr);
    renderer.SetSkyline(terrain.Skyline(), Terrain::kSkylineN);
  }
  const uint32_t tFlush = micros();
  renderer.Flush();
  bindDirty = false;
  uiDirty = false;
  if (soakFrames > 0) --soakFrames;
  const uint32_t tEnd = micros();
  buildUs += tFlush - tBuild;
  flushUs += tEnd - tFlush;
  rasterUs += renderer.RasterUs();
  pushUs += renderer.PushUs();
  ++timedFrames;

#ifdef PICASIM_RELEASE
  // nothing
#else
  static uint32_t lastLog = 0;
  if (millis() - lastLog > 1000) {
    lastLog = millis();
    Serial.printf("[sim] pos %.1f %.1f %.1f speed %.1f heap %u stack %u fps %.0f | %s frames %u resync %u hi %d ch %u %u %u %u | tris %d cl %d drop %d verts %d | air %+.1f eng %.0f %.1f N | build %.1f flush %.1f (raster %.1f push %.1f pip %.1f phys %.2f) in %.1f loop %.1f ms | z %u/%u\n",
                  glider.Body().pos.x, glider.Body().pos.y, glider.Body().pos.z, glider.Speed(),
                  ESP.getFreeHeap(), (unsigned)uxTaskGetStackHighWaterMark(NULL), fps,
                  inputName,
                  (unsigned)dsm.frames,
                  (unsigned)dsm.resync, (int)dsm.hi_res, dsm.ch[0], dsm.ch[1], dsm.ch[2],
                  dsm.ch[3], renderer.NumTriangles(), renderer.ClippedTriangles(),
                  renderer.DroppedTriangles(), renderer.NumVertices(),
                  glider.Body().pos.z - terrain.Height(glider.Body().pos.x, glider.Body().pos.y) > 0.0f
                      ? (world.thermals ? world.thermals->Lift(glider.Body().pos,
                          glider.Body().pos.z - terrain.Height(glider.Body().pos.x, glider.Body().pos.y)) : 0.0f)
                      : 0.0f,
                  glider.EngineRpm(), glider.EngineThrust(),
                  timedFrames ? buildUs / 1000.0f / timedFrames : 0.0f,
                  timedFrames ? flushUs / 1000.0f / timedFrames : 0.0f,
                  timedFrames ? rasterUs / 1000.0f / timedFrames : 0.0f,
                  timedFrames ? pushUs / 1000.0f / timedFrames : 0.0f,
                  timedFrames ? pipUs / 1000.0f / timedFrames : 0.0f,
                  physSteps ? (float)physUs / 1000.0f / (float)physSteps : 0.0f,
                  timedFrames ? inputUs / 1000.0f / timedFrames : 0.0f,
                  timedFrames ? loopUs / 1000.0f / timedFrames : 0.0f,
                  (unsigned)renderer.RasterPassed(), (unsigned)renderer.RasterRejected());
    buildUs = flushUs = rasterUs = pushUs = pipUs = inputUs = loopUs = 0;
    physUs = physSteps = 0;
    timedFrames = 0;
  }
#endif
}
