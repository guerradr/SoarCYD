// Analytic soaring hills: sampled for physics and drawn as a coarse Gouraud
// mesh. No heightmap is stored - each hill is a pure function of position, and
// the menu can switch between them.
#ifndef PICASIM_TERRAIN_H
#define PICASIM_TERRAIN_H

#include "math3d.h"

class Renderer;
struct Camera;

// One selectable hillside: everything that shapes the scene, so a site is a
// single table entry rather than a second copy of the renderer.
struct TerrainStyle {
  const char* name;
  float height;    // ridge height, metres
  float scaleX;    // Gaussian width across the slope
  float scaleY;    // Gaussian length along the ridge
  float meshStep;  // metres between mesh vertices
  uint16_t valley, ridge, tree;
  uint16_t peak;    // colour blended in near the summit
  float peakStart;  // 0..1 of full height where peak starts
  uint16_t skyTop, skyHorizon, haze;
  // A photofield site: flat ground with a panorama backdrop and thermals instead
  // of ridge lift. The panorama replaces the sky and the distant skyline.
  bool photofield;
};

class Terrain {
 public:
  static const int kStyleCount = 4;
  static const TerrainStyle& StyleAt(int index);

  void SetStyle(int index);
  int StyleIndex() const { return style_; }
  const TerrainStyle& Style() const { return StyleAt(style_); }

  // Ground height in metres at a world position.
  float Height(float x, float y) const;
  // Local gradient (dh/dx, dh/dy) - used for slope lift and shading.
  void Gradient(float x, float y, float* gx, float* gy) const;
  // A launch spot on the windward slope, and the uphill direction there.
  void LaunchSite(Vec3* pos, Vec3* uphill) const;

  // Draws the hill mesh (and a few trees) as seen from the camera.
  void Render(Renderer& r, const Camera& cam, uint16_t fogColour,
              bool checkerDebug = false) const;

  // The distant skyline: an elevation angle per azimuth, in units of 0.001 rad,
  // indexed over a full turn starting at -PI. This is what stops the ground from
  // ending at the hill silhouette with a flat grey gradient: PicaSim uses a
  // distant panorama heightfield for the same job (SystemData/Panoramas), and
  // this is its cheap equivalent - a table plus a per-column fill.
  static const int kSkylineN = 512;
  const int16_t* Skyline() const;

 private:
  int style_ = 0;
};

#endif
