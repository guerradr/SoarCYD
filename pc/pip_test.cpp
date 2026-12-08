// Attitude window (PIP) checks: the window is rendered from the pilot eye with
// no ground, no horizon and a flat background, and the model's silhouette
// really does rotate with roll and stay framed near and far.
//   P1 levelled model is drawn and the background is provably flat
//   P2 a 40 degree bank rotates the silhouette by about 40 degrees
//   P3 the model is still drawn at 8 m and at 250 m
#include <math.h>
#include <stdio.h>

#include "../src/cameras.h"
#include "../src/content.h"
#include "../src/render/glider_view.h"
#include "../src/render/renderer.h"
#include "../src/sim/flight.h"

static int gFail = 0;

static const int PW = 80, PH = 48;
static const uint16_t WING = 0xF81F;      // RGB565(255,0,255)
static const uint16_t FUSE = 0x07E0;      // RGB565(0,255,0)
static const uint16_t BG = 0x0841;        // RGB565(14,18,26)

struct Shot {
  int modelPixels;
  int bgColours;    // distinct non-model colours: 1 means a flat background
  double angle;     // principal axis of the model silhouette, radians
  double cx, cy;    // centroid
  int minX, maxX, minY, maxY;
};

static Shot Render(double bank, double pitch, float distance, float elevation) {
  static uint16_t buf[PW * PH];
  Renderer r;
  Glider g;
  const Vec3 eye(0, 0, 1.7f);
  const Vec3 target = eye + Vec3(cosf(elevation) * distance, 0.0f, sinf(elevation) * distance);
  g.Init(PlaneDef(0), target, Mat3());

  Camera pc;
  pc.pos = eye;
  float yaw, p;
  AimAngles(eye, target, 0.0f, &yaw, &p);
  pc.forward = ForwardFromYawPitch(yaw, p);
  pc.up = Vec3(0, 0, 1);
  pc.fovY = ZoomFov(1.5f, 0.55f, distance, 0.0087f, 0.80f);
  pc.Update();

  // Orient the model: bank about its own nose axis, then pitch about its span.
  Mat3 rot;
  if (bank != 0.0 || pitch != 0.0) {
    // Init with a rotation so DrawGlider picks up the attitude.
    const Mat3 roll = Mat3::AxisAngle(Vec3(1, 0, 0), (float)bank);
    const Mat3 pitchM = Mat3::AxisAngle(Vec3(0, 0, 1), (float)pitch);
    rot = roll * pitchM;
  }
  g.Init(PlaneDef(0), target, rot);

  r.BeginOffscreen(pc, PW, PH);
  r.SetSky(BG, BG);
  r.ClearGroundBackdrop();
  DrawGlider(r, g, WING, FUSE);
  r.FlushTo(buf);

  Shot s;
  s.modelPixels = 0;
  s.minX = PW; s.maxX = -1; s.minY = PH; s.maxY = -1;
  double sx = 0, sy = 0;
  int bgHist[8] = {0};
  int bgCount = 0;
  for (int y = 0; y != PH; ++y) {
    for (int x = 0; x != PW; ++x) {
      const uint16_t c = buf[y * PW + x];
      if (c == WING || c == FUSE) {
        ++s.modelPixels;
        sx += x; sy += y;
        if (x < s.minX) s.minX = x;
        if (x > s.maxX) s.maxX = x;
        if (y < s.minY) s.minY = y;
        if (y > s.maxY) s.maxY = y;
      } else {
        if (bgCount < 8) bgHist[bgCount] = c;
        ++bgCount;
        bool seen = false;
        for (int i = 0; i < bgCount - 1 && i < 8; ++i)
          if (bgHist[i] == c) seen = true;
        (void)seen;
      }
    }
  }
  // Distinct background colours, by brute force over the buffer.
  s.bgColours = 0;
  uint16_t seen[16];
  for (int y = 0; y != PH; ++y) {
    for (int x = 0; x != PW; ++x) {
      const uint16_t c = buf[y * PW + x];
      if (c == WING || c == FUSE) continue;
      bool found = false;
      for (int i = 0; i != s.bgColours; ++i)
        if (seen[i] == c) found = true;
      if (!found && s.bgColours < 16) seen[s.bgColours++] = c;
    }
  }
  if (s.modelPixels > 0) {
    s.cx = sx / s.modelPixels;
    s.cy = sy / s.modelPixels;
    double cxx = 0, cyy = 0, cxy = 0;
    for (int y = 0; y != PH; ++y) {
      for (int x = 0; x != PW; ++x) {
        const uint16_t c = buf[y * PW + x];
        if (c != WING && c != FUSE) continue;
        const double dx = x - s.cx, dy = y - s.cy;
        cxx += dx * dx;
        cyy += dy * dy;
        cxy += dx * dy;
      }
    }
    s.angle = 0.5 * atan2(2 * cxy, cxx - cyy);
  } else {
    s.cx = s.cy = s.angle = 0;
  }
  return s;
}

int main() {
  char buf[200];

  // P1: levelled, near: model drawn, background flat.
  const Shot level = Render(0.0, 0.0, 30.0f, 0.25f);
  const bool p1 = level.modelPixels > 20 && level.bgColours == 1;
  snprintf(buf, sizeof buf, "%d model px, %d background colour(s)", level.modelPixels,
           level.bgColours);
  printf("P1 model drawn on a flat background: %s  %s\n", p1 ? "PASS" : "FAIL", buf);
  if (!p1) ++gFail;

  // P2: a 40 degree bank rotates the silhouette.
  const Shot banked = Render(0.70, 0.0, 30.0f, 0.25f);
  const double dAngle = banked.angle - level.angle;
  const double dDeg = dAngle * 57.2957795;
  const bool p2 = fabs(fabs(dDeg) - 40.0) < 18.0 && banked.modelPixels > 20;
  snprintf(buf, sizeof buf, "level %.1f deg -> banked %.1f deg, delta %.1f deg", level.angle * 57.3,
           banked.angle * 57.3, dDeg);
  printf("P2 silhouette follows roll: %s  %s\n", p2 ? "PASS" : "FAIL", buf);
  if (!p2) ++gFail;

  // P3: still drawn close in and far out (the zoom keeps it visible).
  const Shot nearShot = Render(0.0, 0.0, 8.0f, 0.30f);
  const Shot farShot = Render(0.0, 0.0, 250.0f, 0.12f);
  const bool p3 = nearShot.modelPixels > 20 && farShot.modelPixels > 12 &&
                  nearShot.bgColours == 1 && farShot.bgColours == 1;
  snprintf(buf, sizeof buf, "8 m: %d px, 250 m: %d px", nearShot.modelPixels,
           farShot.modelPixels);
  printf("P3 model framed from 8 m to 250 m: %s  %s\n", p3 ? "PASS" : "FAIL", buf);
  if (!p3) ++gFail;

  printf(gFail == 0 ? "OK: attitude window checks passed\n" : "FAILED %d check(s)\n", gFail);
  return gFail == 0 ? 0 : 1;
}
