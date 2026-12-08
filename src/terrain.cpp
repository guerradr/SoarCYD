#include "terrain.h"

#include <math.h>
#include <string.h>

#include "data/terrain_data.h"
#include "render/renderer.h"

namespace {
const Vec3 kLight = Vec3(-0.45f, -0.35f, 0.82f).Normalised();

inline uint16_t Shade(uint16_t base, const Vec3& n, float contour) {
  const float d = (0.3f + 0.9f * Maximum(0.0f, n.Dot(kLight))) * (0.88f + 0.12f * contour);
  return ScaleColour(base, d);
}

inline uint16_t Mix565(uint16_t a, uint16_t b, float t) {
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  const int ar = (a >> 11) & 0x1F, ag = (a >> 5) & 0x3F, ab = a & 0x1F;
  const int br = (b >> 11) & 0x1F, bg = (b >> 5) & 0x3F, bb = b & 0x1F;
  return (uint16_t)(((int)(ar + (br - ar) * t) << 11) | ((int)(ag + (bg - ag) * t) << 5) |
                    (int)(ab + (bb - ab) * t));
}
}  // namespace

//==============================================================================
void Terrain::LoadProcedural() {
  for (int j = 0; j != N; ++j) {
    for (int i = 0; i != N; ++i) {
      const float x = origin_.x + i * cellSize_;
      const float y = origin_.y + j * cellSize_;
      float h = 38.0f * expf(-(x * x * 0.0007f + y * y * 0.00016f));
      h += 5.0f * sinf(x * 0.055f) * cosf(y * 0.041f);
      h += 0.03f * y;
      if (h < -15.0f) h = -15.0f;
      h_[j * N + i] = (int16_t)(h * 100.0f);
    }
  }
}

//==============================================================================
void Terrain::LoadBaked() {
  cellSize_ = kTerrainCellSize;
  origin_ = Vec3(kTerrainOriginX, kTerrainOriginY, 0.0f);
  memcpy(h_, kTerrainHeights, sizeof(h_));
}

//==============================================================================
float Terrain::Height(float x, float y) const {
  const float gx = (x - origin_.x) / cellSize_;
  const float gy = (y - origin_.y) / cellSize_;
  int i = (int)floorf(gx);
  int j = (int)floorf(gy);
  if (i < 0) i = 0;
  if (j < 0) j = 0;
  if (i > N - 2) i = N - 2;
  if (j > N - 2) j = N - 2;
  const float fx = ClampToRange(gx - i, 0.0f, 1.0f);
  const float fy = ClampToRange(gy - j, 0.0f, 1.0f);
  const float h00 = h_[j * N + i] * 0.01f;
  const float h10 = h_[j * N + i + 1] * 0.01f;
  const float h01 = h_[(j + 1) * N + i] * 0.01f;
  const float h11 = h_[(j + 1) * N + i + 1] * 0.01f;
  const float a = h00 + (h10 - h00) * fx;
  const float b = h01 + (h11 - h01) * fx;
  return a + (b - a) * fy;
}

