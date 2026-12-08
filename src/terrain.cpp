#include "terrain.h"

#include <math.h>

#include "render/renderer.h"

namespace {
// --- The hill -------------------------------------------------------------
// An elongated Gaussian ridge: steep windward face in x (max slope ~39
// degrees), long ridge in y so it can be soared along. In metres.
const float kHillHeight = 70.0f;
const float kScaleX = 75.0f;
const float kScaleY = 350.0f;

// The mesh: big smooth facets over the hill, nothing near the pixel scale.
const int kMeshSide = 13;
const float kMeshStep = 30.0f;

const Vec3 kLight = Vec3(0.5f, -0.3f, 0.8f).Normalised();
// Where the sun is DRAWN. The chase camera looks 15 degrees down through a 51
// degree lens, so the top of the screen is only ~11 degrees above the horizon:
// a physically high sun would never be on screen. This is a low morning sun,
// offset from the shading light (kLight) so it stays in frame at launch.
const Vec3 kSunDir = Vec3(0.17235f, 0.97747f, 0.12187f);  // azimuth 80, elevation 7
const uint16_t kValley = RGB565(95, 135, 65);
const uint16_t kRidge = RGB565(32, 72, 36);
const uint16_t kTree = RGB565(22, 48, 22);

inline float HillHeight(float x, float y) {
  return kHillHeight *
         expf(-(x * x / (kScaleX * kScaleX) + y * y / (kScaleY * kScaleY)));
}

inline void HillGradient(float x, float y, float* gx, float* gy) {
  const float h = HillHeight(x, y);
  *gx = h * (-2.0f * x / (kScaleX * kScaleX));
  *gy = h * (-2.0f * y / (kScaleY * kScaleY));
}

inline uint16_t Mix565(uint16_t a, uint16_t b, float t) {
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  const int ar = (a >> 11) & 0x1F, ag = (a >> 5) & 0x3F, ab = a & 0x1F;
  const int br = (b >> 11) & 0x1F, bg = (b >> 5) & 0x3F, bb = b & 0x1F;
  return (uint16_t)(((int)(ar + (br - ar) * t) << 11) | ((int)(ag + (bg - ag) * t) << 5) |
                    (int)(ab + (bb - ab) * t));
}

// A sun billboard far along the sun direction: real 3D triangles, so the
// depth buffer lets terrain occlude it. The glow is drawn as concentric
// annuli rather than overlapping discs: the depth buffer only resolves about
// 11 m at this distance, so stacked coplanar discs would z-fight.
void DrawSun(Renderer& r, const Camera& cam) {
  const Vec3 centre = cam.pos + kSunDir * 420.0f;
  const Vec3 sr(cam.view.r0.x, cam.view.r0.y, cam.view.r0.z);
  const Vec3 su(cam.view.r1.x, cam.view.r1.y, cam.view.r1.z);
  static const float kRad[3] = {30.0f, 18.0f, 9.0f};  // outer radius per band
  static const uint16_t kCol[3] = {RGB565(96, 130, 190), RGB565(210, 190, 120),
                                   RGB565(255, 244, 190)};
  const int kSeg = 6;
  for (int k = 0; k != 3; ++k) {
    const float ro = kRad[k];
    const float ri = (k == 2) ? 0.0f : kRad[k + 1];
    int outer[kSeg];
    for (int i = 0; i != kSeg; ++i) {
      const float ang = i * 6.2831853f / kSeg;
      outer[i] = r.AddVertex(centre + sr * (cosf(ang) * ro) + su * (sinf(ang) * ro));
    }
    if (ri <= 0.0f) {
      const int ci = r.AddVertex(centre);
      for (int i = 0; i != kSeg; ++i)
        r.AddTriangle(ci, outer[i], outer[(i + 1) % kSeg], kCol[k]);
      continue;
    }
    int inner[kSeg];
    for (int i = 0; i != kSeg; ++i) {
      const float ang = i * 6.2831853f / kSeg;
      inner[i] = r.AddVertex(centre + sr * (cosf(ang) * ri) + su * (sinf(ang) * ri));
    }
    for (int i = 0; i != kSeg; ++i) {
      const int j = (i + 1) % kSeg;
      r.AddTriangle(inner[i], inner[j], outer[j], kCol[k]);
      r.AddTriangle(inner[i], outer[j], outer[i], kCol[k]);
    }
  }
}

// Colours one mesh vertex from the analytic surface and adds it.
int AddHillVertex(Renderer& r, const Camera& cam, uint16_t fogColour, float x, float y) {
  const float h = HillHeight(x, y);
  float gx, gy;
  HillGradient(x, y, &gx, &gy);
  const Vec3 n = Vec3(-gx, -gy, 1.0f).Normalised();
  const int vi = r.AddVertex(Vec3(x, y, h));

  uint16_t base = Mix565(kValley, kRidge, ClampToRange(h / kHillHeight, 0.0f, 1.0f));
  base = ScaleColour(base, 0.35f + 0.85f * Maximum(0.0f, n.Dot(kLight)));
  const float dist = (Vec3(x, y, h) - cam.pos).Length();
  float fog = ClampToRange((dist - 40.0f) / 160.0f, 0.0f, 0.6f);
  // Fade the outermost ring into the haze so the mesh boundary is invisible.
  const float edgeT = Maximum(fabsf(x), fabsf(y)) / (0.5f * (kMeshSide - 1) * kMeshStep);
  fog = Maximum(fog, ClampToRange((edgeT - 0.85f) / 0.15f, 0.0f, 1.0f));
  r.SetVertexColour(vi, Mix565(base, fogColour, fog));
  return vi;
}
}  // namespace

