// Analytic soaring hill: sampled for physics and drawn as a coarse Gouraud
// mesh. No heightmap is stored - the hill is a pure function of position.
#ifndef PICASIM_TERRAIN_H
#define PICASIM_TERRAIN_H

#include "math3d.h"

class Renderer;
struct Camera;

class Terrain {
 public:
  // Ground height in metres at a world position.
  float Height(float x, float y) const;
  // Local gradient (dh/dx, dh/dy) - used for slope lift and shading.
  void Gradient(float x, float y, float* gx, float* gy) const;
  // A launch spot on the windward slope, and the uphill direction there.
  void LaunchSite(Vec3* pos, Vec3* uphill) const;

  // Draws the hill mesh (and a few trees) as seen from the camera.
  void Render(Renderer& r, const Camera& cam, uint16_t fogColour,
              bool checkerDebug = false) const;
};

#endif
