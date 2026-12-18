// Thermals: drifting columns of rising air with a ring of sink around them.
//
// Ridge lift only exists at the slope, so without this the sky is dead air.
// Each thermal is a vertical column with a Gaussian core, a gentler annulus of
// descending air around it (air has to come down somewhere to feed the core),
// and a vertical profile measured above ground level: nothing at the surface,
// full strength a few metres up, fading out near the top.
//
// Positions come from a fixed table per site, so the field is deterministic and
// testable; the columns drift with the wind and wrap around a box so there is
// always something to find downwind.
#ifndef PICASIM_THERMALS_H
#define PICASIM_THERMALS_H

#include <math.h>

#include "math3d.h"

struct Thermal {
  float x, y;    // centre on the ground plane, metres
  float radius;  // metres, the Gaussian sigma of the core
  float core;    // m/s of lift at the centre
  float top;     // metres above ground where the column dies
  float sink;    // m/s of descent in the ring around it
};

struct ThermalField {
  static const int kMax = 4;
  Thermal list[kMax];
  int count = 0;
  float fadeIn = 15.0f;  // AGL where the column reaches full strength

  static constexpr float kSinkRingOffset = 2.2f;  // ring at this many radii
  static constexpr float kSinkRingWidth = 1.1f;   // ...with this sigma
  static constexpr float kFadeInAgl = 15.0f;      // full strength above this
  static constexpr float kDrift = 0.55f;          // fraction of the wind speed
  static constexpr float kWrapX = 420.0f;         // drift box, metres

  // Builds the site's columns. `scene` picks the table; 0 = meadow, 1 = alpine,
  // 2 = coast. Called on launch and on a scenery change.
  void Build(int scene) {
    // Downwind of each ridge, spread along it, so leaving the slope is a real
    // choice rather than a mistake.
    static const float kPos[7][kMax][2] = {
        {{120.0f, -70.0f}, {185.0f, 45.0f}, {245.0f, 150.0f}, {95.0f, 210.0f}},
        {{110.0f, -110.0f}, {175.0f, -10.0f}, {230.0f, 120.0f}, {150.0f, 250.0f}},
        {{130.0f, -90.0f}, {200.0f, 30.0f}, {265.0f, 160.0f}, {105.0f, 240.0f}},
        // The flat field: thermals are the only lift, so they sit close to the
        // launch point and spread around it.
        {{60.0f, -50.0f}, {90.0f, 40.0f}, {-70.0f, 60.0f}, {30.0f, 120.0f}},
        // The dynamic-soaring mountain has no thermals: its lift is the ridge
        // and the shear, and a thermal here would only muddle a DS lap.
        {{0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}},
        // The photofield is PicaSim's dynamic-soaring panorama: its lift is the
        // ridge and the shear, exactly as on the 3D DS site, so no thermals.
        {{0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}},
        // Flatland is a thermal photo site on a flat plateau; columns sit
        // around its camera launch point in world coordinates (-80, -240).
        // The first is right at the launch, because the camera-height launch is
        // only 1.8 m above the ground.
        {{-75.0f, -240.0f}, {-30.0f, -220.0f}, {-130.0f, -180.0f}, {-10.0f, -150.0f}},
    };
    static const float kRadius[7] = {46.0f, 38.0f, 56.0f, 42.0f, 40.0f, 44.0f, 52.0f};
    // Cores are deliberately gentler than the air can be. Measured sweep
    // (pc/thermal_sweep.cpp): a hands-off model entering anything above about
    // 2.5 m/s balloons, stalls and crashes within 2.5 s, and with the slope's
    // lift around it too it is worse. Wide and soft is both realistic for a big
    // thermal and something a player can actually fly into.
    static const float kCore[7] = {2.4f, 2.8f, 2.0f, 2.6f, 0.0f, 0.0f, 2.4f};
    static const float kTop[7] = {320.0f, 420.0f, 260.0f, 380.0f, 1.0f, 1.0f, 380.0f};
    static const int kCount[7] = {kMax, kMax, kMax, kMax, 0, 0, kMax};
    static const float kFade[7] = {15.0f, 15.0f, 15.0f, 15.0f, 15.0f, 15.0f, 4.0f};
    const int s = scene < 0 ? 0 : (scene > 6 ? 6 : scene);
    count = kCount[s];
    fadeIn = kFade[s];
    for (int i = 0; i != kMax; ++i) {
      Thermal& t = list[i];
      t.x = kPos[s][i][0];
      t.y = kPos[s][i][1];
      // Vary the columns so the field does not look like a row of clones.
      t.radius = kRadius[s] * (1.0f + 0.22f * ((i & 1) ? 1.0f : -1.0f));
      t.core = kCore[s] * (1.0f + 0.15f * ((i == 2) ? -1.0f : 1.0f));
      t.top = kTop[s] * (1.0f - 0.12f * (float)i);
      t.sink = 0.75f;
    }
  }

  // Thermals travel with the air. Called once per frame with the elapsed time.
  void Update(float dt, const Vec3& wind) {
    if (dt <= 0.0f) return;
    const float dx = wind.x * kDrift * dt;
    const float dy = wind.y * kDrift * dt;
    for (int i = 0; i != count; ++i) {
      Thermal& t = list[i];
      t.x += dx;
      t.y += dy;
      // Wrap downwind so a long flight still has air to find. The box is much
      // wider than the ridge, so nothing pops into view near the launch.
      if (t.x > kWrapX) t.x -= 2.0f * kWrapX;
      if (t.x < -kWrapX) t.x += 2.0f * kWrapX;
      if (t.y > kWrapX) t.y -= 2.0f * kWrapX;
      if (t.y < -kWrapX) t.y += 2.0f * kWrapX;
    }
  }

  // Vertical air velocity at a point, `agl` metres above the ground below it.
  float Lift(const Vec3& pos, float agl) const {
    if (agl <= 0.0f || count == 0) return 0.0f;
    float total = 0.0f;
    for (int i = 0; i != count; ++i) {
      const Thermal& t = list[i];
      const float dx = pos.x - t.x, dy = pos.y - t.y;
      const float r2 = dx * dx + dy * dy;
      const float reach = t.radius * 4.0f;
      if (r2 > reach * reach) continue;  // outside everything: dead air
      const float r = sqrtf(r2);

      // Core: Gaussian in radius.
      const float core = expf(-r2 / (t.radius * t.radius));
      // Ring: descending air around the core, so the column is fed.
      const float rr = (r - kSinkRingOffset * t.radius) / (kSinkRingWidth * t.radius);
      const float ring = expf(-rr * rr);

      // Vertical profile in AGL: nothing at the surface, full strength above
      // the fade-in, tapering to zero at the top of the column.
      float vert = 1.0f;
      if (fadeIn > 0.0f && agl < fadeIn) vert = agl / fadeIn;
      const float topFade = 0.35f * t.top;
      if (agl > t.top - topFade) {
        const float k = (agl - (t.top - topFade)) / topFade;
        if (k >= 1.0f) continue;
        vert *= 1.0f - k;
      }
      total += t.core * core * vert - t.sink * ring * vert;
    }
    return total;
  }
};

#endif
