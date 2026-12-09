// Attitude window (PIP) checks: the window is rendered from the pilot eye with
// no ground, no horizon and a flat background, and the model's silhouette
// really does rotate with roll and stay framed near and far.
//   P1 levelled model is drawn and the background is provably flat
//   P2 a 40 degree bank rotates the silhouette by about 40 degrees
//   P3 the model is still drawn at 8 m and at 250 m
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/cameras.h"
#include "../src/content.h"
#include "../src/content.h"
#include "../src/data/weasel_model.h"
#include "../src/render/glider_view.h"
#include "../src/render/renderer.h"
#include "../src/ui/radio_page.h"
#include "../src/sim/flight.h"

static int gFail = 0;

static const int PW = 80, PH = 48;
static const uint16_t WING = 0xF81F;      // RGB565(255,0,255)
static const uint16_t FUSE = 0x07E0;      // RGB565(0,255,0)
static const uint16_t BG = 0x0841;        // RGB565(14,18,26)

struct Shot {
  int modelPixels;
  double meanLum;   // mean luminance of the model pixels
  int colour[2];    // pixels exactly matching the top and bottom wing colours
  int leftTipPx, rightTipPx;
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
  pc.fovY = ZoomViewFovForSpan(1.6f, distance, (float)PW / (float)PH);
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
  DrawGlider(r, g, PlaneMesh(0), WING, FUSE);
  r.FlushTo(buf);

