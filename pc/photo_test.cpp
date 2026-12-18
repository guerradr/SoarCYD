// PC tests for the photofield spherical projection, panning direction and the
// depth-only heightfield occluder (v0.37).
//
// Usage: photo_test.exe
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/render/display.h"
#include "../src/render/renderer.h"
#include "../src/terrain.h"

namespace {
int gFail = 0;

void Check(const char* name, bool ok, const char* detail) {
  printf("%-56s %s  %s\n", name, ok ? "PASS" : "FAIL", detail);
  if (!ok) ++gFail;
}

const int W = SCR_W, H = SCR_H;
const int PW = 1024, PH = 512;

uint16_t gFrame[W * H];

class FrameDisplay : public BandDisplay {
 public:
  void PushBand(int y, int h, const uint16_t* pixels) override {
    memcpy(&gFrame[y * W], pixels, (size_t)W * h * sizeof(uint16_t));
  }
};

const float kPi = 3.14159265358979f;

uint16_t gPal[256];
uint8_t gCellBytes[PH * PW];

struct Photo {
  Renderer::PhotoFieldData d;
  Photo() {
    memset(gCellBytes, 0, sizeof(gCellBytes));
    memset(gPal, 0, sizeof(gPal));
    gPal[0] = RGB565(10, 20, 40);
    gPal[1] = RGB565(255, 0, 0);
    gPal[2] = RGB565(0, 255, 0);
    gPal[3] = RGB565(0, 0, 255);
    gPal[7] = RGB565(0, 60, 200);
    d.cell = gCellBytes;
    d.palette = gPal;
    d.az = PW;
    d.el = PH;
    d.elTop = kPi * 0.5f;
    d.elBottom = -kPi * 0.5f;
    d.azOffset = 0.0f;
  }
  void Clear() { memset(gCellBytes, 0, sizeof(gCellBytes)); }
  void Fill(int idx) { memset(gCellBytes, idx, sizeof(gCellBytes)); }
  // Spot centred on a world direction; symmetric block of +-r bins.
  void Spot(float az, float el, int idx, int r = 2) {
    while (az > kPi) az -= 2.0f * kPi;
    while (az < -kPi) az += 2.0f * kPi;
    if (el > kPi * 0.5f) el = kPi * 0.5f;
    if (el < -kPi * 0.5f) el = -kPi * 0.5f;
    const int ac = (int)floorf((az + kPi) / (2.0f * kPi) * (float)PW);
    const int ec = (int)floorf((d.elTop - el) / (d.elTop - d.elBottom) * (float)PH);
    for (int e = ec - r; e <= ec + r; ++e) {
      if (e < 0 || e >= PH) continue;
      for (int a = ac - r; a <= ac + r; ++a) {
        int aa = a % PW;
        if (aa < 0) aa += PW;
        gCellBytes[e * PW + aa] = (uint8_t)idx;
      }
    }
  }
  // Direction at the centre of the bin used for a spot (so the spot's
  // projected centroid is the projection of this direction).
  void SpotDirection(float az, float el, float* outAz, float* outEl) const {
    while (az > kPi) az -= 2.0f * kPi;
    while (az < -kPi) az += 2.0f * kPi;
    const int ac = (int)floorf((az + kPi) / (2.0f * kPi) * (float)PW);
    const int ec = (int)floorf((d.elTop - el) / (d.elTop - d.elBottom) * (float)PH);
    *outAz = -kPi + ((float)ac + 0.5f) * (2.0f * kPi) / (float)PW;
    *outEl = d.elTop - ((float)ec + 0.5f) * (d.elTop - d.elBottom) / (float)PH;
  }
};

Camera MakeCam(float yawDeg, float pitchDeg, float fovY = 0.9f) {
  Camera c;
  c.pos = Vec3(0, 0, 10);
  const float yaw = yawDeg * kPi / 180.0f, pitch = pitchDeg * kPi / 180.0f;
  c.forward = Vec3(cosf(pitch) * cosf(yaw), cosf(pitch) * sinf(yaw), sinf(pitch));
  c.up = Vec3(0, 0, 1);
  c.fovY = fovY;
  c.nearZ = 0.3f;
  c.farZ = 1200.0f;
  c.Update();
  return c;
}

void Project(const Camera& c, const Vec3& world, float* outX, float* outY) {
  const Vec3 dd = world - c.pos;
  const float vx = c.view.r0.Dot(dd), vy = c.view.r1.Dot(dd), vz = c.view.r2.Dot(dd);
  const float focal = (H * 0.5f) / tanf(c.fovY * 0.5f);
  *outX = W * 0.5f + focal * vx / vz;
  *outY = H * 0.5f - focal * vy / vz;
}

void WorldDir(float az, float el, Vec3* out) {
  out->x = cosf(el) * cosf(az);
  out->y = cosf(el) * sinf(az);
  out->z = sinf(el);
}

void RenderPhoto(const Camera& cam, const Photo& photo, int w, int h) {
  FrameDisplay disp;
  Renderer r;
  r.Begin(cam, &disp);
  r.SetSky(0, 0);
  r.ClearGroundBackdrop();
  r.SetSkyline(nullptr, 0);
  r.SetPhotofield(&photo.d);
  r.Flush();
  (void)w;
  (void)h;
}

bool FindColour(uint16_t colour, float* cx, float* cy, int* count) {
  double sx = 0.0, sy = 0.0;
  int n = 0;
  for (int y = 0; y != H; ++y) {
    for (int x = 0; x != W; ++x) {
      if (gFrame[y * W + x] != colour) continue;
      sx += x + 0.5;
      sy += y + 0.5;
      ++n;
    }
  }
  if (n > 0) {
    *cx = (float)(sx / n);
    *cy = (float)(sy / n);
  }
  *count = n;
  return n > 0;
}

// Renders a uniform photo + a large depth-only wall and a red marker either
// behind or in front of it.
int CountRed() {
  int n = 0;
  for (int i = 0; i != W * H; ++i)
    if (gFrame[i] == gPal[1]) ++n;
  return n;
}

void AddMarkerQuad(Renderer& r, const Camera& cam, const Vec3& centre, float half, uint16_t colour) {
  const Vec3 rr = cam.view.r0 * half, uu = cam.view.r1 * half;
  const int a = r.AddVertex(centre - rr - uu);
  const int b = r.AddVertex(centre + rr - uu);
  const int c = r.AddVertex(centre + rr + uu);
  const int d = r.AddVertex(centre - rr + uu);
  r.AddTriangle(a, b, c, colour);
  r.AddTriangle(a, c, d, colour);
}

}  // namespace