//==============================================================================
float Terrain::Height(float x, float y) const { return HillHeight(x, y); }

//==============================================================================
void Terrain::Gradient(float x, float y, float* gx, float* gy) const {
  HillGradient(x, y, gx, gy);
}

//==============================================================================
void Terrain::LaunchSite(Vec3* pos, Vec3* uphill) const {
  // Steepest point of the windward face: x = scale/sqrt(2), on the ridge line.
  const float x = kScaleX * 0.70710678f;
  pos->x = x;
  pos->y = 0.0f;
  pos->z = HillHeight(x, 0.0f);
  float gx, gy;
  HillGradient(x, 0.0f, &gx, &gy);
  *uphill = Vec3(-gx, -gy, 0.0f).Normalised();
}

//==============================================================================
void Terrain::Render(Renderer& r, const Camera& cam, uint16_t fogColour,
                     bool checkerDebug) const {
  static int16_t idx[kMeshSide * kMeshSide];
  const float x0 = -0.5f * (kMeshSide - 1) * kMeshStep;
  const float y0 = x0;
  for (int j = 0; j != kMeshSide; ++j) {
    for (int i = 0; i != kMeshSide; ++i) {
      idx[j * kMeshSide + i] = (int16_t)AddHillVertex(
          r, cam, fogColour, x0 + i * kMeshStep, y0 + j * kMeshStep);
    }
  }

  // Debug: alternate bright colours per mesh cell (serial command G).
  const uint16_t checkA = RGB565(255, 0, 255);
  const uint16_t checkB = RGB565(0, 255, 0);
  for (int j = 0; j + 1 < kMeshSide; ++j) {
    for (int i = 0; i + 1 < kMeshSide; ++i) {
      const int a = idx[j * kMeshSide + i], b = idx[j * kMeshSide + i + 1];
      const int c = idx[(j + 1) * kMeshSide + i + 1], d = idx[(j + 1) * kMeshSide + i];
      if (checkerDebug) {
        const uint16_t col = ((i + j) & 1) ? checkA : checkB;
        r.AddTriangle(a, b, c, col);
        r.AddTriangle(a, c, d, col);
      } else {
        r.AddTriangleSmooth(a, b, c);
        r.AddTriangleSmooth(a, c, d);
      }
    }
  }

  // A few trees as upright billboards: fixed landmarks give speed and height
  // cues against an otherwise smooth slope.
  static const float kTrees[][2] = {{90, -140}, {70, -60}, {105, 20},
                                    {80, 100},  {120, 150}, {60, 170}};
  const Vec3 right = Vec3(cam.view.r0.x, cam.view.r0.y, 0.0f).Normalised();
  for (int k = 0; k != 6; ++k) {
    const float tx = kTrees[k][0], ty = kTrees[k][1];
    const float th = HillHeight(tx, ty);
    const float w = 2.5f, ht = 9.0f;
    const int i0 = r.AddVertex(Vec3(tx - right.x * w, ty - right.y * w, th));
    const int i1 = r.AddVertex(Vec3(tx + right.x * w, ty + right.y * w, th));
    const int i2 = r.AddVertex(Vec3(tx, ty, th + ht));
    r.AddTriangle(i0, i1, i2, kTree);
  }

  DrawSun(r, cam);
}
