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
// A dark patch on the ground under the glider: a distance cue.
void DrawGliderShadow(Renderer& r, const Glider& g, const Terrain& terrain);

#endif
