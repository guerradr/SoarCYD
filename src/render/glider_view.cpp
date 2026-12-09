#include "glider_view.h"

#include <math.h>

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

// Draws the actual physics panels, plus the few marks that tell a small model's
// attitude at a glance: a vertical fin, a canopy, and red/green wing tips.
void DrawGlider(Renderer& r, const Glider& g, uint16_t wingColour, uint16_t fuselageColour) {
  const Extents box = Airframe(g);
  // Top bright, bottom dark: the single strongest "which way is up" cue.
  const uint16_t top = wingColour;
  const uint16_t bottom = ScaleColour(wingColour, 0.28f);
  const uint16_t sides = ScaleColour(wingColour, 0.55f);
  const uint16_t leading = ScaleColour(wingColour, 0.40f);

  for (int i = 0; i != g.NumPanels(); ++i) {
    const GPanelDef& p = g.Def().panels[i];
    const Transform& tm = g.Panel(i).tm;
    // The panel origin is the centre of the chord at one end of the span, so
    // shift by half a span before drawing. The visual thickness is exaggerated:
    // a real wing is too thin to see.
    const Transform shift(Mat3(), Vec3(0, p.span * 0.5f, 0));
    const float thickness = Maximum(0.02f, p.chord * 0.16f);
    AddSlab(r, shift * tm, Vec3(p.chord * 0.5f, p.span * 0.5f, thickness), top, bottom, sides,
            leading);
  }
  for (int i = 0; i != g.Def().numFuselages; ++i) {
    const GFuselageDef& f = g.Def().fuselages[i];
    const Transform tm = f.tm * g.Body().TM();
    AddSlab(r, tm, f.extents * 0.5f, fuselageColour, ScaleColour(fuselageColour, 0.3f),
            ScaleColour(fuselageColour, 0.6f), ScaleColour(fuselageColour, 0.45f));
  }

  const float len = box.maxX - box.minX;
  const float span = box.maxY - box.minY;
  const uint16_t finCol = RGB565(255, 150, 40);
  const uint16_t canopyCol = RGB565(30, 45, 70);
  const uint16_t leftTip = RGB565(255, 60, 60);   // +Y is left in PicaSim
  const uint16_t rightTip = RGB565(60, 255, 60);

  // Vertical fin at the tail: the clearest up/down and nose/tail cue there is.
  {
    const float finH = Maximum(0.10f, 0.55f * box.chord);
    const Vec3 at(box.minX + 0.16f * len, 0.0f, finH * 0.5f);
    AddSlab(r, Local(g, at), Vec3(0.10f * len, 0.010f, finH * 0.5f), finCol,
            ScaleColour(finCol, 0.35f), ScaleColour(finCol, 0.6f), finCol);
  }
  // Canopy: a dark bump on the nose.
  {
    const Vec3 at(box.maxX - 0.30f * len, 0.0f, box.thickness + 0.012f);
    AddSlab(r, Local(g, at), Vec3(0.12f * len, 0.028f, 0.014f), canopyCol,
            ScaleColour(canopyCol, 0.4f), ScaleColour(canopyCol, 0.6f), canopyCol);
  }
  // Wing tips: red left, green right, so roll direction reads at a distance.
  {
    const Vec3 halfTip(0.45f * box.chord, 0.02f, 0.55f * box.thickness);
    AddSlab(r, Local(g, Vec3(0.0f, box.maxY - 0.02f, 0.0f)), halfTip, leftTip,
            ScaleColour(leftTip, 0.4f), ScaleColour(leftTip, 0.6f), leftTip);
    AddSlab(r, Local(g, Vec3(0.0f, box.minY + 0.02f, 0.0f)), halfTip, rightTip,
            ScaleColour(rightTip, 0.4f), ScaleColour(rightTip, 0.6f), rightTip);
  }
  (void)span;
}

// Bounding radius of the airframe, for the auto zoom and the attitude window.
// PicaSim asks AeroplaneGraphics::GetRenderBoundingRadius for the same thing.
float GliderRadius(const Glider& g) {
  const Extents e = Airframe(g);
  const float len = e.maxX - e.minX;
  const float span = e.maxY - e.minY;
  return 0.5f * sqrtf(len * len + span * span);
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