//==============================================================================
void Terrain::Render(Renderer& r, const Camera& cam, const Vec3& focus, float radius,
                     uint16_t fogColour, bool checkerDebug) const {
  // Two nested grids on the same square: a fine one near the glider and a
  // coarse one out to the fogged edge. Both are anchored to the world lattice,
  // so vertices stay put as the glider moves and the grid only re-centres a
  // whole cell at a time instead of swimming under the terrain every frame.
  const float baseCell = cellSize_;      // heightmap resolution (10 m)
  const float coarse = baseCell * 2.0f;   // outer mesh step (20 m)
  const float fine = baseCell * 0.5f;     // inner mesh step (5 m)
  const float cx = floorf(focus.x / coarse) * coarse;
  const float cy = floorf(focus.y / coarse) * coarse;
  const int halfIn = 8;                   // inner grid: +-40 m
  const int halfOut = (int)(radius / coarse);  // outer grid: +-180 m
  if (halfOut < 2) return;
  const float innerR = halfIn * fine;

  static int16_t idx[26 * 26];
  static float hs[26 * 26];

  const uint16_t grass = RGB565(48, 96, 40);
  const uint16_t dry = RGB565(120, 100, 52);
  const uint16_t rock = RGB565(120, 110, 100);

  // Draws one square grid. `outer` marks the coarse one: its boundary ring is
  // levelled to the ring's average height so the horizon is a clean horizontal
  // line instead of a rhombus sawtooth, and cells fully inside the fine grid
  // are skipped to avoid overlapping surfaces.
  auto drawGrid = [&](float step, int half, bool outer) {
    const int side = 2 * half + 1;
    if (side > 26 || side * side > Renderer::MAX_VERTS - 128) return;
    const float x0 = cx - half * step;
    const float y0 = cy - half * step;
    const float edgeR = half * step;

    for (int j = 0; j != side; ++j)
      for (int i = 0; i != side; ++i) hs[j * side + i] = Height(x0 + i * step, y0 + j * step);

    if (outer) {
      float ringSum = 0;
      int ringCount = 0;
      for (int j = 0; j != side; ++j) {
        for (int i = 0; i != side; ++i) {
          if (i == 0 || j == 0 || i == side - 1 || j == side - 1) {
            ringSum += hs[j * side + i];
            ++ringCount;
          }
        }
      }
      const float ringAvg = ringSum / (float)ringCount;
      for (int j = 0; j != side; ++j) {
        for (int i = 0; i != side; ++i) {
          const float ex = fabsf(x0 + i * step - cx) / edgeR;
          const float ey = fabsf(y0 + j * step - cy) / edgeR;
          const float t = ClampToRange((Maximum(ex, ey) - 0.85f) / 0.15f, 0.0f, 1.0f);
          hs[j * side + i] += (ringAvg - hs[j * side + i]) * t;
        }
      }
    }

    for (int j = 0; j != side; ++j) {
      for (int i = 0; i != side; ++i) {
        idx[j * side + i] = (int16_t)r.AddVertex(
            Vec3(x0 + i * step, y0 + j * step, hs[j * side + i]));
      }
    }

    // Smooth normal at a grid corner, from the neighbouring heights (no
    // storage). +-2 cells of central difference: a wider stencil than the raw
    // heightmap grid, so the shading reads as a surface, not per-facet noise.
    auto cornerNormal = [&](int i, int j) {
      const int i0 = i > 1 ? i - 2 : i, i1 = i + 2 < side ? i + 2 : i;
      const int j0 = j > 1 ? j - 2 : j, j1 = j + 2 < side ? j + 2 : j;
      const float gx = (hs[j * side + i1] - hs[j * side + i0]) / ((i1 - i0) * step);
      const float gy = (hs[j1 * side + i] - hs[j0 * side + i]) / ((j1 - j0) * step);
      return Vec3(-gx, -gy, 1.0f).Normalised();
    };

    // Per-vertex colour: height and slope shading, contour bands, distance fog.
    for (int j = 0; j != side; ++j) {
      for (int i = 0; i != side; ++i) {
        const Vec3 n = cornerNormal(i, j);
        const float h = hs[j * side + i];
        const float slope = 1.0f - n.z;
        uint16_t base = Mix565(grass, dry, ClampToRange(h / 55.0f, 0.0f, 1.0f));
        base = Mix565(base, rock, ClampToRange(slope * 6.0f, 0.0f, 1.0f));
        // Contour bands every 10 m: an up/down cue that survives weak contrast.
        const float band = h / 10.0f;
        const float frac = band - floorf(band);
        const float contour = 1.0f - fabsf(frac - 0.5f) * 2.0f;
        uint16_t colour = Shade(base, n, contour);
        const Vec3 wp(x0 + i * step, y0 + j * step, h);
        const float dist = (wp - cam.pos).Length();
        const float fog = ClampToRange((dist - 60.0f) / 140.0f, 0.0f, 0.55f);
        colour = Mix565(colour, fogColour, fog);
        r.SetVertexColour(idx[j * side + i], colour);
      }
    }

    // Debug: alternate bright colours per grid cell, so holes in the surface
    // are obvious at a glance on the real panel (serial command G toggles it).
    const uint16_t checkA = RGB565(255, 0, 255);
    const uint16_t checkB = RGB565(0, 255, 0);
    for (int j = 0; j + 1 < side; ++j) {
      for (int i = 0; i + 1 < side; ++i) {
        if (outer) {
          const float xa = fabsf(x0 + i * step - cx), xb = fabsf(x0 + (i + 1) * step - cx);
          const float ya = fabsf(y0 + j * step - cy), yb = fabsf(y0 + (j + 1) * step - cy);
          if (Maximum(xa, xb) < innerR && Maximum(ya, yb) < innerR) continue;
        }
        const int a = idx[j * side + i], b = idx[j * side + i + 1];
        const int c = idx[(j + 1) * side + i + 1], d = idx[(j + 1) * side + i];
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
  };

  drawGrid(fine, halfIn, false);
  drawGrid(coarse, halfOut, true);
}
