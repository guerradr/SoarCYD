// Small float math library for the CYD port.
// Conventions match PicaSim (Framework/Helpers.h): matrices are stored as
// PicaSim stores them and RotateVec(v) computes the row-vector product v*M, so
// code ported from PicaSim keeps its meaning. Transform A*B applies A first.
#ifndef PICASIM_MATH3D_H
#define PICASIM_MATH3D_H

#include <math.h>
#include <stdint.h>

struct Mat3;

struct Vec3 {
  float x, y, z;
  constexpr Vec3() : x(0), y(0), z(0) {}
  constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
  Vec3 operator+(const Vec3& v) const { return Vec3(x + v.x, y + v.y, z + v.z); }
  Vec3 operator-(const Vec3& v) const { return Vec3(x - v.x, y - v.y, z - v.z); }
  Vec3 operator-() const { return Vec3(-x, -y, -z); }
  Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }
  Vec3 operator/(float s) const { float i = 1.0f / s; return Vec3(x * i, y * i, z * i); }
  Vec3& operator+=(const Vec3& v) { x += v.x; y += v.y; z += v.z; return *this; }
  Vec3& operator-=(const Vec3& v) { x -= v.x; y -= v.y; z -= v.z; return *this; }
  Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
  float Dot(const Vec3& v) const { return x * v.x + y * v.y + z * v.z; }
  Vec3 Cross(const Vec3& v) const { return Vec3(y * v.z - z * v.y, z * v.x - x * v.z, x * v.y - y * v.x); }
  float LengthSquared() const { return x * x + y * y + z * z; }
  float Length() const { return sqrtf(LengthSquared()); }
  Vec3 Normalised() const { float l = Length(); return l > 0.0f ? *this / l : Vec3(0, 0, 0); }
  void Normalise() { *this = Normalised(); }
};
inline Vec3 operator*(float s, const Vec3& v) { return v * s; }

//==============================================================================
// Stored like PicaSim's Transform::m: row-vector convention (v * M).
struct Mat3 {
  Vec3 r0, r1, r2;
  constexpr Mat3() : r0(1, 0, 0), r1(0, 1, 0), r2(0, 0, 1) {}
  constexpr Mat3(const Vec3& x, const Vec3& y, const Vec3& z) : r0(x), r1(y), r2(z) {}
  const Vec3& RowX() const { return r0; }
  const Vec3& RowY() const { return r1; }
  const Vec3& RowZ() const { return r2; }
  // v * M (row-vector product, as PicaSim's Transform::RotateVec)
  Vec3 RotateVec(const Vec3& v) const {
    return Vec3(r0.x * v.x + r1.x * v.y + r2.x * v.z,
                r0.y * v.x + r1.y * v.y + r2.y * v.z,
                r0.z * v.x + r1.z * v.y + r2.z * v.z);
  }
  Mat3 Transposed() const {
    return Mat3(Vec3(r0.x, r1.x, r2.x), Vec3(r0.y, r1.y, r2.y), Vec3(r0.z, r1.z, r2.z));
  }
  // Same stored result as PicaSim's Transform::operator* (row i = row i of this times o).
  Mat3 operator*(const Mat3& o) const { return Mat3(o.RotateVec(r0), o.RotateVec(r1), o.RotateVec(r2)); }
  // PicaSim's SetAxisAngle: transposed Rodrigues formula.
  static Mat3 AxisAngle(const Vec3& axis, float angle) {
    const Vec3 a = axis.Normalised();
    const float c = cosf(angle), s = sinf(angle), omc = 1.0f - c;
    const float x = a.x, y = a.y, z = a.z;
    return Mat3(Vec3(c + x * x * omc, x * y * omc + z * s, x * z * omc - y * s),
                Vec3(y * x * omc - z * s, c + y * y * omc, y * z * omc + x * s),
                Vec3(z * x * omc + y * s, z * y * omc - x * s, c + z * z * omc));
  }
  static Mat3 Identity() { return Mat3(); }
};

//==============================================================================
struct Transform {
  Mat3 m;
  Vec3 t;
  constexpr Transform() : m(), t() {}
  constexpr Transform(const Mat3& m_, const Vec3& t_) : m(m_), t(t_) {}
  const Vec3& RowX() const { return m.r0; }
  const Vec3& RowY() const { return m.r1; }
  const Vec3& RowZ() const { return m.r2; }
  const Vec3& GetTrans() const { return t; }
  void SetTrans(const Vec3& p) { t = p; }
  // PicaSim's GetTranspose only transposes the rotation, keeping t.
  Transform GetTranspose() const { return Transform(m.Transposed(), t); }
  Vec3 RotateVec(const Vec3& v) const { return m.RotateVec(v); }
  // v * M + t
  Vec3 TransformPoint(const Vec3& v) const { return m.RotateVec(v) + t; }
  // Applies this first, then o (PicaSim semantics).
  Transform operator*(const Transform& o) const { return Transform(m * o.m, o.TransformPoint(t)); }
};

//==============================================================================
template <typename T>
inline T ClampToRange(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float Minimum(float a, float b) { return a < b ? a : b; }
inline float Maximum(float a, float b) { return a > b ? a : b; }
inline float Square(float a) { return a * a; }
inline float DegreesToRadians(float d) { return d * 0.017453292519943295f; }
inline float RadiansToDegrees(float r) { return r * 57.29577951308232f; }

#endif
