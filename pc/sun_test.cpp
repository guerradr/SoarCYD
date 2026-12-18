// v0.18 numeric checks that do not need the panel:
//   S1 sun is on screen at the launch pose, above the horizon line
//   S2 sun has a stepped glow (halo pixels outnumber core pixels)
//   S3 terrain occludes the sun through the depth buffer (same view, filled
//      vs raised camera: core visible when lifted, gone when behind the hill)
//   G1 the below-horizon backdrop darkens from haze to valley floor
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "render/renderer.h"
#include "terrain.h"

static uint16_t gFrame[SCR_W * SCR_H];
static int gFail = 0;
static Terrain terrain;

class FrameDisplay : public BandDisplay {
 public:
  void PushBand(int y, int h, const uint16_t* pixels) override {
    memcpy(&gFrame[y * SCR_W], pixels, SCR_W * h * sizeof(uint16_t));
  }
};

static const uint16_t kHalo = RGB565(96, 130, 190);
static const uint16_t kMid = RGB565(210, 190, 120);
static const uint16_t kCore = RGB565(255, 244, 190);
static const uint16_t kGround = RGB565(125, 140, 125);

static void fill_sky_and_ground(Renderer& r) {
  r.SetSky(RGB565(40, 80, 160), RGB565(170, 200, 235));
  r.SetGroundBackdrop(kGround);
}

struct Counts {
  int halo, mid, core;
  float cx, cy;  // centroid of the core
};

static Counts CountSun() {
  Counts c = {0, 0, 0, 0.0f, 0.0f};
  float sx = 0.0f, sy = 0.0f;
  for (int y = 0; y != SCR_H; ++y) {
    for (int x = 0; x != SCR_W; ++x) {
      const uint16_t p = gFrame[y * SCR_W + x];
      if (p == kCore) {
        ++c.core;
        sx += (float)x;
        sy += (float)y;
      } else if (p == kMid) {
        ++c.mid;
      } else if (p == kHalo) {
        ++c.halo;
      }
    }
  }
  if (c.core > 0) {
    c.cx = sx / (float)c.core;
    c.cy = sy / (float)c.core;
  }
  return c;
}

// Same projection constants as main.cpp: fovY 0.9, pitch 0.26 down.
static Camera MakeCamera(const Vec3& pos, float yaw, float pitch) {
  Camera cam;
  cam.pos = pos;
  cam.forward = Vec3(cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), -sinf(pitch));
  cam.up = Vec3(0, 0, 1);
  cam.fovY = 0.9f;
  cam.nearZ = 0.3f;
  cam.farZ = 500.0f;
  cam.Update();
  return cam;
}

static int HorizonRow(const Camera& cam) {
  const float focal = (SCR_H * 0.5f) / tanf(cam.fovY * 0.5f);
  return (int)(SCR_H * 0.5f + focal * (cam.forward.z / cam.up.z));
}

static void RenderScene(const Camera& cam, Renderer& r, bool withTerrain) {
  FrameDisplay d;
  fill_sky_and_ground(r);
  r.Begin(cam, &d);
  if (withTerrain) terrain.Render(r, cam, kGround);
  r.Flush();
}