int main() {
  Photo photo;

  // P1: dot directions agree with ProjectPoint over yaw and pitch, including
  // the old flat-cylinder failure region at the screen edge.
  {
    float worst = 0.0f;
    float worstAz = 0.0f, worstEl = 0.0f;
    int total = 0, bad = 0;
    const float yaws[] = {-90, -45, 0, 45, 90, 135};
    const float pitches[] = {-20, 0, 20};
    for (int yi = 0; yi != 6; ++yi) {
      for (int pi = 0; pi != 3; ++pi) {
        photo.Clear();
        const float yaw = yaws[yi] * kPi / 180.0f;
        const float pitch = pitches[pi] * kPi / 180.0f;
        const Camera cam = MakeCam(yaws[yi], pitches[pi]);
        // Three dots spread across the pilot lens: right-low, left-high, centre.
        const float dAz[3] = {yaw - 18.0f * kPi / 180.0f, yaw + 16.0f * kPi / 180.0f,
                              yaw + 2.0f * kPi / 180.0f};
        const float dEl[3] = {pitch + 10.0f * kPi / 180.0f, pitch - 8.0f * kPi / 180.0f,
                              pitch + 16.0f * kPi / 180.0f};
        for (int k = 0; k != 3; ++k) photo.Spot(dAz[k], dEl[k], k + 1);
        RenderPhoto(cam, photo, W, H);
        for (int k = 0; k != 3; ++k) {
          float cAz, cEl;
          photo.SpotDirection(dAz[k], dEl[k], &cAz, &cEl);
          Vec3 dir;
          WorldDir(cAz, cEl, &dir);
          const Vec3 world = cam.pos + dir * 100.0f;
          float px, py;
          Project(cam, world, &px, &py);
          float cx = 0, cy = 0;
          int n = 0;
          const uint16_t col = gPal[k + 1];
          const bool found = FindColour(col, &cx, &cy, &n);
          const float err = found ? sqrtf((cx - px) * (cx - px) + (cy - py) * (cy - py)) : 999.0f;
          ++total;
          if (!found || n < 10 || err > 1.5f) {
            ++bad;
            printf("  P1 miss yaw %.0f pitch %.0f dot %d px (%.1f,%.1f) centroid (%.1f,%.1f) n %d err %.2f\n",
                   yaws[yi], pitches[pi], k, px, py, cx, cy, n, err);
          }
          if (err > worst) {
            worst = err;
            worstAz = yaws[yi];
            worstEl = pitches[pi];
          }
        }
      }
    }
    char buf[160];
    snprintf(buf, sizeof buf, "%d dots, worst %.2f px at yaw %.0f pitch %.0f", total, worst,
             worstAz, worstEl);
    Check("P1 spherical photo dots match ProjectPoint", bad == 0, buf);
  }

  // P1b: steep views that touch the zenith/nadir use the exact per-pixel ray
  // fallback (the coarse azimuth grid is singular there); dots still land on
  // their projected positions.
  {
    const float pitches[4] = {-85.0f, -70.0f, 70.0f, 85.0f};
    float worst = 0.0f;
    int bad = 0;
    for (int k = 0; k != 4; ++k) {
      const float yawDeg = 30.0f + k * 40.0f;
      // A degree or two off the zenith/nadir itself, else the 0.35 degree
      // azimuth bins are narrower than a screen pixel and a small spot can
      // fall between pixel centres; the camera pitch still selects the exact
      // per-pixel fallback.
      const float elDeg = pitches[k] - (pitches[k] > 0 ? 12.0f : -12.0f);
      photo.Clear();
      photo.Spot(yawDeg * kPi / 180.0f, elDeg * kPi / 180.0f, 1);
      float cAz, cEl;
      photo.SpotDirection(yawDeg * kPi / 180.0f, elDeg * kPi / 180.0f, &cAz, &cEl);
      Vec3 dir;
      WorldDir(cAz, cEl, &dir);
      const Camera cam = MakeCam(yawDeg, pitches[k]);
      RenderPhoto(cam, photo, W, H);
      float px, py;
      Project(cam, cam.pos + dir * 100.0f, &px, &py);
      float cx = 0, cy = 0;
      int n = 0;
      const bool found = FindColour(gPal[1], &cx, &cy, &n);
      const float err = found ? sqrtf((cx - px) * (cx - px) + (cy - py) * (cy - py)) : 999.0f;
      if (!found || n < 10 || err > 1.5f) {
        ++bad;
        printf("  P1b miss pitch %.0f el %.0f: proj (%.1f,%.1f) found %d n %d centroid (%.1f,%.1f) "
               "centre pixel %04x err %.2f\n", pitches[k], elDeg, px, py, found ? 1 : 0, n, cx, cy,
               gFrame[(H / 2) * W + W / 2], err);
      }
      if (err > worst) worst = err;
    }
    char buf[160];
    snprintf(buf, sizeof buf, "pitches -85/-70/+70/+85, worst %.2f px", worst);
    Check("P1b steep-pitch spherical mapping (pole cells)", bad == 0, buf);
  }

  // P2: turning the camera right (yaw -10, toward smaller world azimuth) moves
  // every feature left on screen, and left moves them right. A mirrored lookup
  // moves them the opposite way.
  {
    const float el = 8.0f * kPi / 180.0f;
    const float az = 0.0f;
    photo.Clear();
    photo.Spot(az, el, 1, 3);
    float cAz, cEl;
    photo.SpotDirection(az, el, &cAz, &cEl);
    Vec3 dir;
    WorldDir(cAz, cEl, &dir);
    const float yaws[3] = {0.0f, 10.0f, -10.0f};  // centre, turn left, turn right
    float cx[3], cy[3];
    float px[3], py[3];
    int counts[3] = {0, 0, 0};
    for (int k = 0; k != 3; ++k) {
      const Camera cam = MakeCam(yaws[k], 0.0f);
      RenderPhoto(cam, photo, W, H);
      FindColour(gPal[1], &cx[k], &cy[k], &counts[k]);
      Project(cam, cam.pos + dir * 100.0f, &px[k], &py[k]);
    }
    const float rightMove = cx[2] - cx[0];  // turn right: should be negative (left)
    const float leftMove = cx[1] - cx[0];
    const float projRight = px[2] - px[0];
    const float projLeft = px[1] - px[0];
    const bool ok = counts[0] > 20 && counts[1] > 20 && counts[2] > 20 &&
                    rightMove < -5.0f && leftMove > 5.0f &&
                    fabsf(rightMove - projRight) <= 1.5f &&
                    fabsf(leftMove - projLeft) <= 1.5f &&
                    fabsf(cx[0] - px[0]) <= 1.5f && fabsf(cx[2] - px[2]) <= 1.5f;
    char buf[200];
    snprintf(buf, sizeof buf,
             "turn right dx %.1f (proj %.1f), turn left dx %.1f (proj %.1f)",
             rightMove, projRight, leftMove, projLeft);
    Check("P2 pan direction matches 3D projection (no mirror)", ok, buf);
  }

  // P3: flat-cylinder regression. A dot at 18 deg elevation near the right
  // edge would sit ~2 deg high under the old el = pitch + atan((cy-y)/focal)
  // formula; the spherical sampler must put it within 1.5 px of the projection.
  {
    const float az = -28.0f * kPi / 180.0f, el = 18.0f * kPi / 180.0f;
    photo.Clear();
    photo.Spot(az, el, 1);
    float cAz, cEl;
    photo.SpotDirection(az, el, &cAz, &cEl);
    Vec3 dir;
    WorldDir(cAz, cEl, &dir);
    const Camera cam = MakeCam(0.0f, 0.0f);
    RenderPhoto(cam, photo, W, H);
    float px, py;
    Project(cam, cam.pos + dir * 100.0f, &px, &py);
    float cx = 0, cy = 0;
    int n = 0;
    FindColour(gPal[1], &cx, &cy, &n);
    const float err = sqrtf((cx - px) * (cx - px) + (cy - py) * (cy - py));
    const float focal = (H * 0.5f) / tanf(cam.fovY * 0.5f);
    const float oldElDeg = atanf((H * 0.5f - py) / focal) * 180.0f / kPi;
    const float trueElDeg = cEl * 180.0f / kPi;
    const bool ok = n > 10 && err <= 1.5f && fabsf(oldElDeg - trueElDeg) > 0.5f;
    char buf[200];
    snprintf(buf, sizeof buf,
             "edge dot at %.1f deg, old formula %.2f deg off, new centroid err %.2f px",
             trueElDeg, oldElDeg - trueElDeg, err);
    Check("P3 edge-of-lens spherical model (flat cylinder rejected)", ok, buf);
  }

  // P4a: depth-only triangle writes no colour; it hides a marker behind it and
  // lets a marker in front draw normally.
  {
    photo.Fill(7);  // uniform blue background
    const Camera cam = MakeCam(0.0f, 0.0f);
    auto runCase = [&](bool markerFront, int* outRed, int* outBlue, int* outOther) {
      FrameDisplay disp;
      Renderer r;
      r.Begin(cam, &disp);
      r.SetSky(0, 0);
      r.ClearGroundBackdrop();
      r.SetSkyline(nullptr, 0);
      r.SetPhotofield(&photo.d);
      // Depth-only wall at x = 10 (world +X is camera forward), centred on
      // the camera's own height z = 10 so it covers the whole lens.
      const int w0 = r.AddVertex(Vec3(10, -20, 10 - 20));
      const int w1 = r.AddVertex(Vec3(10, 20, 10 - 20));
      const int w2 = r.AddVertex(Vec3(10, 20, 10 + 20));
      const int w3 = r.AddVertex(Vec3(10, -20, 10 + 20));
      r.AddDepthTriangle(w0, w1, w2);
      r.AddDepthTriangle(w0, w2, w3);
      // Red marker at x = 20 (behind the wall) or x = 5 (in front of it).
      const Vec3 centre(markerFront ? 5.0f : 20.0f, 0, 10.0f);
      AddMarkerQuad(r, cam, centre, markerFront ? 0.5f : 1.0f, gPal[1]);
      r.Flush();
      *outRed = *outBlue = *outOther = 0;
      for (int i = 0; i != W * H; ++i) {
        if (gFrame[i] == gPal[1]) ++*outRed;
        else if (gFrame[i] == gPal[7]) ++*outBlue;
        else ++*outOther;
      }
    };
    int redB = 0, blueB = 0, otherB = 0;
    int redF = 0, blueF = 0, otherF = 0;
    runCase(false, &redB, &blueB, &otherB);
    runCase(true, &redF, &blueF, &otherF);
    const bool ok = redB == 0 && blueB == W * H && otherB == 0 &&
                    redF > 50 && blueF > 1000 && otherF == 0;
    char buf[200];
    snprintf(buf, sizeof buf,
             "behind red %d blue %d other %d; front red %d blue %d other %d",
             redB, blueB, otherB, redF, blueF, otherF);
    Check("P4a depth-only pass hides/keeps markers without colour", ok, buf);
  }

  // P4b: every heightfield photofield occluder (MtnPhoto and Flatland). Find
  // a ray that hits the heightfield hill, put a red marker on that ray behind
  // the hit (occluded) and in front of it (visible); the photo pixels stay
  // untouched.
  {
    int tested = 0;
    for (int styleIdx = 0; styleIdx != Terrain::kStyleCount; ++styleIdx) {
      if (!Terrain::StyleAt(styleIdx).photoHeightfield) continue;
      ++tested;
      Terrain terrain;
      terrain.SetStyle(styleIdx);
      bool ok = false;
      char buf[240] = "no skyline hit";
      const bool lowPhoto = terrain.Style().flatGround;
      {
        const Vec3 eye = terrain.PhotoCamera();
        // Search for an azimuth with a clear skyline peak at a near/mid hit.
        float bestAz = 0.0f, bestSky = -9.0f, bestHit = 0.0f;
        const float rmax = lowPhoto ? 490.0f : 450.0f;
        const float hitMax = lowPhoto ? 470.0f : 320.0f;
        for (int deg = 0; deg < 360; deg += 3) {
          const float az = deg * kPi / 180.0f;
          const float ca = cosf(az), sa = sinf(az);
          float sky = -2.0f, hit = 0.0f;
          for (float r = 12.0f; r <= rmax; r += 3.0f) {
            const float h = terrain.Height(eye.x + ca * r, eye.y + sa * r);
            const float el = atan2f(h - eye.z, r);
            if (el > sky) {
              sky = el;
              hit = r;
            }
          }
          // A below-eye ridge still occludes a marker behind it when the ray
          // is aimed a couple of degrees under the crest line.
          if (sky > -3.0f * kPi / 180.0f && hit > 60.0f && hit < hitMax && sky > bestSky) {
            bestSky = sky;
            bestAz = az;
            bestHit = hit;
          }
        }
        if (bestHit > 0.0f) {
          const float el = bestSky - 6.0f * kPi / 180.0f;  // whole marker under the crest
          Vec3 dir;
          WorldDir(bestAz, el, &dir);
          Camera cam;
          cam.pos = eye;
          cam.forward = dir;
          cam.up = Vec3(0, 0, 1);
          cam.fovY = 0.9f;
          cam.nearZ = 0.3f;
          cam.farZ = 1200.0f;
          cam.Update();
          photo.Fill(7);
          auto renderMarker = [&](float dist, int* red, int* blue, int* other) {
            FrameDisplay disp;
            Renderer r;
            r.Begin(cam, &disp);
            r.SetSky(0, 0);
            r.ClearGroundBackdrop();
            r.SetSkyline(nullptr, 0);
            r.SetPhotofield(&photo.d);
            terrain.Render(r, cam, 0, false);
            const Vec3 centre = eye + dir * dist;
            AddMarkerQuad(r, cam, centre, 0.01f * dist, gPal[1]);
            r.Flush();
            *red = *blue = *other = 0;
            for (int i = 0; i != W * H; ++i) {
              if (gFrame[i] == gPal[1]) ++*red;
              else if (gFrame[i] == gPal[7]) ++*blue;
              else ++*other;
            }
          };
          int redB = 0, blueB = 0, otherB = 0;
          int redF = 0, blueF = 0, otherF = 0;
          renderMarker(bestHit + 90.0f, &redB, &blueB, &otherB);
          // The first few metres along the same ray are still in the air above
          // the launch slope/plateau, so a marker there is in front of the terrain.
          renderMarker(8.0f, &redF, &blueF, &otherF);
          ok = redB <= 2 && blueB > W * H - 4 && otherB == 0 &&
               redF > 15 && otherF == 0 && blueF > 500;
          snprintf(buf, sizeof buf,
                   "az %.0f sky %.1f deg hit %.0f m: behind red %d blue %d other %d; "
                   "front red %d blue %d other %d",
                   bestAz * 180.0f / kPi, bestSky * 180.0f / kPi, bestHit,
                   redB, blueB, otherB, redF, blueF, otherF);
        }
      }
      char label[80];
      snprintf(label, sizeof label, "P4b %s heightfield occludes/keeps photo",
               terrain.Style().name);
      Check(label, ok, buf);
    }
    if (tested == 0) Check("P4b photo heightfield occluder", false, "none");
  }

  if (gFail == 0) printf("OK: photo checks passed\n");
  else printf("FAIL: %d photo check(s) failed\n", gFail);
  return gFail == 0 ? 0 : 1;
}
