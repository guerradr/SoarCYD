#include "terrain.h"

#include <math.h>

#include "render/renderer.h"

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
// offset from the shading light (kLight) so it stays in frame at launch.
const Vec3 kSunDir = Vec3(0.17235f, 0.97747f, 0.12187f);  // azimuth 80, elevation 7

// The mesh: big smooth facets over the hill, nothing near the pixel scale.
const int kMeshSide = 13;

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

static const TerrainStyle kStyles[3] = {
    // name       h    scaleX scaleY step  valley              ridge
    //                                                          tree                peak
    {"Meadow", 70.0f, 75.0f, 350.0f, 30.0f,
     RGB565(95, 135, 65), RGB565(32, 72, 36), RGB565(22, 48, 22),
     RGB565(32, 72, 36), 1.01f,
     RGB565(38, 92, 176), RGB565(176, 206, 232), RGB565(125, 140, 125)},

    {"Alpine", 100.0f, 75.0f, 420.0f, 40.0f,
     RGB565(84, 124, 72), RGB565(46, 70, 52), RGB565(18, 44, 26),
     RGB565(232, 238, 245), 0.70f,
     RGB565(26, 72, 158), RGB565(168, 202, 234), RGB565(132, 148, 150)},

    {"Coast", 48.0f, 82.0f, 260.0f, 26.0f,
     RGB565(122, 148, 86), RGB565(78, 112, 58), RGB565(26, 52, 28),
     RGB565(78, 112, 58), 1.01f,
     RGB565(58, 116, 190), RGB565(196, 220, 238), RGB565(150, 160, 150)},
};

static const TreeSet kTreeSets[3] = {
    {kMeadowTrees, 6, 9.0f},
    {kAlpineTrees, 6, 12.0f},
    {kCoastTrees, 7, 7.0f},
};

inline float RidgeHeight(const TerrainStyle& s, float x, float y) {
  return s.height * expf(-(x * x / (s.scaleX * s.scaleX) + y * y / (s.scaleY * s.scaleY)));
}

inline void RidgeGradient(const TerrainStyle& s, float x, float y, float* gx, float* gy) {
  const float h = RidgeHeight(s, x, y);
  *gx = h * (-2.0f * x / (s.scaleX * s.scaleX));
  *gy = h * (-2.0f * y / (s.scaleY * s.scaleY));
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

// Colours one mesh vertex from the analytic surface and adds it.
int AddHillVertex(Renderer& r, const Camera& cam, const TerrainStyle& st,
                  uint16_t fogColour, float x, float y) {
  const float h = RidgeHeight(st, x, y);
  float gx, gy;
  RidgeGradient(st, x, y, &gx, &gy);
  const Vec3 n = Vec3(-gx, -gy, 1.0f).Normalised();
  const int vi = r.AddVertex(Vec3(x, y, h));

  const float t = ClampToRange(h / st.height, 0.0f, 1.0f);
  uint16_t base = Mix565(st.valley, st.ridge, t);
  if (st.peakStart < 1.0f) {
    const float snow = ClampToRange((t - st.peakStart) / (1.0f - st.peakStart), 0.0f, 1.0f);
    base = Mix565(base, st.peak, snow);
  }
  base = ScaleColour(base, 0.35f + 0.85f * Maximum(0.0f, n.Dot(kLight)));
  const float dist = (Vec3(x, y, h) - cam.pos).Length();
  float fog = ClampToRange((dist - 40.0f) / 160.0f, 0.0f, 0.6f);
  // Fade the outermost ring into the haze so the mesh boundary is invisible.
  const float edgeT = Maximum(fabsf(x), fabsf(y)) / (0.5f * (kMeshSide - 1) * st.meshStep);
  fog = Maximum(fog, ClampToRange((edgeT - 0.85f) / 0.15f, 0.0f, 1.0f));
  r.SetVertexColour(vi, Mix565(base, fogColour, fog));
  return vi;
}
}  // namespace

//==============================================================================
const TerrainStyle& Terrain::StyleAt(int index) {
  return kStyles[ClampToRange(index, 0, kStyleCount - 1)];
}

void Terrain::SetStyle(int index) {
  style_ = ClampToRange(index, 0, kStyleCount - 1);
}

//==============================================================================
float Terrain::Height(float x, float y) const { return RidgeHeight(Style(), x, y); }

//==============================================================================
void Terrain::Gradient(float x, float y, float* gx, float* gy) const {
  RidgeGradient(Style(), x, y, gx, gy);
}

//==============================================================================
void Terrain::LaunchSite(Vec3* pos, Vec3* uphill) const {
  const TerrainStyle& st = Style();
  // Steepest point of the windward face: x = scale/sqrt(2), on the ridge line.
  const float x = st.scaleX * 0.70710678f;
  pos->x = x;
  pos->y = 0.0f;
  pos->z = RidgeHeight(st, x, 0.0f);
  float gx, gy;
  RidgeGradient(st, x, 0.0f, &gx, &gy);
  *uphill = Vec3(-gx, -gy, 0.0f).Normalised();
}

//==============================================================================
void Terrain::Render(Renderer& r, const Camera& cam, uint16_t fogColour,
                     bool checkerDebug) const {
  const TerrainStyle& st = Style();
  static int16_t idx[kMeshSide * kMeshSide];
  const float x0 = -0.5f * (kMeshSide - 1) * st.meshStep;
  const float y0 = x0;
  for (int j = 0; j != kMeshSide; ++j) {
    for (int i = 0; i != kMeshSide; ++i) {
      idx[j * kMeshSide + i] = (int16_t)AddHillVertex(
          r, cam, st, fogColour, x0 + i * st.meshStep, y0 + j * st.meshStep);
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

  DrawSun(r, cam);
}
