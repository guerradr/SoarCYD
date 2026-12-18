#include "terrain.h"

#include <math.h>
#include <stdio.h>

#include "data/ds_heightmap.h"
#include "data/flatland_heightmap.h"
#include "render/renderer.h"
#include "sim/fast_math.h"

namespace {
// --- The hills ------------------------------------------------------------
// Every site is an elongated Gaussian ridge: a steep windward face in x (35 to
// 49 degrees depending on the site), a long ridge in y so it can be soared
// along. In metres. Alpine is tall with snow, Coastal is low and wide with
// plenty of trees. The launch code finds the steepest point, so each one works
// as-is.

const Vec3 kLight = Vec3(0.5f, -0.3f, 0.8f).Normalised();
// Where the sun is DRAWN. The chase camera looks 15 degrees down through a 51
// degree lens, so the top of the screen is only ~11 degrees above the horizon:
// a physically high sun would never be on screen. This is a low morning sun,
// offset from the shading light (kLight) so it stays in frame at launch. The
// analytic sites throw into the wind, which is +x (azimuth 0), so the sun sits
// 10 degrees to the right of that throw.
const Vec3 kSunDir = Vec3(0.97747f, 0.17235f, 0.12187f);  // azimuth 10, elevation 7

// The mesh: big smooth facets over the hill, nothing near the pixel scale.
// v0.42 item 4: 14x14 vertices over the same world extent (denser grid, step
// scaled by 12/13) gives smoother silhouettes and gully colour while keeping
// the horizon/rim extent identical to the 13x13 mesh. 17x17 and 15x15 cost too
// much raster on Mountains, so the smallest useful densification was chosen.
const int kMeshSide = 14;
const float kMeshStepScale = 12.0f / (float)(kMeshSide - 1);

// Trees as fixed landmarks: they give speed and height cues against an
// otherwise smooth slope.
struct TreeSet {
  const float (*pos)[2];
  int count;
  float height;
};

const float kMeadowTrees[][2] = {{90, -140}, {70, -60}, {105, 20},
                                 {80, 100},  {120, 150}, {60, 170}};
const float kAlpineTrees[][2] = {{52, -180}, {44, -90}, {70, -10},
                                 {56, 70},   {84, 150}, {40, 210}};
const float kCoastTrees[][2] = {{110, -120}, {86, -40}, {120, 40}, {96, 110},
                                {130, 160},  {70, 40},  {105, -160}};
// The flat field: trees spread round the launch, since a level site gives the
// eye nothing else to judge height and speed against.
const float kFieldTrees[][2] = {{70, -90}, {110, 30}, {-80, 60}, {40, 140},
                                {-120, -40}, {150, 120}};

static const TerrainStyle kStyles[7] = {
    // name       h    scaleX scaleY step  valley              ridge
    //                                                          tree                peak
    {"Meadow", 70.0f, 75.0f, 350.0f, 30.0f, 25.0f,
     RGB565(95, 135, 65), RGB565(32, 72, 36), RGB565(22, 48, 22),
     RGB565(32, 72, 36), 1.01f,
     RGB565(38, 92, 176), RGB565(176, 206, 232), RGB565(125, 140, 125)},

    {"Alpine", 100.0f, 75.0f, 420.0f, 40.0f, 25.0f,
     RGB565(84, 124, 72), RGB565(46, 70, 52), RGB565(18, 44, 26),
     RGB565(232, 238, 245), 0.70f,
     RGB565(26, 72, 158), RGB565(168, 202, 234), RGB565(132, 148, 150)},

    {"Coast", 48.0f, 82.0f, 260.0f, 26.0f, 25.0f,
     RGB565(122, 148, 86), RGB565(78, 112, 58), RGB565(26, 52, 28),
     RGB565(78, 112, 58), 1.01f,
     RGB565(58, 116, 190), RGB565(196, 220, 238), RGB565(150, 160, 150)},

    // A flat field with a panorama backdrop: no ridge, so the only lift is the
    // thermal field. Height 0 makes the analytic hill a plain plane.
    {"Field", 0.0f, 75.0f, 350.0f, 40.0f, 25.0f,
     RGB565(96, 132, 76), RGB565(88, 122, 70), RGB565(30, 56, 30),
     RGB565(88, 122, 70), 1.01f,
     RGB565(84, 132, 196), RGB565(186, 208, 232), RGB565(160, 176, 168), 1, true, false},

    // The dynamic-soaring mountain: a steep, tall ridge with a sharp crest. The
    // backdrop is PicaSim's own Mountains panorama, baked from its heightfield
    // (src/data/mountains_panorama.h). The wind is shear-graded and the lee
    // sinks, so a lap behind the crest can be flown for energy.
    {"Mountains", 150.0f, 45.0f, 520.0f, 30.0f, 45.0f,
     RGB565(86, 112, 88), RGB565(120, 118, 112), RGB565(24, 42, 28),
     RGB565(236, 240, 246), 0.55f,
     RGB565(32, 76, 160), RGB565(182, 208, 236), RGB565(138, 150, 158), 2, false, true},

    // PicaSim's MountainsDynamicSoaring panorama as a true photofield: the
    // backdrop is the photographic cubemap (src/data/ds_panorama.h), the ground
    // is PicaSim's own panorama heightfield (src/data/ds_heightmap.h) - the
    // photograph's valley, which is also what the glider collides with - and
    // Flight is from the pilot's eye only: the photo was taken from one point.
    // The photo is rotated -90 degrees against the heightfield (Skybox::SetOffset
    // in PicaSim, confirmed by tools/photo_align.py).
    // launchAgl 0: PicaSim puts the aeroplane at the observer camera position,
    // which on this site is the pilot eye on the ground.  Releasing it 8 m
    // higher made the fixed eye stare up at the sky while the lens tracked it.
    {"MtnPhoto", 0.0f, 75.0f, 350.0f, 40.0f, 0.0f,
     RGB565(96, 132, 76), RGB565(88, 122, 70), RGB565(30, 56, 30),
     RGB565(88, 122, 70), 1.01f,
     RGB565(84, 132, 196), RGB565(186, 208, 232), RGB565(160, 176, 168), 3, false, false,
     true, true, -45.0f, -1.5707963f},

    // PicaSim's Flatland panorama: the six /1 cubemap faces resampled to a
    // 512x256 palette strip (src/data/flatland_panorama.h), collided against
    // its own 513x513 heightfield (src/data/flatland_heightmap.h). Like
    // MtnPhoto it is flown from the photograph's camera point only. Panorama.xml
    // gives windBearing 0 (due north); 360 is the same bearing and avoids the
    // TerrainStyle 0 = "derive from the slope" sentinel. Its camera is 1.8 m
    // above the flat launch plateau, so launchAgl stays 0: the glider starts at
    // the photographed camera point, exactly as PicaSim places it.
    {"Flatland", 0.0f, 75.0f, 350.0f, 40.0f, 0.0f,
     RGB565(104, 136, 82), RGB565(90, 120, 72), RGB565(30, 56, 30),
     RGB565(90, 120, 72), 1.01f,
     RGB565(70, 128, 200), RGB565(190, 214, 236), RGB565(150, 172, 168), 4, true, false,
     true, true, 360.0f, -1.5707963f},
};

static const TreeSet kTreeSets[7] = {
    {kMeadowTrees, 6, 9.0f},
    {kAlpineTrees, 6, 12.0f},
    {kCoastTrees, 7, 7.0f},
    {kFieldTrees, 6, 11.0f},
    {kAlpineTrees, 6, 12.0f},
    // The photofield's own photograph has the trees: nothing is drawn over it.
    {kMeadowTrees, 0, 9.0f},
    {kMeadowTrees, 0, 9.0f},
};

inline float RidgeHeight(const TerrainStyle& s, float x, float y) {
  return s.height * expf(-(x * x / (s.scaleX * s.scaleX) + y * y / (s.scaleY * s.scaleY)));
}

inline void RidgeGradient(const TerrainStyle& s, float x, float y, float* gx, float* gy) {
  const float h = RidgeHeight(s, x, y);
  *gx = h * (-2.0f * x / (s.scaleX * s.scaleX));
  *gy = h * (-2.0f * y / (s.scaleY * s.scaleY));
}

// PicaSim's panorama heightfields (Mountains and Flatland), baked to one sample
// per 20 m by tools/bake_heightfield.py. Each header carries its own z offset
// and plain height; both grids are 129^2 at 20 m, origin at (-1280,-1280).
struct HeightfieldView {
  const uint16_t* cells;
  float zOffset;
  float plainHeight;
};

inline HeightfieldView HeightfieldFor(const TerrainStyle& st) {
  static_assert(pica_ds_height::kSize == pica_flatland_height::kSize &&
                    pica_ds_height::kDx == pica_flatland_height::kDx &&
                    pica_ds_height::kOrigin == pica_flatland_height::kOrigin,
                "heightfields must share the baked grid");
  if (st.photo == 4) {
    return {&pica_flatland_height::kCells[0], pica_flatland_height::kZOffset,
            pica_flatland_height::kPlainHeight};
  }
  return {&pica_ds_height::kCells[0], pica_ds_height::kZOffset,
          pica_ds_height::kPlainHeight};
}

inline float HeightfieldHeight(const TerrainStyle& st, float x, float y) {
  using namespace pica_ds_height;
  const HeightfieldView h = HeightfieldFor(st);
  const float f = (x - kOrigin) / kDx;
  const float g = (y - kOrigin) / kDx;
  // Off the data the ground is the plain. The bake fades the border to the
  // plain, so this continues the surface instead of ending it in a cliff.
  if (!(f >= 0.0f && g >= 0.0f && f <= (float)(kSize - 1) && g <= (float)(kSize - 1))) {
    return h.plainHeight;
  }
  const int x0 = (int)f, y0 = (int)g;
  const int x1 = x0 + 1 < kSize ? x0 + 1 : x0;
  const int y1 = y0 + 1 < kSize ? y0 + 1 : y0;
  const float fx = f - (float)x0, fy = g - (float)y0;
  const float a = (float)h.cells[y0 * kSize + x0];
  const float b = (float)h.cells[y0 * kSize + x1];
  const float c = (float)h.cells[y1 * kSize + x0];
  const float d = (float)h.cells[y1 * kSize + x1];
  const float z = h.zOffset + (a * (1 - fx) * (1 - fy) + b * fx * (1 - fy) +
                               c * (1 - fx) * fy + d * fx * fy) / 10.0f;
  return z > h.plainHeight ? z : h.plainHeight;
}

// Height of a heightfield node, clamped to the scene's plain height.
inline float HeightfieldNode(const TerrainStyle& st, int i, int j) {
  using namespace pica_ds_height;
  const HeightfieldView h = HeightfieldFor(st);
  const float z = h.zOffset + (float)h.cells[j * kSize + i] / 10.0f;
  return z > h.plainHeight ? z : h.plainHeight;
}

// Depth-only occluder for a heightfield photofield. The photograph has no
// ground geometry, so without this the glider (and its shadow) composites over
// photographed hills even when the heightfield is in front of it. Cells inside
// a 500 m circle around the eye and the view frustum are added as depth-only
// triangles; the renderer rasterises them before the colour triangles and
// never writes their colour, so the photo pixels are untouched.
//
// 500 m is the largest radius that stays inside the renderer's 1300-vertex /
// 1400-triangle batch on every heading (measured worst case ~462 cells, 924
// triangles). Beyond it the model is a couple of pixels across; the v0.39
// frame-budget pass can add a coarser ring if the silhouette needs it.
void AddPhotoOccluder(Renderer& r, const Camera& cam, const TerrainStyle& st) {
  using namespace pica_ds_height;
  const float kRadius = 500.0f;
  const int lastCell = kSize - 2;
  const float camx = cam.pos.x, camy = cam.pos.y, camz = cam.pos.z;
  const float tanY = tanf(cam.fovY * 0.5f);
  const float tanX = tanY * ((float)SCR_W / (float)SCR_H);
  // Restrict the grid scan to a conservative visible region instead of the
  // whole 2500-cell 500 m square: the view wedge (or full circle when the
  // camera is steep/wide), plus a 40 m square around the eye for near cells
  // (a 15 m cell's angular half-width is covered by the 0.40 rad margin).
  float xmin = camx - kRadius, xmax = camx + kRadius;
  float ymin = camy - kRadius, ymax = camy + kRadius;
  const float flen = sqrtf(cam.forward.x * cam.forward.x + cam.forward.y * cam.forward.y);
  if (flen >= 0.05f) {
    const float dmin = flen - tanY * fabsf(cam.forward.z);
    if (dmin > 0.03f) {
      const float halfAz = atan2f(tanX, dmin) + 0.40f;
      if (halfAz <= 1.50f) {
        const float yaw = atan2f(cam.forward.y, cam.forward.x);
        xmin = camx - 40.0f;
        xmax = camx + 40.0f;
        ymin = camy - 40.0f;
        ymax = camy + 40.0f;
        for (int k = 0; k != 2; ++k) {
          const float a = yaw + (k == 0 ? -halfAz : halfAz);
          const float ex = camx + kRadius * cosf(a), ey = camy + kRadius * sinf(a);
          xmin = Minimum(xmin, ex);
          xmax = Maximum(xmax, ex);
          ymin = Minimum(ymin, ey);
          ymax = Maximum(ymax, ey);
        }
        for (int k = 0; k != 4; ++k) {
          const float a = k * 1.57079633f;
          float d = a - yaw;
          while (d > 3.14159265f) d -= 6.2831853f;
          while (d < -3.14159265f) d += 6.2831853f;
          if (fabsf(d) <= halfAz) {
            const float ex = camx + kRadius * cosf(a), ey = camy + kRadius * sinf(a);
            xmin = Minimum(xmin, ex);
            xmax = Maximum(xmax, ex);
            ymin = Minimum(ymin, ey);
            ymax = Maximum(ymax, ey);
          }
        }
      }
    }
  }
  int i0 = (int)floorf((xmin - 15.0f - kOrigin) / kDx);
  int i1 = (int)ceilf((xmax + 15.0f - kOrigin) / kDx);
  int j0 = (int)floorf((ymin - 15.0f - kOrigin) / kDx);
  int j1 = (int)ceilf((ymax + 15.0f - kOrigin) / kDx);
  i0 = ClampToRange(i0, 0, lastCell);
  i1 = ClampToRange(i1, 0, lastCell);
  j0 = ClampToRange(j0, 0, lastCell);
  j1 = ClampToRange(j1, 0, lastCell);
  const int iNode1 = i1 + 1;
  const float r0x = cam.view.r0.x, r0y = cam.view.r0.y, r0z = cam.view.r0.z;
  const float r1x = cam.view.r1.x, r1y = cam.view.r1.y, r1z = cam.view.r1.z;
  const float r2x = cam.view.r2.x, r2y = cam.view.r2.y, r2z = cam.view.r2.z;
  const float reach = kRadius + 15.0f;
  const float reach2 = reach * reach;
  const float half = 0.5f * kDx;

  // Two rolling node-index rows: cells are visited in grid order, so a node is
  // shared by its right/down neighbours without a full 129x129 index map.
  static int16_t sRow[2][kSize];
  for (int i = i0; i <= iNode1; ++i) {
    sRow[0][i] = -1;
    sRow[1][i] = -1;
  }
  int cur = 0;
  for (int j = j0; j <= j1; ++j) {
    int16_t* meta = sRow[cur];
    int16_t* next = sRow[1 - cur];
    for (int i = i0; i <= iNode1; ++i) next[i] = -1;
    const float y0 = kOrigin + (float)j * kDx, y1 = y0 + kDx;
    for (int i = i0; i <= i1; ++i) {
      const float x0 = kOrigin + (float)i * kDx, x1 = x0 + kDx;
      const float ccx = 0.5f * (x0 + x1), ccy = 0.5f * (y0 + y1);
      const float dx = ccx - camx, dy = ccy - camy;
      if (dx * dx + dy * dy > reach2) continue;
      const float h00 = HeightfieldNode(st, i, j), h10 = HeightfieldNode(st, i + 1, j);
      const float h01 = HeightfieldNode(st, i, j + 1), h11 = HeightfieldNode(st, i + 1, j + 1);
      const float zmin = Minimum(h00, Minimum(h10, Minimum(h01, h11)));
      const float zmax = Maximum(h00, Maximum(h10, Maximum(h01, h11)));
      const float vcx = ccx - camx, vcy = ccy - camy, vcz = 0.5f * (zmin + zmax) - camz;
      const float vx = r0x * vcx + r0y * vcy + r0z * vcz;
      const float vy = r1x * vcx + r1y * vcy + r1z * vcz;
      const float vz = r2x * vcx + r2y * vcy + r2z * vcz;
      const float ez = 0.5f * (zmax - zmin);
      const float exv = fabsf(r0x) * half + fabsf(r0y) * half + fabsf(r0z) * ez;
      const float eyv = fabsf(r1x) * half + fabsf(r1y) * half + fabsf(r1z) * ez;
      const float ezv = fabsf(r2x) * half + fabsf(r2y) * half + fabsf(r2z) * ez;
      const float xminV = vx - exv, xmaxV = vx + exv;
      const float yminV = vy - eyv, ymaxV = vy + eyv;
      const float zminV = vz - ezv, zmaxV = vz + ezv;
      if (zmaxV < cam.nearZ) continue;                        // entirely behind eye
      if (xminV - tanX * zmaxV > 0.0f) continue;               // beyond right edge
      if (-xmaxV - tanX * zmaxV > 0.0f) continue;              // beyond left edge
      if (yminV - tanY * zmaxV > 0.0f) continue;               // beyond top
      if (-ymaxV - tanY * zmaxV > 0.0f) continue;              // beyond bottom
      int16_t& a = meta[i];
      if (a < 0) a = (int16_t)r.AddVertex(Vec3(x0, y0, h00));
      int16_t& b = meta[i + 1];
      if (b < 0) b = (int16_t)r.AddVertex(Vec3(x1, y0, h10));
      int16_t& c = next[i + 1];
      if (c < 0) c = (int16_t)r.AddVertex(Vec3(x1, y1, h11));
      int16_t& d = next[i];
      if (d < 0) d = (int16_t)r.AddVertex(Vec3(x0, y1, h01));
      r.AddDepthTriangle(a, b, c);
      r.AddDepthTriangle(a, c, d);
    }
    cur = 1 - cur;
  }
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
// depth buffer lets terrain occlude it. Three concentric DISCS, each a little
// further away than the one it sits behind, so they overlap by a metre and the
// depth test still resolves them in a fixed order.
//
// It used to be three annuli, which left one-pixel seams on the ring boundaries:
// adjacent triangles disagreeing by a fraction of a pixel let the sky through as
// vertical blue lines that flickered as the camera moved. Overlapping discs
// cannot crack, because the next disc is already painted underneath.
void DrawSun(Renderer& r, const Camera& cam) {
  const Vec3 sr(cam.view.r0.x, cam.view.r0.y, cam.view.r0.z);
  const Vec3 su(cam.view.r1.x, cam.view.r1.y, cam.view.r1.z);
  // Farthest (halo) first in distance as well as in draw order. The depth buffer
  // stores 1/z scaled by 16384, so at 420 m ONE unit is about 11 m: separating
  // the discs by 2 m put them all on the same integer depth, the core lost the
  // test against the mid disc (which is why mid-coloured specks appeared inside
  // the core) and the duplicate copy below was rejected outright. 11 m apart is
  // one unit, so 442 / 431 / 420 resolve cleanly.
  static const float kDist[3] = {442.0f, 431.0f, 420.0f};
  static const float kRad[3] = {30.0f, 20.0f, 10.5f};  // radii overlap by ~1.5 m
  static const uint16_t kCol[3] = {RGB565(96, 130, 190), RGB565(210, 190, 120),
                                   RGB565(255, 244, 190)};
  const int kSeg = 12;
  // Each disc is drawn twice, the second copy two pixels lower on screen. A fan
  // whose centre vertex lands near a pixel boundary can leave the single row
  // through that vertex uncovered - a one-pixel horizontal crack that wanders as
  // the camera moves, which is what the owner saw. The offset copy covers that
  // row, and its own cracked row is one the first copy already covered.
  const float focal = (SCR_H * 0.5f) / tanf(cam.fovY * 0.5f);
  for (int k = 2; k >= 0; --k) {  // halo first, then mid, then the core
    const Vec3 base = cam.pos + kSunDir * kDist[k];
    const float shift = 2.0f * kDist[k] / focal;  // two pixels, in metres
    // Offset diagonally: a horizontal crack needs a vertical offset and a
    // vertical seam (the fan has edges at 90 and 270 degrees) needs a sideways
    // one, so the copy moves two pixels down AND two across.
    for (int copy = 0; copy != 2; ++copy) {
      const Vec3 centre = base - su * (shift * copy) + sr * (shift * copy);
      const float ro = kRad[k];
      int outer[kSeg];
      for (int i = 0; i != kSeg; ++i) {
        const float ang = i * 6.2831853f / kSeg;
        outer[i] = r.AddVertex(centre + sr * (cosf(ang) * ro) + su * (sinf(ang) * ro));
      }
      const int ci = r.AddVertex(centre);
      for (int i = 0; i != kSeg; ++i)
        r.AddTriangle(ci, outer[i], outer[(i + 1) % kSeg], kCol[k]);
    }
  }

  // The fan meets at a single apex vertex, and the column through it can stay
  // uncovered for a pixel or two - the last of the vertical line the owner saw.
  // A small core-coloured patch over the centre closes it; nothing else is near
  // enough to be hidden by it.
  {
    const Vec3 centre = cam.pos + kSunDir * kDist[2];
    const float halfMetres = 2.0f * kDist[2] / focal;  // two pixels
    const int a = r.AddVertex(centre - sr * halfMetres - su * halfMetres);
    const int b = r.AddVertex(centre + sr * halfMetres - su * halfMetres);
    const int c2 = r.AddVertex(centre + sr * halfMetres + su * halfMetres);
    const int d = r.AddVertex(centre - sr * halfMetres + su * halfMetres);
    r.AddTriangle(a, b, c2, kCol[2]);
    r.AddTriangle(a, c2, d, kCol[2]);
  }
}

// Camera-independent base colour of a terrain vertex: height mix, peak/snow,
// warm patches and darker gullies, then sun shading. Evaluated only when the
// style changes and cached per mesh vertex, so the per-frame cost is unchanged.
uint16_t HillShadedColour(const TerrainStyle& st, float x, float y) {
  const float h = RidgeHeight(st, x, y);
  float gx, gy;
  RidgeGradient(st, x, y, &gx, &gy);
  const Vec3 n = Vec3(-gx, -gy, 1.0f).Normalised();

  // A flat site has height 0: dividing by it would give NaN and poison every
  // colour downstream.
  const float t = st.height > 0.5f ? ClampToRange(h / st.height, 0.0f, 1.0f) : 0.0f;
  uint16_t base = Mix565(st.valley, st.ridge, t);
  // v0.42 item 1: broad sunlit/dry patches and cooler gully streaks across
  // the slope. Both are smooth functions of world x/y so neighbouring vertices
  // blend through Gouraud interpolation instead of showing hard blobs.
  const float patch = 0.5f + 0.5f * sinf(x * 0.052f + 0.9f) * cosf(y * 0.037f - 0.4f);
  const float gully = 0.5f + 0.5f * sinf(x * 0.115f + 0.7f * sinf(y * 0.028f) + 1.1f) *
                                  cosf(y * 0.061f + 0.3f);
  const uint16_t light = Mix565(base, st.valley, 0.5f);
  const uint16_t dark = Mix565(base, st.tree, 0.55f);
  base = Mix565(base, light, 0.42f * patch);
  base = Mix565(base, dark, 0.45f * gully);
  if (st.peakStart < 1.0f) {
    const float snow = ClampToRange((t - st.peakStart) / (1.0f - st.peakStart), 0.0f, 1.0f);
    base = Mix565(base, st.peak, snow);
  }
  return ScaleColour(base, 0.35f + 0.85f * Maximum(0.0f, n.Dot(kLight)));
}

// Colours one mesh vertex from the analytic surface and adds it.
int AddHillVertex(Renderer& r, const Camera& cam, const TerrainStyle& st, float x, float y,
                  uint16_t shadedBase, float halfExtent, float invX2, float invY2) {
  // Fast exp2 matches the physics height helper closely enough for the visual
  // mesh (sub-centimetre) and removes an expf per vertex from the frame build.
  const float h = st.height * fastmath::Exp2(
                                      -(x * x * invX2 + y * y * invY2) * 1.4426950408889634f);
  const Vec3 rel(x - cam.pos.x, y - cam.pos.y, h - cam.pos.z);
  const int vi = r.AddVertex(Vec3(x, y, h));
  const float dist = rel.Length();
  float fog = ClampToRange((dist - 40.0f) / 160.0f, 0.0f, 0.6f);
  // Fade the outermost ring into the haze so the mesh boundary is invisible.
  const float edgeT = Maximum(fabsf(x), fabsf(y)) / halfExtent;
  fog = Maximum(fog, ClampToRange((edgeT - 0.85f) / 0.15f, 0.0f, 1.0f));
  // Fade to the backdrop colour in this vertex's own direction, not to a fixed
  // haze: the sky/ground gradient varies with height, so a fixed colour left a
  // visible seam along the mesh rim on the steep sites.
  r.SetVertexColour(vi, Mix565(shadedBase, r.BackdropColourAtDirection(rel), fog));
  return vi;
}
}  // namespace

//==============================================================================
namespace {
// Distant ranges for the backdrop. Three broad ridges between 0.9 and 2.4 km,
// with an azimuthal wave so the horizon is a skyline rather than a straight
// line. Amplitudes are fractions of the site's own height, so Alpine gets the
// tallest far hills and Coast the gentlest, and the near slope visually carries
// on into them instead of ending at a flat gradient.
float DistantHeight(const TerrainStyle& s, float r, float th) {
  static const float kRange[3] = {900.0f, 1650.0f, 2400.0f};
  static const float kAmp[3] = {0.30f, 0.55f, 0.85f};
  static const float kWidth[3] = {280.0f, 460.0f, 760.0f};
  float h = 0.0f;
  for (int i = 0; i != 3; ++i) {
    const float dr = (r - kRange[i]) / kWidth[i];
    const float ring = expf(-dr * dr);
    const float wave = 0.45f + 0.55f * sinf(th * (2.5f + i) + i * 1.9f);
    h += (s.height > 0.5f ? s.height : 60.0f) * kAmp[i] * ring * wave;
  }
  return h;
}

int16_t sSkyline[Terrain::kSkylineN];
int sSkylineStyle = -1;

void BuildSkyline(int styleIndex) {
  const TerrainStyle& s = Terrain::StyleAt(styleIndex);
  Vec3 site, uphill;
  // Eye height for the skyline: the launch point, which is where the pilot and
  // the chase camera both sit.
  const float eyeX = s.scaleX * 0.70710678f;
  const float eyeZ = (s.height > 0.5f ? s.height * expf(-0.5f) : 0.0f) + 1.65f;
  for (int i = 0; i != Terrain::kSkylineN; ++i) {
    const float th = -3.14159265f + (i + 0.5f) * 6.2831853f / Terrain::kSkylineN;
    const float c = cosf(th), sn = sinf(th);
    float best = -1.0f;  // radians
    // Near hill first (it can hide the far ranges), then the distant rings.
    for (float r = 60.0f; r <= 2600.0f; r *= 1.12f) {
      const float x = eyeX + c * r;
      const float y = sn * r;
      const float h = RidgeHeight(s, x, y) + DistantHeight(s, r, th);
      const float e = atan2f(h - eyeZ, r);
      if (e > best) best = e;
    }
    sSkyline[i] = (int16_t)ClampToRange(best * 1000.0f, -3000.0f, 3000.0f);
  }
  sSkylineStyle = styleIndex;
}

}  // namespace

//==============================================================================
const int16_t* Terrain::Skyline() const {
  if (sSkylineStyle != style_) BuildSkyline(style_);
  return sSkyline;
}

//==============================================================================
const TerrainStyle& Terrain::StyleAt(int index) {
  return kStyles[ClampToRange(index, 0, kStyleCount - 1)];
}

void Terrain::SetStyle(int index) {
  style_ = ClampToRange(index, 0, kStyleCount - 1);
}

//==============================================================================
float Terrain::Height(float x, float y) const {
  if (Style().photoHeightfield) return HeightfieldHeight(Style(), x, y);
  return RidgeHeight(Style(), x, y);
}

//==============================================================================
float Terrain::HeightAndGradient(float x, float y, float* gx, float* gy) const {
  const TerrainStyle& st = Style();
  if (st.photoHeightfield) {
    // Keep the exact finite-difference stencil the heightfield used: its
    // 20 m bilinear cells have discontinuous cell slopes, and the old 15 m
    // sample is what the collision/lift calibration was measured with.
    const float e = LiftStencil();
    const float h = HeightfieldHeight(st, x, y);
    *gx = (HeightfieldHeight(st, x + e, y) - HeightfieldHeight(st, x - e, y)) / (2.0f * e);
    *gy = (HeightfieldHeight(st, x, y + e) - HeightfieldHeight(st, x, y - e)) / (2.0f * e);
    return h;
  }
  // One reciprocal pair and one fast exp2 per call; the finite-difference
  // correction below matches the old 2 m stencil without four extra expf:
  //   (H(x+e)-H(x-e)) / 2e = H(x) * (-2x/s^2) * exp(-e^2/s^2) * sinh(u)/u,
  // with u = 2xe/s^2 (e = 2 m). Accurate to ~1e-6 relative.
  const float invX2 = 1.0f / (st.scaleX * st.scaleX);
  const float invY2 = 1.0f / (st.scaleY * st.scaleY);
  const float neg = -(x * x * invX2 + y * y * invY2);
  const float h = st.height * fastmath::Exp2(neg * 1.4426950408889634f);
  const float ex = 4.0f * invX2;  // e^2 / sx^2
  const float ey = 4.0f * invY2;
  const float ux = 4.0f * x * invX2;
  const float uy = 4.0f * y * invY2;
  const float ux2 = ux * ux, uy2 = uy * uy;
  const float shx = 1.0f + ux2 * (1.0f / 6.0f + ux2 * (1.0f / 120.0f +
              ux2 * (1.0f / 5040.0f + ux2 * (1.0f / 362880.0f))));
  const float shy = 1.0f + uy2 * (1.0f / 6.0f + uy2 * (1.0f / 120.0f +
              uy2 * (1.0f / 5040.0f + uy2 * (1.0f / 362880.0f))));
  const float expx = 1.0f - ex + 0.5f * ex * ex - ex * ex * ex / 6.0f;
  const float expy = 1.0f - ey + 0.5f * ey * ey - ey * ey * ey / 6.0f;
  *gx = h * (-2.0f * x * invX2) * expx * shx;
  *gy = h * (-2.0f * y * invY2) * expy * shy;
  return h;
}

//==============================================================================
void Terrain::Gradient(float x, float y, float* gx, float* gy) const {
  const TerrainStyle& st = Style();
  if (st.photoHeightfield) {
    // The heightfield has one sample per 20 m: differentiate over the stencil
    // the slope lift uses, or the local gradient is quantised noise.
    const float e = LiftStencil();
    *gx = (HeightfieldHeight(st, x + e, y) - HeightfieldHeight(st, x - e, y)) / (2.0f * e);
    *gy = (HeightfieldHeight(st, x, y + e) - HeightfieldHeight(st, x, y - e)) / (2.0f * e);
    return;
  }
  RidgeGradient(Style(), x, y, gx, gy);
}

//==============================================================================
Vec3 Terrain::PhotoCamera() const {
  if (Style().photo == 4) {
    using namespace pica_flatland_height;
    // Flatland Panorama.xml cameraPos, moved into the heightfield world frame.
    return Vec3(1200.0f + kOrigin, 1040.0f + kOrigin, 113.11f);
  }
  using namespace pica_ds_height;
  // Panorama.xml cameraPos, moved from heightfield coordinates into the world
  // (Terrain.cpp: world = heightfield + (xMin, xMin, 0)).
  return Vec3(650.369f + kOrigin, 2006.53f + kOrigin, 126.249f);
}

//==============================================================================
void Terrain::LaunchSite(Vec3* pos, Vec3* uphill) const {
  const TerrainStyle& st = Style();
  if (st.photoHeightfield) {
    // The photograph was taken from this point: launch where the pilot stands,
    // as PicaSim initialises the aeroplane at the observer's camera position.
    *pos = PhotoCamera();
    float gx, gy;
    Gradient(pos->x, pos->y, &gx, &gy);
    const float len = sqrtf(gx * gx + gy * gy);
    if (len < 1e-3f) {
      *uphill = Vec3(1, 0, 0);
      return;
    }
    // The true uphill (the direction the ground rises), as on every site.
    *uphill = Vec3(gx / len, gy / len, 0.0f);
    return;
  }
  // Steepest point of the windward face: x = scale/sqrt(2), on the ridge line.
  const float x = st.scaleX * 0.70710678f;
  pos->x = x;
  pos->y = 0.0f;
  pos->z = RidgeHeight(st, x, 0.0f);
  float gx, gy;
  RidgeGradient(st, x, 0.0f, &gx, &gy);
  const float len = sqrtf(gx * gx + gy * gy);
  if (len < 1e-3f) {
    // Flat ground (the photofield site): there is no slope to find, so the field
    // is flown from the middle and "uphill" becomes a fixed heading - the wind
    // and the launch direction both come from it.
    pos->x = 0.0f;
    pos->y = 0.0f;
    pos->z = 0.0f;
    *uphill = Vec3(1, 0, 0);
    return;
  }
  *uphill = Vec3(gx / len, gy / len, 0.0f);
}

//==============================================================================
Vec3 Terrain::PilotStand() const {
  if (Style().photoHeightfield) return PhotoCamera();
  // Analytic sites: the pilot stands part-way down the upper forward slope,
  // not on the exact crest. The convex crest hides the descending face when the
  // glider flies away; at 0.40 * scaleX the eye sees all the way down the
  // forward face. The glider still launches from the steepest windward point
  // so launch/lift physics are unchanged.
  const TerrainStyle& st = Style();
  const float x = 0.40f * st.scaleX;
  return Vec3(x, 0.0f, Height(x, 0.0f) + 1.65f);
}

//==============================================================================
Vec3 Terrain::WindDirection() const {
  const TerrainStyle& st = Style();
  if (st.windBearingDeg != 0.0f) {
    // PicaSim Environment::GetWindDirection: the bearing is where the wind
    // comes from, so the air moves the other way.
    const float b = st.windBearingDeg * 0.0174533f;
    return Vec3(-cosf(b), -sinf(b), 0.0f);
  }
  // No bearing in the scene: blow the air up the fall line, so the slope the
  // glider launches over is the one that lifts.
  Vec3 site, uphill;
  LaunchSite(&site, &uphill);
  return uphill;
}

//==============================================================================
void Terrain::Render(Renderer& r, const Camera& cam, uint16_t fogColour,
                     bool checkerDebug) const {
  const TerrainStyle& st = Style();
  // The rim fades to the renderer backdrop, so the caller haze colour is no
  // longer needed here; it stays in the signature for the many call sites.
  (void)fogColour;
  static int16_t idx[kMeshSide * kMeshSide];
  static uint16_t sVertexBase[kMeshSide * kMeshSide];
  static int sVertexBaseStyle = -1;
  const float meshStep = st.meshStep * kMeshStepScale;
  const float halfExtent = 0.5f * (float)(kMeshSide - 1) * meshStep;
  const float x0 = -halfExtent;
  const float y0 = x0;
  // A photofield site is dead flat analytically: the mesh would be one colour
  // and its only shading would be the distance fog, which across 40 m cells
  // shows as triangle facets. The backdrop's ground gradient paints the same
  // surface smoothly and for free, so the mesh is skipped there and only the
  // trees (the height and speed reference) are drawn. A heightfield photofield
  // is not flat, but its surface comes from the photograph; its heightfield is
  // added as a depth-only occluder so photographed ridges hide the glider.
  if (st.photoHeightfield) AddPhotoOccluder(r, cam, st);
  const int side = (st.flatGround || st.photoHeightfield) ? 0 : kMeshSide;
  if (side != 0 && sVertexBaseStyle != style_) {
    for (int j = 0; j != side; ++j) {
      for (int i = 0; i != side; ++i) {
        const float vx = x0 + i * meshStep, vy = y0 + j * meshStep;
        sVertexBase[j * kMeshSide + i] = HillShadedColour(st, vx, vy);
      }
    }
    sVertexBaseStyle = style_;
  }
  const float invX2 = 1.0f / (st.scaleX * st.scaleX);
  const float invY2 = 1.0f / (st.scaleY * st.scaleY);
  for (int j = 0; j != side; ++j) {
    for (int i = 0; i != side; ++i) {
      idx[j * kMeshSide + i] = (int16_t)AddHillVertex(
          r, cam, st, x0 + i * meshStep, y0 + j * meshStep, sVertexBase[j * kMeshSide + i],
          halfExtent, invX2, invY2);
    }
  }

  // Debug: alternate bright colours per mesh cell (serial command G).
  const uint16_t checkA = RGB565(255, 0, 255);
  const uint16_t checkB = RGB565(0, 255, 0);
  for (int j = 0; j + 1 < side; ++j) {
    for (int i = 0; i + 1 < side; ++i) {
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

  const TreeSet& trees = kTreeSets[style_];
  const Vec3 right = Vec3(cam.view.r0.x, cam.view.r0.y, 0.0f).Normalised();
  for (int k = 0; k != trees.count; ++k) {
    const float tx = trees.pos[k][0], ty = trees.pos[k][1];
    const float th = RidgeHeight(st, tx, ty);
    const float w = 2.5f;
    const int i0 = r.AddVertex(Vec3(tx - right.x * w, ty - right.y * w, th));
    const int i1 = r.AddVertex(Vec3(tx + right.x * w, ty + right.y * w, th));
    const int i2 = r.AddVertex(Vec3(tx, ty, th + trees.height));
    r.AddTriangle(i0, i1, i2, st.tree);
  }

  // The sun is drawn for the analytic and heightfield skies. A photographic
  // panorama already has the sun in it (a second one would be a double image),
  // so the photo sites get none.
  if (st.photo < 3) DrawSun(r, cam);
}
