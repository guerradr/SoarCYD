#include "glider_view.h"

#include <math.h>

#include "../content.h"
#include "../terrain.h"

namespace {
// A slab with the given half extents, one quad per face. Each face gets its own
// four vertices: sharing them would let the per-face colours bleed into each
// other through Gouraud interpolation, which is exactly the mud that made the
// model unreadable.
void AddSlab(Renderer& r, const Transform& tm, const Vec3& half, uint16_t top, uint16_t bottom,
             uint16_t sides, uint16_t front) {
  const Vec3 p000(-half.x, -half.y, -half.z), p100(half.x, -half.y, -half.z);
  const Vec3 p010(-half.x, half.y, -half.z), p110(half.x, half.y, -half.z);
  const Vec3 p001(-half.x, -half.y, half.z), p101(half.x, -half.y, half.z);
  const Vec3 p011(-half.x, half.y, half.z), p111(half.x, half.y, half.z);
  const Vec3 pts[8] = {p000, p100, p010, p110, p001, p101, p011, p111};
  const int quads[6][4] = {{4, 5, 7, 6}, {0, 2, 3, 1}, {0, 1, 5, 4},
                           {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
  // +z top, -z bottom, +/-y sides, -x back (sides), +x front (nose).
  const uint16_t colours[6] = {top, bottom, sides, sides, sides, front};
  for (int q = 0; q != 6; ++q) {
    int v[4];
    for (int k = 0; k != 4; ++k) v[k] = r.AddVertex(tm.TransformPoint(pts[quads[q][k]]));
    r.AddTriangle(v[0], v[1], v[2], colours[q]);
    r.AddTriangle(v[0], v[2], v[3], colours[q]);
  }
}

// Body-local placement: the same convention as the fuselage definitions
// (local * bodyTM, i.e. apply the local offset then the body transform).
Transform Local(const Glider& g, const Vec3& offset) {
  return Transform(Mat3(), offset) * g.Body().TM();
}

struct Extents {
  float minX, maxX, minY, maxY, chord, thickness;
};

Extents Airframe(const Glider& g) {
  Extents e;
  e.minX = e.minY = 1e9f;
  e.maxX = e.maxY = -1e9f;
  e.chord = 0.1f;
  e.thickness = 0.02f;
  for (int i = 0; i != g.NumPanels(); ++i) {
    const GPanelDef& p = g.Def().panels[i];
    const float half = p.span * 0.5f;
    e.minX = Minimum(e.minX, p.offset.t.x - p.chord * 0.5f);
    e.maxX = Maximum(e.maxX, p.offset.t.x + p.chord * 0.5f);
    e.minY = Minimum(e.minY, p.offset.t.y - half);
    e.maxY = Maximum(e.maxY, p.offset.t.y + half);
    e.chord = Maximum(e.chord, p.chord);
    e.thickness = Maximum(e.thickness, Maximum(0.02f, p.chord * 0.16f));
  }
  if (e.maxX < e.minX) {
    e.minX = -0.2f;
    e.maxX = 0.2f;
    e.minY = -0.7f;
    e.maxY = 0.7f;
  }
  return e;
}
}  // namespace

// Draws the aeroplane from the simplified mesh baked out of PicaSim's own AC3D
// model (tools/bake_model.py -> src/data/weasel_model.h). Every triangle is
// shaded by its own normal, so the top is bright and the underside dark - the
// strongest read on a 2.4 inch panel - and the wing tips are red and green.
void DrawGlider(Renderer& r, const Glider& g, const MeshView& mesh, uint16_t wingColour,
                uint16_t fuselageColour) {
  const Transform& body = g.Body().TM();
  const uint16_t tipLeft = RGB565(255, 60, 60);   // +Y is left in PicaSim
  const uint16_t tipRight = RGB565(60, 255, 60);
  const uint16_t accent = fuselageColour;
  // v0.42 item 5: cheap attitude shading. The baked up/down flag still keeps
  // the mesh readable, but the top now dims as the model banks away from the
  // sun and the underside brightens when it rolls toward the light (one dot
  // product per draw, no extra triangles or raster cost).
  const float upDot = body.RowZ().Dot(Vec3(0.505f, -0.303f, 0.808f));
  const float topShade = ClampToRange(0.72f + 0.35f * upDot, 0.35f, 1.0f);
  const float bottomShade = ClampToRange(0.56f - 0.18f * upDot, 0.30f, 0.78f);
  // Mark only the outer ~20% of the span as red/green wing tips. The old fixed
  // 380 mm threshold covered nearly the whole 5 m ASW15 wing and over half the
  // 1.4 m Extra3D wing.
  int minV = 0, maxV = 0;
  for (int i = 0; i != mesh.vertCount; ++i) {
    const int y = mesh.verts[i][1];
    if (y < minV) minV = y;
    if (y > maxV) maxV = y;
  }
  const int tipLeftMm = (maxV * 4) / 5;
  const int tipRightMm = (minV * 4) / 5;

  for (int i = 0; i != mesh.triCount; ++i) {
    const uint16_t* t = mesh.tris[i];
    Vec3 p[3];
    for (int k = 0; k != 3; ++k) {
      const int16_t* v = mesh.verts[t[k]];
      p[k] = body.TransformPoint(Vec3(v[0] * 0.001f, v[1] * 0.001f, v[2] * 0.001f));
    }
    uint16_t base = (t[3] == 0xFFFF) ? wingColour : accent;
    // Wing tips: red on the left, green on the right, so roll reads at distance.
    const int16_t* v0 = mesh.verts[t[0]];
    const int16_t* v1 = mesh.verts[t[1]];
    const int16_t* v2 = mesh.verts[t[2]];
    const int tipMm = (v0[1] + v1[1] + v2[1]) / 3;
    if (tipMm > tipLeftMm) base = tipLeft;
    else if (tipMm < tipRightMm) base = tipRight;

    // Top lit, underside dark, modulated gently by the body's attitude. The
    // flag is baked from the geometry because the mesh winding is not
    // consistent enough to shade by normal.
    const float shade = t[4] ? topShade : bottomShade;
    const uint16_t c = ScaleColour(base, shade);
    const int i0 = r.AddVertex(p[0]);
    const int i1 = r.AddVertex(p[1]);
    const int i2 = r.AddVertex(p[2]);
    r.AddTriangle(i0, i1, i2, c);
  }
}
// Bounding radius of the airframe, for the auto zoom and the attitude window.
// PicaSim asks AeroplaneGraphics::GetRenderBoundingRadius for the same thing.
float GliderRadius(const Glider& g) {
  const Extents e = Airframe(g);
  const float len = e.maxX - e.minX;
  const float span = e.maxY - e.minY;
  return 0.5f * sqrtf(len * len + span * span);
}

// Wing span of the airframe: the width the projected-size test measures.
float GliderSpan(const Glider& g) {
  const Extents e = Airframe(g);
  return e.maxY - e.minY;
}

// A dark patch on the ground under the glider: a height cue. It is sampled on
// the terrain surface around an ellipse aligned with the wing span, so on a
// slope it follows the contours instead of floating as a flat tile. Skipped on
// the ground (a crash left a hard black square) and fades out as it climbs.
int GliderShadowPoints(const Vec3& pos, const Vec3& heading, float radius,
                       const Terrain& terrain, Vec3* out, int maxPoints) {
  if (!out || maxPoints < kGliderShadowSegments + 1) return 0;
  float hx = heading.x, hy = heading.y;
  const float len = sqrtf(hx * hx + hy * hy);
  if (len < 1e-3f) {
    hx = 1.0f;
    hy = 0.0f;
  } else {
    hx /= len;
    hy /= len;
  }
  const float sx = -hy, sy = hx;  // horizontal wing-span axis
  const float span = Maximum(0.85f, radius * 0.95f);
  const float chord = Maximum(0.32f, radius * 0.38f);
  out[0] = Vec3(pos.x, pos.y, terrain.Height(pos.x, pos.y) + kGliderShadowLift);
  for (int i = 0; i != kGliderShadowSegments; ++i) {
    const float ang = (float)i * 6.2831853f / (float)kGliderShadowSegments;
    const float dx = sx * (cosf(ang) * span) + hx * (sinf(ang) * chord);
    const float dy = sy * (cosf(ang) * span) + hy * (sinf(ang) * chord);
    const float x = pos.x + dx, y = pos.y + dy;
    out[i + 1] = Vec3(x, y, terrain.Height(x, y) + kGliderShadowLift);
  }
  return kGliderShadowSegments + 1;
}

void DrawGliderShadow(Renderer& r, const Glider& g, const Terrain& terrain) {
  const Vec3 p = g.Body().pos;
  const float agl = p.z - terrain.Height(p.x, p.y);
  if (agl < 0.8f || agl > 60.0f) return;
  const float fade = agl < 6.0f ? (agl - 0.8f) / 5.2f : 1.0f;
  const uint16_t c = fade < 0.5f ? RGB565(20, 34, 20) : RGB565(30, 50, 26);
  Vec3 pts[kGliderShadowSegments + 1];
  const int n = GliderShadowPoints(p, g.Body().rot.RowX(), GliderRadius(g), terrain, pts,
                                   kGliderShadowSegments + 1);
  if (n < 3) return;
  int vi[kGliderShadowSegments + 1];
  for (int i = 0; i != n; ++i) vi[i] = r.AddVertex(pts[i]);
  for (int i = 0; i != kGliderShadowSegments; ++i)
    r.AddTriangle(vi[0], vi[i + 1], vi[(i + 1) % kGliderShadowSegments + 1], c);
}
