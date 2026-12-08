#include "glider_view.h"

#include "../terrain.h"

namespace {
// A slab with the given half extents, 8 shared vertices and 6 quads.
void AddSlab(Renderer& r, const Transform& tm, const Vec3& half, uint16_t colour) {
  const Vec3 p000(-half.x, -half.y, -half.z), p100(half.x, -half.y, -half.z);
  const Vec3 p010(-half.x, half.y, -half.z), p110(half.x, half.y, -half.z);
  const Vec3 p001(-half.x, -half.y, half.z), p101(half.x, -half.y, half.z);
  const Vec3 p011(-half.x, half.y, half.z), p111(half.x, half.y, half.z);
  int v[8];
  const Vec3 pts[8] = {p000, p100, p010, p110, p001, p101, p011, p111};
  for (int i = 0; i != 8; ++i) v[i] = r.AddVertex(tm.TransformPoint(pts[i]));
  const int quads[6][4] = {{4, 5, 7, 6}, {0, 2, 3, 1}, {0, 1, 5, 4},
                          {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
  for (int q = 0; q != 6; ++q) {
    const int i0 = v[quads[q][0]], i1 = v[quads[q][1]], i2 = v[quads[q][2]], i3 = v[quads[q][3]];
    r.AddTriangle(i0, i1, i2, colour);
    r.AddTriangle(i0, i2, i3, colour);
  }
}
}  // namespace

// Draws the actual physics panels: each wing section as a thin slab.
void DrawGlider(Renderer& r, const Glider& g, uint16_t wingColour,
                uint16_t fuselageColour) {
  for (int i = 0; i != g.NumPanels(); ++i) {
    const GPanelDef& p = g.Def().panels[i];
    const Transform& tm = g.Panel(i).tm;
    // The panel origin is the centre of the chord at one end of the span, so
    // shift by half a span before drawing. The visual thickness is
    // exaggerated: a real wing is too thin to see.
    const Transform shift(Mat3(), Vec3(0, p.span * 0.5f, 0));
    const float thickness = Maximum(0.02f, p.chord * 0.16f);
    AddSlab(r, shift * tm, Vec3(p.chord * 0.5f, p.span * 0.5f, thickness), wingColour);
  }
  for (int i = 0; i != g.Def().numFuselages; ++i) {
    const GFuselageDef& f = g.Def().fuselages[i];
    const Transform tm = f.tm * g.Body().TM();
    AddSlab(r, tm, f.extents * 0.5f, fuselageColour);
  }
}

// A dark patch on the ground under the glider.
void DrawGliderShadow(Renderer& r, const Glider& g, const Terrain& terrain) {
  const Vec3 p = g.Body().pos;
  const float h = terrain.Height(p.x, p.y) + 0.25f;
  const float s = 1.2f;
  const uint16_t c = RGB565(24, 40, 22);
  const int i0 = r.AddVertex(Vec3(p.x - s, p.y - s, h));
  const int i1 = r.AddVertex(Vec3(p.x + s, p.y - s, h));
  const int i2 = r.AddVertex(Vec3(p.x + s, p.y + s, h));
  const int i3 = r.AddVertex(Vec3(p.x - s, p.y + s, h));
  r.AddTriangle(i0, i1, i2, c);
  r.AddTriangle(i0, i2, i3, c);
}
