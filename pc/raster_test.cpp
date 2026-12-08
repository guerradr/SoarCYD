// PC-side raster unit tests: large triangles through the banded rasteriser.
// An independent double-precision oracle classifies every pixel as "must be
// covered", "must be empty" or "boundary" for the same scene, then the drawn
// frame is compared against it. The same scene can be built with different
// BAND_HEIGHT values and the frames diffed (see tools/raster_check.ps1).
//
// Usage: raster_test.exe [out.ppm]
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/render/display.h"
#include "../src/render/renderer.h"

namespace {
int gFailures = 0;

struct SV {
  double x, y;
};
struct Tri {
  SV v[3];
};

uint16_t gFrame[SCR_W * SCR_H];

class FrameDisplay : public BandDisplay {
 public:
  void PushBand(int y, int h, const uint16_t* pixels) override {
    memcpy(&gFrame[y * SCR_W], pixels, SCR_W * h * sizeof(uint16_t));
  }
};

Camera MakeCamera() {
  Camera c;
  c.pos = Vec3(0, 0, 0);
  c.forward = Vec3(0, 0, 1);
  c.up = Vec3(0, 1, 0);
  c.fovY = 0.9f;
  c.nearZ = 0.3f;
  c.farZ = 500.0f;
  c.Update();
  return c;
}

// The same projection the renderer does, in double.
SV ProjectD(const Camera& c, const Vec3& w) {
  const Vec3 d = w - c.pos;
  const double vx = c.view.r0.Dot(d), vy = c.view.r1.Dot(d), vz = c.view.r2.Dot(d);
  const double focal = (SCR_H * 0.5) / tan(c.fovY * 0.5);
  SV s;
  s.x = SCR_W * 0.5 + focal * vx / vz;
  s.y = SCR_H * 0.5 - focal * vy / vz;
  return s;
}

// Signed distance from p to the line a-b, positive on the left of a->b.
double EdgeDist(const SV& p, const SV& a, const SV& b) {
  const double dx = b.x - a.x, dy = b.y - a.y;
  return (dx * (p.y - a.y) - dy * (p.x - a.x)) / sqrt(dx * dx + dy * dy);
}

// Positive inside margin in pixels (negative outside).
double TriMargin(const SV& p, const Tri& t) {
  const double area =
      (t.v[1].x - t.v[0].x) * (t.v[2].y - t.v[0].y) - (t.v[1].y - t.v[0].y) * (t.v[2].x - t.v[0].x);
  const double d0 = EdgeDist(p, t.v[0], t.v[1]);
  const double d1 = EdgeDist(p, t.v[1], t.v[2]);
  const double d2 = EdgeDist(p, t.v[2], t.v[0]);
  return area >= 0 ? fmin(d0, fmin(d1, d2)) : fmin(-d0, fmin(-d1, -d2));
}

void RenderScene(const Camera& cam, const Vec3* verts, int nVerts, const int (*tris)[3],
                 int nTris, uint16_t colour = 0xF800 /* RGB565(255,0,0) */) {
  FrameDisplay display;
  Renderer r;
  r.Begin(cam, &display);
  r.SetSky(0, 0);  // black background: any non-zero pixel is drawn geometry
  int idx[64];
  for (int i = 0; i != nVerts; ++i) idx[i] = r.AddVertex(verts[i]);
  for (int t = 0; t != nTris; ++t)
    r.AddTriangle(idx[tris[t][0]], idx[tris[t][1]], idx[tris[t][2]], colour);
  r.Flush();
}

// Gouraud version: one colour per vertex, as the terrain uses.
void RenderSceneSmooth(const Camera& cam, const Vec3* verts, int nVerts, const int (*tris)[3],
                       int nTris, const uint16_t* vcol) {
  FrameDisplay display;
  Renderer r;
  r.Begin(cam, &display);
  r.SetSky(0, 0);
  int idx[64];
  for (int i = 0; i != nVerts; ++i) {
    idx[i] = r.AddVertex(verts[i]);
    r.SetVertexColour(idx[i], vcol[i]);
  }
  for (int t = 0; t != nTris; ++t)
    r.AddTriangleSmooth(idx[tris[t][0]], idx[tris[t][1]], idx[tris[t][2]]);
  r.Flush();
}

void SavePPM(const uint16_t* frame, const char* path) {
  FILE* f = fopen(path, "wb");
  if (!f) return;
  fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
  for (int i = 0; i != SCR_W * SCR_H; ++i) {
    const uint16_t c = frame[i];
    const unsigned char rgb[3] = {(unsigned char)(((c >> 11) & 0x1F) * 255 / 31),
                                 (unsigned char)(((c >> 5) & 0x3F) * 255 / 63),
                                 (unsigned char)((c & 0x1F) * 255 / 31)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

// Compares the drawn frame with the oracle. Pixels clearly inside an expected
// triangle must be covered; pixels clearly outside all of them must be empty;
// pixels near an edge are ignored (both float and double rounding live there).
void CheckCase(const char* name, const Tri* expected, int nExpected) {
  int holes = 0, spills = 0, hx = -1, hy = -1;
  int sx0 = SCR_W, sy0 = SCR_H, sx1 = -1, sy1 = -1;
  for (int y = 0; y != SCR_H; ++y) {
    for (int x = 0; x != SCR_W; ++x) {
      const SV p = {x + 0.5, y + 0.5};
      double margin = -1e9;
      for (int t = 0; t != nExpected; ++t) margin = fmax(margin, TriMargin(p, expected[t]));
      const bool covered = gFrame[y * SCR_W + x] != 0;
      if (margin > 0.25 && !covered) {
        if (!holes) {
          hx = x;
          hy = y;
        }
        ++holes;
      } else if (margin < -1.0 && covered) {
        if (x < sx0) sx0 = x;
        if (y < sy0) sy0 = y;
        if (x > sx1) sx1 = x;
        if (y > sy1) sy1 = y;
        ++spills;
      }
    }
  }
  const bool ok = holes == 0 && spills == 0;
  printf("%-28s %s  holes %d spills %d\n", name, ok ? "PASS" : "FAIL", holes, spills);
  if (holes) printf("  first hole at %d,%d\n", hx, hy);
  if (spills) printf("  spill bbox %d,%d .. %d,%d\n", sx0, sy0, sx1, sy1);
  if (!ok) ++gFailures;

  static int caseId = 0;
  char path[64];
  snprintf(path, sizeof(path), "pc/raster_case%d.ppm", caseId++);
  SavePPM(gFrame, path);
}
}  // namespace

int main(int argc, char** argv) {
  const char* out = argc > 1 ? argv[1] : "pc/raster.ppm";
  const Camera cam = MakeCamera();

  // T1: one giant triangle covering the whole screen far beyond its edges.
  {
    const Vec3 v[] = {Vec3(-400, -300, 40), Vec3(500, -50, 60), Vec3(-50, 350, 30)};
    const int t[][3] = {{0, 1, 2}};
    RenderScene(cam, v, 3, t, 1);
    Tri e[1];
    for (int k = 0; k != 3; ++k) e[0].v[k] = ProjectD(cam, v[k]);
    CheckCase("T1 giant triangle", e, 1);
  }

  // T2a/T2b/T2c: the triangles of one quad along a shared diagonal, each
  // alone and then together - isolates which triangle is wrong.
  {
    const Vec3 v[] = {Vec3(-30, -20, 40), Vec3(35, -15, 45), Vec3(40, 25, 42), Vec3(-25, 30, 38)};
    const int t1[][3] = {{0, 1, 2}};
    const int t2[][3] = {{0, 2, 3}};
    const int both[][3] = {{0, 1, 2}, {0, 2, 3}};
    Tri e[2];

    RenderScene(cam, v, 4, t1, 1);
    for (int k = 0; k != 3; ++k) e[0].v[k] = ProjectD(cam, v[t1[0][k]]);
    CheckCase("T2a quad tri 1", e, 1);

    RenderScene(cam, v, 4, t2, 1);
    for (int k = 0; k != 3; ++k) e[0].v[k] = ProjectD(cam, v[t2[0][k]]);
    CheckCase("T2b quad tri 2", e, 1);

    RenderScene(cam, v, 4, both, 2);
    for (int k = 0; k != 3; ++k) e[0].v[k] = ProjectD(cam, v[both[0][k]]);
    for (int k = 0; k != 3; ++k) e[1].v[k] = ProjectD(cam, v[both[1][k]]);
    CheckCase("T2c quad both", e, 2);
  }

  // T3: a terrain-like grid of large quads crossing all band seams.
  {
    Vec3 v[7 * 7];
    int t[6 * 6 * 2][3];
    for (int j = 0; j != 7; ++j) {
      for (int i = 0; i != 7; ++i) {
        const float x = -90.0f + i * 30.0f;
        const float y = -60.0f + j * 20.0f;
        const float z = 38.0f + 6.0f * sinf(i * 0.7f) * cosf(j * 0.5f);
        v[j * 7 + i] = Vec3(x, y, z);
      }
    }
    int nt = 0;
    for (int j = 0; j != 6; ++j) {
      for (int i = 0; i != 6; ++i) {
        const int a = j * 7 + i, b = a + 1, c = a + 8, d = a + 7;
        t[nt][0] = a;
        t[nt][1] = b;
        t[nt][2] = c;
        ++nt;
        t[nt][0] = a;
        t[nt][1] = c;
        t[nt][2] = d;
        ++nt;
      }
    }
    RenderScene(cam, v, 49, t, nt);
    static Tri e[6 * 6 * 2];
    for (int k = 0; k != nt; ++k)
      for (int m = 0; m != 3; ++m) e[k].v[m] = ProjectD(cam, v[t[k][m]]);
    CheckCase("T3 terrain grid", e, nt);
  }

  // T4: triangle straddling the near plane (goes through the clip fan).
  {
    const Vec3 v[] = {Vec3(10, 5, -20), Vec3(-15, 8, 40), Vec3(12, -9, 45)};
    const int t[][3] = {{0, 1, 2}};
    RenderScene(cam, v, 3, t, 1);
    // Oracle: clip at z = nearZ in view space, then project each vertex.
    const double nearZ = cam.nearZ;
    Vec3 view[3];
    for (int i = 0; i != 3; ++i)
      view[i] = Vec3(cam.view.r0.Dot(v[i]), cam.view.r1.Dot(v[i]), cam.view.r2.Dot(v[i]));
    double poly[4][3];
    int n = 0;
    for (int i = 0; i != 3; ++i) {
      const Vec3& a = view[i];
      const Vec3& b = view[(i + 1) % 3];
      const double da = a.z - nearZ, db = b.z - nearZ;
      if (da >= 0) {
        poly[n][0] = a.x;
        poly[n][1] = a.y;
        poly[n][2] = a.z;
        ++n;
      }
      if ((da >= 0) != (db >= 0)) {
        const double k = da / (da - db);
        poly[n][0] = a.x + (b.x - a.x) * k;
        poly[n][1] = a.y + (b.y - a.y) * k;
        poly[n][2] = nearZ;
        ++n;
      }
    }
    const double focal = (SCR_H * 0.5) / tan(cam.fovY * 0.5);
    Tri e[2];
    int ne = 0;
    for (int i = 1; i + 1 < n; ++i) {
      const int src[3] = {0, i, i + 1};
      for (int k = 0; k != 3; ++k) {
        e[ne].v[k].x = SCR_W * 0.5 + focal * poly[src[k]][0] / poly[src[k]][2];
        e[ne].v[k].y = SCR_H * 0.5 - focal * poly[src[k]][1] / poly[src[k]][2];
      }
      ++ne;
    }
    CheckCase("T4 near-plane clip", e, ne);
  }

  // T5: saturated colours must clamp, never wrap. A channel interpolated one
  // step past its maximum used to wrap to zero when the channel bits were
  // masked, which turned the brightest snow magenta. Flat: every covered pixel
  // must be exactly the colour. Smooth: every channel must stay within the
  // range of the three vertex colours.
  {
    const Vec3 v[] = {Vec3(-200, -160, 40), Vec3(260, -40, 45), Vec3(-30, 190, 38)};
    const int t[][3] = {{0, 1, 2}};

    const uint16_t white = RGB565(255, 254, 255);  // r=31, g=63, b=31: all maxed
    RenderScene(cam, v, 3, t, 1, white);
    Tri e[1];
    for (int k = 0; k != 3; ++k) e[0].v[k] = ProjectD(cam, v[k]);
    int covered = 0, wrong = 0;
    for (int y = 0; y != SCR_H; ++y) {
      for (int x = 0; x != SCR_W; ++x) {
        const SV p{((double)x) + 0.5, ((double)y) + 0.5};
        if (TriMargin(p, e[0]) <= 1.0) continue;
        ++covered;
        if (gFrame[y * SCR_W + x] != white) ++wrong;
      }
    }
    const bool flatOk = covered > 1000 && wrong == 0;
    printf("%-28s %s  %d px covered, %d not the exact colour\n", "T5 flat saturated colour",
           flatOk ? "PASS" : "FAIL", covered, wrong);
    if (!flatOk) ++gFailures;

    // Smooth: red-only, green-only and blue-only corners, all at maximum.
    const uint16_t vcol[3] = {RGB565(255, 0, 0), RGB565(0, 255, 0), RGB565(0, 0, 255)};
    RenderSceneSmooth(cam, v, 3, t, 1, vcol);
    int outOfRange = 0, smoothCovered = 0;
    for (int y = 0; y != SCR_H; ++y) {
      for (int x = 0; x != SCR_W; ++x) {
        const SV p{((double)x) + 0.5, ((double)y) + 0.5};
        if (TriMargin(p, e[0]) <= 1.0) continue;
        ++smoothCovered;
        const uint16_t c = gFrame[y * SCR_W + x];
        const int r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
        // Between (31,0,0), (0,63,0) and (0,0,31) every channel alone can only
        // reach its own maximum, so anything above it is a wrap.
        if (r > 31 || g > 63 || b > 31) ++outOfRange;
      }
    }
    const bool smoothOk = smoothCovered > 1000 && outOfRange == 0;
    printf("%-28s %s  %d px, %d out of range\n", "T5b smooth saturated colours",
           smoothOk ? "PASS" : "FAIL", smoothCovered, outOfRange);
    if (!smoothOk) ++gFailures;
  }

  // Save the frame as PPM for the band-height comparison.
  SavePPM(gFrame, out);

  if (gFailures) {
    printf("FAIL: %d case(s)\n", gFailures);
    return 1;
  }
  printf("OK: raster tests passed\n");
  return 0;
}