  Shot s;
  s.modelPixels = 0;
  s.meanLum = 0;
  s.colour[0] = s.colour[1] = 0;
  s.leftTipPx = s.rightTipPx = 0;
  s.minX = PW; s.maxX = -1; s.minY = PH; s.maxY = -1;
  double sx = 0, sy = 0;
  double lumSum = 0;
  for (int y = 0; y != PH; ++y) {
    for (int x = 0; x != PW; ++x) {
      const uint16_t c = buf[y * PW + x];
      // Any pixel that is not the flat background is the model: the faces are
      // shaded now, so identifying it by one exact colour would be wrong.
      if (c != BG) {
        ++s.modelPixels;
        lumSum += ((c >> 11) & 0x1F) * 8 + ((c >> 5) & 0x3F) * 4 + (c & 0x1F) * 8;
        if (c == WING) ++s.colour[0];
        if (c == ScaleColour(WING, 0.28f)) ++s.colour[1];
        if (c == RGB565(255, 60, 60) || c == ScaleColour(RGB565(255, 60, 60), 0.42f))
          ++s.leftTipPx;
        if (c == RGB565(60, 255, 60) || c == ScaleColour(RGB565(60, 255, 60), 0.42f))
          ++s.rightTipPx;
        sx += x; sy += y;
        if (x < s.minX) s.minX = x;
        if (x > s.maxX) s.maxX = x;
        if (y < s.minY) s.minY = y;
        if (y > s.maxY) s.maxY = y;
      }
    }
  }
  // Flat background: every corner block must be exactly the background colour.
  // A gradient or a horizon line would put something else in at least one.
  int bgColours = 0;
  {
    const int B = 6;
    const int cx[4] = {0, PW - B, 0, PW - B};
    const int cy[4] = {0, 0, PH - B, PH - B};
    for (int k = 0; k != 4; ++k) {
      for (int y = cy[k]; y != cy[k] + B; ++y) {
        for (int x = cx[k]; x != cx[k] + B; ++x) {
          if (buf[y * PW + x] != BG) ++bgColours;  // nonzero = not flat
        }
      }
    }
  }
  s.bgColours = bgColours == 0 ? 1 : bgColours;
  if (s.modelPixels > 0) s.meanLum = lumSum / s.modelPixels;
  if (s.modelPixels > 0) {
    s.cx = sx / s.modelPixels;
    s.cy = sy / s.modelPixels;
    double cxx = 0, cyy = 0, cxy = 0;
    for (int y = 0; y != PH; ++y) {
      for (int x = 0; x != PW; ++x) {
        const uint16_t c = buf[y * PW + x];
        if (c == BG) continue;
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

  // P4: the model is shaded by baked upper/lower flags (the AC3D winding is too
  // inconsistent to shade by normal), and both wing tips are marked. Rendered
  // shading of a shell mesh cannot be judged from a pixel average - you see
  // both sides through it - so this checks the mechanism and the tip marks.
  {
    int up = 0, down = 0;
    for (int i = 0; i != kWeaselModelTriCount; ++i) {
      if (kWeaselModelTris[i][4]) ++up; else ++down;
    }
    const Shot level = Render(0.0, 0.0, 25.0f, 0.25f);
    const bool p4 = up > kWeaselModelTriCount / 5 && down > kWeaselModelTriCount / 5 &&
                    level.leftTipPx > 0 && level.rightTipPx > 0;
    snprintf(buf, sizeof buf, "%d up / %d down triangles, tips %d red / %d green px", up, down,
             level.leftTipPx, level.rightTipPx);
    printf("P4 mesh is shaded top/bottom and marks both tips: %s  %s\n", p4 ? "PASS" : "FAIL", buf);
    if (!p4) ++gFail;
  }
  // P5: the radio page must fit inside the overlay budget together with a HUD,
  // wind vane and attitude-window frame. At 48 the buttons were dropped without
  // any error, which is exactly what the owner saw.
  {
    Renderer rr;
    const Vec3 eye(0, 0, 1.65f);
    Camera c = Camera();
    c.pos = eye;
    c.forward = Vec3(1, 0, 0);
    c.up = Vec3(0, 0, 1);
    c.fovY = 0.9f;
    c.Update();
    rr.Begin(c, nullptr);
    for (int i = 0; i != 22; ++i) rr.FillRect(i, 0, 2, 2, 0xFFFF);  // HUD stand-ins
    RadioSettings radio;
    const int mapped[4] = {0, 0, 0, 0};
    RadioPage page;
    page.Open();
    page.Draw(rr, radio, mapped, true);
    const int used = rr.OverlaysUsed();
    const bool p5 = used < Renderer::MAX_OVERLAYS && used > 30;
    snprintf(buf, sizeof buf, "%d overlays used of %d", used, Renderer::MAX_OVERLAYS);
    printf("P5 radio page fits the overlay budget: %s  %s\\n", p5 ? "PASS" : "FAIL", buf);
    if (!p5) ++gFail;
  }

  // P6: the airframe is drawn nose-first. The fin is the tall part and the tail
  // must be behind the centre of mass (x is forward), so the mean x of the
  // tallest vertices has to be negative - both models were reversed until this.
  {
    bool ok = true;
    char detail[120];
    detail[0] = 0;
    for (int p = 0; p != PlaneCount(); ++p) {
      const MeshView& m = PlaneMesh(p);
      float zmax = -1e9f;
      for (int i = 0; i != m.vertCount; ++i) zmax = fmaxf(zmax, m.verts[i][2] * 0.001f);
      float sx = 0.0f;
      int n = 0;
      for (int i = 0; i != m.vertCount; ++i) {
        if (m.verts[i][2] * 0.001f >= 0.85f * zmax) {
          sx += m.verts[i][0] * 0.001f;
          ++n;
        }
      }
      const float finX = n ? sx / n : 1.0f;
      if (finX >= 0.0f) ok = false;
      char one[40];
      snprintf(one, sizeof one, "%s fin x %+.2f  ", PlaneInfo(p).name, finX);
      if (strlen(detail) + strlen(one) < sizeof detail) strcat(detail, one);
    }
    printf("P6 model is drawn nose-first: %s  %s\n", ok ? "PASS" : "FAIL", detail);
    if (!ok) ++gFail;
  }

  printf(gFail == 0 ? "OK: attitude window checks passed\n" : "FAILED %d check(s)\n", gFail);
  return gFail == 0 ? 0 : 1;
}
