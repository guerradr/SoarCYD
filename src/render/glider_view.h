// Draws a Glider's physics panels and fuselages in 3D.
#ifndef PICASIM_GLIDER_VIEW_H
#define PICASIM_GLIDER_VIEW_H

#include "../sim/flight.h"
#include "renderer.h"

class Terrain;

void DrawGlider(Renderer& r, const Glider& g, const struct MeshView& mesh,
                uint16_t wingColour, uint16_t fuselageColour);
// Bounding radius of the airframe, used by the auto zoom and the attitude window
// (PicaSim: AeroplaneGraphics::GetRenderBoundingRadius).
float GliderRadius(const Glider& g);
// Wing span of the airframe, metres. The lens trigger uses the projected span
// (what the eye actually resolves) rather than the bounding radius.
float GliderSpan(const Glider& g);
// A dark patch on the ground under the glider: a distance cue.
void DrawGliderShadow(Renderer& r, const Glider& g, const Terrain& terrain);
// Terrain-following shadow footprint: out[0] is the centre, out[1..N] the ring
// (N = 12), every point at terrain.Height(x, y) + kGliderShadowLift. Exposed
// for tests; returns total points written (0 if the output is too small).
const int kGliderShadowSegments = 12;
const float kGliderShadowLift = 0.25f;
int GliderShadowPoints(const Vec3& pos, const Vec3& heading, float radius,
                       const Terrain& terrain, Vec3* out, int maxPoints);

#endif
