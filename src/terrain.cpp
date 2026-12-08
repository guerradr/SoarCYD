#include "terrain.h"

#include <math.h>
#include <string.h>

#include "data/terrain_data.h"
#include "render/renderer.h"

namespace {
const Vec3 kLight = Vec3(-0.45f, -0.35f, 0.82f).Normalised();

inline uint16_t Shade(uint16_t base, const Vec3& n) {
  const float d = 0.3f + 0.9f * Maximum(0.0f, n.Dot(kLight));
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

// Bilinear height plus the local gradient, from the same four grid samples.
float SampleHeight(const Terrain& t, float x, float y, float* gx, float* gy) {
  const int N = Terrain::N;
  const int16_t* h = t.Raw();
  const Vec3 o = t.Origin();
  const float cs = t.CellSize();
  const float px = (x - o.x) / cs, py = (y - o.y) / cs;
  int i = (int)floorf(px);
  int j = (int)floorf(py);
  if (i < 0) i = 0;
  if (j < 0) j = 0;
  if (i > N - 2) i = N - 2;
  if (j > N - 2) j = N - 2;
  const float fx = ClampToRange(px - i, 0.0f, 1.0f);
  const float fy = ClampToRange(py - j, 0.0f, 1.0f);
  const float h00 = h[j * N + i] * 0.01f, h10 = h[j * N + i + 1] * 0.01f;
  const float h01 = h[(j + 1) * N + i] * 0.01f, h11 = h[(j + 1) * N + i + 1] * 0.01f;
  const float a = h00 + (h10 - h00) * fx;
  const float b = h01 + (h11 - h01) * fx;
  if (gx) *gx = ((h10 - h00) * (1.0f - fy) + (h11 - h01) * fy) / cs;
  if (gy) *gy = ((h01 - h00) * (1.0f - fx) + (h11 - h10) * fx) / cs;
  return a + (b - a) * fy;
}

// Per-column march state for one frame, shared across the band calls.
struct ColumnTerrain {
  const Terrain* terrain;
  Vec3 camPos;
  float camZ;
  float focal;
  float sinPitch, cosPitch;
  Vec3 heading, right;
  uint16_t fogColour;
  bool checker;
  float maxDist;
  float dist[SCR_W];   // current march distance per column
  int16_t yTop[SCR_W];  // topmost row already covered per column
};

ColumnTerrain gColumns;

// The heightfield raycaster: marches each column from near to far, drawing a
// vertical span whenever a ground sample projects above everything drawn so
// far. The ground comes out solid by construction - no triangles, no seams,
// no LOD boundary. Called once per band, bottom band first.
void DrawTerrainBand(int bandY, int bandH, uint16_t* colourBuf, uint16_t* depthBuf, void* ctx) {
  ColumnTerrain& st = *(ColumnTerrain*)ctx;
  const int bandBot = bandY + bandH;
  if (bandY + bandH >= SCR_H) {
    for (int x = 0; x != SCR_W; ++x) {
      st.dist[x] = 0.6f;
      st.yTop[x] = SCR_H;
    }
  }

  const float focal = st.focal, sinP = st.sinPitch, cosP = st.cosPitch;
  const uint16_t grass = RGB565(48, 96, 40);
  const uint16_t dry = RGB565(120, 100, 52);
  const uint16_t rock = RGB565(120, 110, 100);

  for (int x = 0; x != SCR_W; ++x) {
    const float t = ((float)x + 0.5f - SCR_W * 0.5f) / focal;
    const float vx = st.heading.x + st.right.x * t;
    const float vy = st.heading.y + st.right.y * t;
    float s = st.dist[x];
    int yTop = st.yTop[x];
    int n = 0;
    while (s < st.maxDist && yTop > bandY) {
      const float wx = st.camPos.x + vx * s;
      const float wy = st.camPos.y + vy * s;
      float gx, gy;
      const float hg = SampleHeight(*st.terrain, wx, wy, &gx, &gy);
      const float dz = hg - st.camZ;
      const float zview = cosP * s - sinP * dz;
      if (zview > 0.3f) {
        const float yview = sinP * s + cosP * dz;
        int ys = (int)(SCR_H * 0.5f - focal * yview / zview);
        if (ys < 0) ys = 0;
        if (ys < yTop) {
          uint16_t c;
          if (st.checker) {
            c = (n & 1) ? RGB565(255, 0, 255) : RGB565(0, 255, 0);
          } else {
            const Vec3 normal = Vec3(-gx, -gy, 1.0f).Normalised();
            uint16_t base = Mix565(grass, dry, ClampToRange(hg / 55.0f, 0.0f, 1.0f));
            base = Mix565(base, rock, ClampToRange((1.0f - normal.z) * 6.0f, 0.0f, 1.0f));
            c = Shade(base, normal);
            c = Mix565(c, st.fogColour, ClampToRange((zview - 40.0f) / 140.0f, 0.0f, 0.55f));
          }
          const uint16_t d16 = (uint16_t)ClampToRange(16384.0f / zview, 0.0f, 65535.0f);
          int y0 = ys > bandY ? ys : bandY;
          const int y1 = yTop < bandBot ? yTop : bandBot;
          for (int y = y0; y < y1; ++y) {
            colourBuf[(y - bandY) * SCR_W + x] = c;
            depthBuf[(y - bandY) * SCR_W + x] = d16;
          }
          // Leave the part above this band for the next band call.
          yTop = ys > bandY ? ys : bandY;
        }
      }
      s += 0.4f + s * 0.03f;
      ++n;
    }
    st.dist[x] = s;
    st.yTop[x] = (int16_t)yTop;
  }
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
float Terrain::Height(float x, float y) const { return SampleHeight(*this, x, y, nullptr, nullptr); }

//==============================================================================
void Terrain::Render(Renderer& r, const Camera& cam, const Vec3& focus, float radius,
                     uint16_t fogColour, bool checkerDebug) const {
  (void)focus;
  ColumnTerrain& st = gColumns;
  st.terrain = this;
  st.camPos = cam.pos;
  st.camZ = cam.pos.z;
  st.focal = (SCR_H * 0.5f) / tanf(cam.fovY * 0.5f);
  // Camera pitch below horizontal, and the horizontal heading / screen right.
  st.sinPitch = -cam.forward.z;
  st.cosPitch = sqrtf(Maximum(0.0f, 1.0f - st.sinPitch * st.sinPitch));
  st.heading = Vec3(cam.view.r2.x, cam.view.r2.y, 0.0f).Normalised();
  st.right = Vec3(cam.view.r0.x, cam.view.r0.y, 0.0f).Normalised();
  st.maxDist = radius;
  st.fogColour = fogColour;
  st.checker = checkerDebug;
  r.SetBackgroundSpans(DrawTerrainBand, &st);
}
