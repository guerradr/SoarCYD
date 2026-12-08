// Draws simple shapes through a transform with flat lighting.
#ifndef PICASIM_MESH_H
#define PICASIM_MESH_H

#include "../math3d.h"
#include "renderer.h"

class MeshPaint {
 public:
  MeshPaint(Renderer& renderer, const Transform& tm, const Vec3& light)
      : r_(renderer), tm_(tm), light_(light.Normalised()) {}

  int V(const Vec3& local) { return r_.AddVertex(tm_.TransformPoint(local)); }

  void Tri(const Vec3& a, const Vec3& b, const Vec3& c, uint16_t colour) {
    const Vec3 n = (b - a).Cross(c - a).Normalised();
    const float d = 0.35f + 0.65f * Maximum(0.0f, n.Dot(light_));
    const int i0 = V(a), i1 = V(b), i2 = V(c);
    r_.AddTriangle(i0, i1, i2, ScaleColour(colour, d));
  }
  void Quad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, uint16_t colour) {
    Tri(a, b, c, colour);
    Tri(a, c, d, colour);
  }

  void Box(const Vec3& centre, const Vec3& half, uint16_t colour) {
    const Vec3 p000(centre.x - half.x, centre.y - half.y, centre.z - half.z);
    const Vec3 p100(centre.x + half.x, centre.y - half.y, centre.z - half.z);
    const Vec3 p010(centre.x - half.x, centre.y + half.y, centre.z - half.z);
    const Vec3 p110(centre.x + half.x, centre.y + half.y, centre.z - half.z);
    const Vec3 p001(centre.x - half.x, centre.y - half.y, centre.z + half.z);
    const Vec3 p101(centre.x + half.x, centre.y - half.y, centre.z + half.z);
    const Vec3 p011(centre.x - half.x, centre.y + half.y, centre.z + half.z);
    const Vec3 p111(centre.x + half.x, centre.y + half.y, centre.z + half.z);
    Quad(p001, p101, p111, p011, colour);  // top
    Quad(p000, p010, p110, p100, colour);  // bottom
    Quad(p000, p100, p101, p001, colour);  // -y
    Quad(p010, p011, p111, p110, colour);  // +y
    Quad(p000, p001, p011, p010, colour);  // -x
    Quad(p100, p110, p111, p101, colour);  // +x
  }

 private:
  Renderer& r_;
  Transform tm_;
  Vec3 light_;
};

#endif