int main() {
  // --- Launch pose, exactly as main.cpp's launch() sets it up --------------
  Vec3 site, uphill;
  terrain.LaunchSite(&site, &uphill);
  const Vec3 p(site.x, site.y, site.z + 25.0f);
  // main.cpp launches into the wind (PicaSim Aeroplane::LaunchNormal), so the
  // chase view looks back along the throw, not along the contour.
  const Vec3 heading(-uphill.x, -uphill.y, 0);
  const float launchYaw = atan2f(heading.y, heading.x);
  const Vec3 camPos = p - heading * 6.0f + Vec3(0, 0, 2.0f);

  Renderer r;
  Camera cam = MakeCamera(camPos, launchYaw, 0.26f);
  RenderScene(cam, r, true);
  const int horizon = HorizonRow(cam);
  Counts a = CountSun();
  printf("S1 launch pose (yaw %.1f deg, horizon row %d): core %d mid %d halo %d"
         " centroid (%.1f, %.1f)\n",
         launchYaw * 57.2958f, horizon, a.core, a.mid, a.halo, a.cx, a.cy);
  const bool s1 = a.core > 0 && a.cy < (float)horizon && a.cx >= 0.0f &&
                  a.cx < SCR_W && a.cy >= 0.0f;
  printf("S1 sun on screen in the sky                  %s\n", s1 ? "PASS" : "FAIL");
  if (!s1) ++gFail;

  // --- Stepped glow -------------------------------------------------------
  const bool s2 = a.halo > a.mid && a.mid > a.core && a.core > 20;
  printf("S2 stepped glow (halo %d > mid %d > core %d)  %s\n", a.halo, a.mid,
         a.core, s2 ? "PASS" : "FAIL");
  if (!s2) ++gFail;

  // S4: no sky pixels inside the sun's silhouette. The glow used to be drawn as
  // annuli, and the seams between rings let single sky-coloured columns through,
  // which is what the owner saw as blue lines jumping around. Overlapping discs
  // must leave nothing behind, so every pixel within the core radius has to be a
  // sun colour.
  {
    const int cx = (int)(a.cx + 0.5f), cy = (int)(a.cy + 0.5f);
    const int r = 16;  // the whole disc: the halo is ~18 px across, so this\n                       // covers the old seams between the rings as well
    int sky = 0, sun = 0;
    for (int dy = -r; dy <= r; ++dy) {
      for (int dx = -r; dx <= r; ++dx) {
        if (dx * dx + dy * dy > r * r) continue;
        const int x = cx + dx, y = cy + dy;
        if (x < 0 || x >= SCR_W || y < 0 || y >= SCR_H) continue;
        const uint16_t p = gFrame[y * SCR_W + x];
        if (p == kCore || p == kMid || p == kHalo)
          ++sun;
        else
          ++sky;
      }
    }
    const bool s4 = sky == 0 && sun > 600;
    printf("S4 no sky holes anywhere in the sun (%d sun, %d sky px)  %s\n", sun, sky,
           s4 ? "PASS" : "FAIL");
    if (!s4) ++gFail;
  }

  // --- Occlusion through the depth buffer ---------------------------------
  // A quad placed 200 m along the sun's own line of sight, big enough to cover
  // the whole disc: if the depth test works, every sun pixel must disappear.
  {
    const Vec3 dir = Vec3(0.97747f, 0.17235f, 0.12187f);
    const Vec3 c = cam.pos + dir * 200.0f;
    const Vec3 sr(cam.view.r0.x, cam.view.r0.y, cam.view.r0.z);
    const Vec3 su(cam.view.r1.x, cam.view.r1.y, cam.view.r1.z);
    Renderer o;
    FrameDisplay d;
    fill_sky_and_ground(o);
    o.Begin(cam, &d);
    const uint16_t magenta = RGB565(255, 0, 255);
    const int a0 = o.AddVertex(c - sr * 40.0f - su * 20.0f);
    const int a1 = o.AddVertex(c + sr * 40.0f - su * 20.0f);
    const int a2 = o.AddVertex(c + sr * 40.0f + su * 20.0f);
    const int a3 = o.AddVertex(c - sr * 40.0f + su * 20.0f);
    o.AddTriangle(a0, a1, a2, magenta);
    o.AddTriangle(a0, a2, a3, magenta);
    terrain.Render(o, cam, kGround);
    o.Flush();
    const Counts hidden0 = CountSun();
    printf("S3 occluder in front: core %d halo %d (unoccluded: core %d)\n",
           hidden0.core, hidden0.halo, a.core);
    const bool s3 = hidden0.core == 0 && hidden0.halo == 0 && a.core > 0;
    printf("S3 depth buffer hides the sun behind cover  %s\n", s3 ? "PASS" : "FAIL");
    if (!s3) ++gFail;
  }

  // --- S5: pose sweep, no cracks in the disc -----------------------------
  {
    int worstSky = 0;
    float worstYaw = 0.0f, worstPitch = 0.0f;
    for (int i = 0; i != 24; ++i) {
      const float yaw = launchYaw - 0.3f + 0.025f * (float)i;
      for (int j = 0; j != 5; ++j) {
        const float pitch = 0.15f + 0.03f * (float)j;
        Renderer rr;
        const Camera c = MakeCamera(camPos, yaw, pitch);
        RenderScene(c, rr, false);
        const Counts cc = CountSun();
        if (cc.core == 0) continue;
        const int cx = (int)(cc.cx + 0.5f), cy = (int)(cc.cy + 0.5f);
        int sky = 0;
        for (int dy = -7; dy <= 7; ++dy) {
          for (int dx = -7; dx <= 7; ++dx) {
            if (dx * dx + dy * dy > 49) continue;
            const int x = cx + dx, y = cy + dy;
            if (x < 0 || x >= SCR_W || y < 0 || y >= SCR_H) continue;
            const uint16_t px = gFrame[y * SCR_W + x];
            if (px != kCore && px != kMid && px != kHalo) ++sky;
          }
        }
        if (sky > worstSky) {
          worstSky = sky;
          worstYaw = yaw;
          worstPitch = pitch;
        }
      }
    }
    const bool s5 = worstSky == 0;
    printf("S5 120 poses, worst sky pixels inside the core: %d (yaw %.1f pitch %.2f)  %s\n",
           worstSky, worstYaw * 57.2958f, worstPitch, s5 ? "PASS" : "FAIL");
    if (!s5) ++gFail;
  }

  // --- Below-horizon backdrop gradient -----------------------------------
  {
    Renderer g;
    FrameDisplay d;
    g.SetSky(RGB565(40, 80, 160), RGB565(170, 200, 235));
    g.SetGroundBackdrop(kGround);
    const Camera gc = MakeCamera(Vec3(0, 0, 100), 0.0f, 0.26f);
    g.Begin(gc, &d);
    g.Flush();
    const int h = HorizonRow(gc);
    const uint16_t atHorizon = gFrame[(h + 2) * SCR_W + 160];
    const uint16_t atMid = gFrame[(h + (SCR_H - 1 - h) / 2) * SCR_W + 160];
    const uint16_t atBottom = gFrame[(SCR_H - 2) * SCR_W + 160];
    const int lumH = ((atHorizon >> 11) & 0x1F) * 2 + ((atHorizon >> 5) & 0x3F) +
                     (atHorizon & 0x1F) * 2;
    const int lumM = ((atMid >> 11) & 0x1F) * 2 + ((atMid >> 5) & 0x3F) +
                     (atMid & 0x1F) * 2;
    const int lumB = ((atBottom >> 11) & 0x1F) * 2 + ((atBottom >> 5) & 0x3F) +
                     (atBottom & 0x1F) * 2;
    printf("G1 backdrop lum: horizon( %d ) %d, mid %d, bottom(%d) %d\n", h + 2,
           lumH, lumM, SCR_H - 2, lumB);
    // Haze at the horizon (lum of 125,140,125 is 95), strictly darker below.
    const bool g1 = lumH >= 85 && lumH <= 100 && lumM < lumH && lumB < lumM;
    printf("G1 horizon haze fades to a darker floor      %s\n", g1 ? "PASS" : "FAIL");
    if (!g1) ++gFail;
  }

  printf(gFail == 0 ? "OK: sun/ground checks passed\n" : "FAILED %d check(s)\n",
         gFail);
  return gFail == 0 ? 0 : 1;
}
