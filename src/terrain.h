// Heightmap terrain: sampled for physics and drawn as a grid around the camera.
#ifndef PICASIM_TERRAIN_H
#define PICASIM_TERRAIN_H

#include "math3d.h"

class Renderer;
struct Camera;

class Terrain {
 public:
  static const int N = 128;  // heightmap samples per side (32 KB as int16)

  void LoadProcedural();   // a slope site for tests until real data is baked
  void LoadBaked();        // the PicaSim Panorama heightmap in src/data/terrain_data.h
  float Height(float x, float y) const;
  float CellSize() const { return cellSize_; }
  const Vec3& Origin() const { return origin_; }

  // Draws a square grid of cells around the camera target. checkerDebug paints
  // alternating bright colours per cell instead of shaded terrain.
  void Render(Renderer& r, const Camera& cam, const Vec3& focus, float radius,
              uint16_t fogColour, bool checkerDebug = false) const;

  int16_t* Raw() { return h_; }
  const int16_t* Raw() const { return h_; }

 private:
  int16_t h_[N * N];  // centimetres
  float cellSize_ = 4.0f;
  Vec3 origin_ = Vec3(-(N - 1) * 2.0f, -(N - 1) * 2.0f, 0.0f);
};

#endif
