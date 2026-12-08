#include "terrain.h"

#include <math.h>
#include <string.h>

#include "data/terrain_data.h"
#include "render/renderer.h"

namespace {
const Vec3 kLight = Vec3(-0.45f, -0.35f, 0.82f).Normalised();

inline uint16_t Shade(uint16_t base, const Vec3& n) {
  const float d = 0.35f + 0.65f * Maximum(0.0f, n.Dot(kLight));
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
                     uint16_t fogColour) const {
  // Mesh at the heightmap's own resolution (finer cells would only interpolate).
  const float cell = cellSize_;
  const int half = (int)(radius / cell);
  if (half < 2) return;
  const int side = 2 * half + 1;
  if (side > 26 || (int)(side * side) > Renderer::MAX_VERTS - 128) return;

  const float x0 = focus.x - half * cell;
  const float y0 = focus.y - half * cell;

  static int16_t idx[26 * 26];
  static float hs[26 * 26];
  for (int j = 0; j != side; ++j) {
    for (int i = 0; i != side; ++i) {
      const float x = x0 + i * cell;
      const float y = y0 + j * cell;
      const float h = Height(x, y);
      hs[j * side + i] = h;
      idx[j * side + i] = (int16_t)r.AddVertex(Vec3(x, y, h));
    }
  }
  // Smooth normal at a grid corner, from the neighbouring heights (no storage).
  auto cornerNormal = [&](int i, int j) {
    const int i0 = i > 0 ? i - 1 : i, i1 = i + 1 < side ? i + 1 : i;
    const int j0 = j > 0 ? j - 1 : j, j1 = j + 1 < side ? j + 1 : j;
    const float gx = (hs[j * side + i1] - hs[j * side + i0]) / ((i1 - i0) * cell);
    const float gy = (hs[j1 * side + i] - hs[j0 * side + i]) / ((j1 - j0) * cell);
    return Vec3(-gx, -gy, 1.0f).Normalised();
  };

  const uint16_t grass = RGB565(66, 112, 48);
  const uint16_t rock = RGB565(122, 112, 96);
  const uint16_t dry = RGB565(140, 128, 82);

  for (int j = 0; j + 1 < side; ++j) {
    for (int i = 0; i + 1 < side; ++i) {
      const int a = idx[j * side + i], b = idx[j * side + i + 1];
      const int c = idx[(j + 1) * side + i + 1], d = idx[(j + 1) * side + i];
      const float h00 = hs[j * side + i], h10 = hs[j * side + i + 1];
      const float h01 = hs[(j + 1) * side + i], h11 = hs[(j + 1) * side + i + 1];
      const float hAvg = 0.25f * (h00 + h10 + h01 + h11);
      // Smoothed normal: the average of the four corner normals.
      const Vec3 n =
          (cornerNormal(i, j) + cornerNormal(i + 1, j) + cornerNormal(i + 1, j + 1) +
           cornerNormal(i, j + 1))
              .Normalised();
      const float slope = 1.0f - n.z;
      uint16_t base = Mix565(grass, dry, ClampToRange(hAvg / 55.0f, 0.0f, 1.0f));
      base = Mix565(base, rock, ClampToRange(slope * 6.0f, 0.0f, 1.0f));
      uint16_t colour = Shade(base, n);
      // Fog towards the horizon so the edge of the grid fades into the sky.
      const Vec3 centre(x0 + (i + 0.5f) * cell, y0 + (j + 0.5f) * cell, hAvg);
      const float dist = (centre - cam.pos).Length();
      colour = Mix565(colour, fogColour, ClampToRange((dist - 60.0f) / 240.0f, 0.0f, 0.85f));
      r.AddTriangle(a, b, c, colour);
      r.AddTriangle(a, c, d, colour);
    }
  }
}
