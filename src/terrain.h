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
  float launchAgl;  // metres above the launch point to release the glider
  uint16_t valley, ridge, tree;
  uint16_t peak;    // colour blended in near the summit
  float peakStart;  // 0..1 of full height where peak starts
  uint16_t skyTop, skyHorizon, haze;
  // Backdrop panorama: 0 = none (the analytic skyline), 1 = the procedural
  // palette panorama of the flat field, 2 = PicaSim's Mountains heightfield
  // strip, 3 = PicaSim's MountainsDynamicSoaring photographic cubemap,
  // 4 = PicaSim's Flatland photographic cubemap.
  uint8_t photo;
  // Flat ground: no ridge to draw, so the mesh is skipped and the backdrop
  // gradient paints the ground (a mesh would only show fog facets).
  bool flatGround;
  // Dynamic soaring: a wind gradient over the ridge and sink in the lee, which
  // is what makes a lap behind the crest pay for itself.
  bool dynamicSoaring;
  // Pilot view only: the scenery is a photograph taken from one point, so the
  // chase camera would show it from somewhere that never existed.
  bool pilotOnly;
  // The ground is PicaSim's panorama heightfield (src/data/ds_heightmap.h)
  // rather than the analytic ridge: the photograph shows a real valley, so the
  // surface the glider collides with must be the same one. Implies no analytic
  // mesh; pilotOnly is implied too.
  bool photoHeightfield;
  // The scene's own wind bearing, in degrees, PicaSim's Panorama.xml convention
  // (the direction the wind comes FROM). Only a panorama that carries a real
  // one sets this; 0 means "derive it from the slope" (see
  // Terrain::WindDirection) - no scenery here has a due-north wind. The launch
  // is always into the wind, so this decides which way the model is thrown.
  float windBearingDeg;
  // Azimuth rotation of the photograph relative to the world frame, radians.
  // PicaSim sets Skybox::SetOffset(-90) for TYPE_PANORAMA and renders the
  // skybox rotated by -offset, so the baked strip is sampled at world azimuth
  // + this. Measured against the heightfield silhouette by
  // tools/photo_align.py: the correlation peaks at -85..-90 degrees.
  float photoAzOffset;
};

class Terrain {
 public:
  static const int kStyleCount = 7;
  static const TerrainStyle& StyleAt(int index);

  void SetStyle(int index);
  int StyleIndex() const { return style_; }
  const TerrainStyle& Style() const { return StyleAt(style_); }

  // Ground height in metres at a world position.
  float Height(float x, float y) const;
  // Height and local gradient in one call: the analytic sites share one expf
  // between them, which removes four height evaluations from every panel's
  // per-step wind lookup.
  float HeightAndGradient(float x, float y, float* gx, float* gy) const;
  // Local gradient (dh/dx, dh/dy) - used for slope lift and shading.
  void Gradient(float x, float y, float* gx, float* gy) const;
  // Half-width of the stencil the slope lift uses. The heightfield stores one
  // sample per 20 m, so a 2 m stencil would read quantised noise; the analytic
  // ridges are smooth and keep their 2 m.
  float LiftStencil() const { return Style().photoHeightfield ? 15.0f : 2.0f; }
  // The photofield's camera point, in world metres (PicaSim's Panorama.xml
  // cameraPos moved into the terrain's own frame).
  Vec3 PhotoCamera() const;
  // The direction the wind blows TOWARD, unit length. PicaSim's
  // Environment::GetWindDirection is -(cos bearing, sin bearing); a scene
  // without a bearing gets the fall line at its launch point, so the air always
  // climbs the face the glider launches over. The launch is -this.
  Vec3 WindDirection() const;
  // A launch spot on the windward slope, and the uphill direction there.
  void LaunchSite(Vec3* pos, Vec3* uphill) const;
  // Where the pilot's ground eye stands: on the upper forward slope for
  // analytic sites, or at the photograph's own camera point for a heightfield
  // photo.
  Vec3 PilotStand() const;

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
