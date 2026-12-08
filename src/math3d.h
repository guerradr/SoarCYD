// Small float math library for the CYD port.
// Layout matches PicaSim's Marmalade-era types: a Transform has three rows
// (RowX forward, RowY left, RowZ up) and a translation.
#ifndef PICASIM_MATH3D_H
#define PICASIM_MATH3D_H

#include <math.h>
#include <stdint.h>

struct Vec3 {
  float x, y, z;
  Vec3() : x(0), y(0), z(0) {}
  Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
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
struct Mat3 {
  Vec3 r0, r1, r2;  // rows: RowX, RowY, RowZ
  Mat3() : r0(1, 0, 0), r1(0, 1, 0), r2(0, 0, 1) {}
  Mat3(const Vec3& x, const Vec3& y, const Vec3& z) : r0(x), r1(y), r2(z) {}
  const Vec3& RowX() const { return r0; }
  const Vec3& RowY() const { return r1; }
  const Vec3& RowZ() const { return r2; }
  Vec3 RotateVec(const Vec3& v) const { return Vec3(r0.Dot(v), r1.Dot(v), r2.Dot(v)); }
  // Inverse rotation (transpose).
  Vec3 RotateVecInv(const Vec3& v) const { return r0 * v.x + r1 * v.y + r2 * v.z; }
  Mat3 Transposed() const {
    return Mat3(Vec3(r0.x, r1.x, r2.x), Vec3(r0.y, r1.y, r2.y), Vec3(r0.z, r1.z, r2.z));
  }
  Mat3 operator*(const Mat3& m) const {
    return Mat3(RotateVec(m.r0), RotateVec(m.r1), RotateVec(m.r2));
  }
  // Axis-angle rotation, right-handed, angle in radians.
  static Mat3 AxisAngle(const Vec3& axis, float angle) {
    const Vec3 a = axis.Normalised();
    const float c = cosf(angle), s = sinf(angle), t = 1.0f - c;
    const float x = a.x, y = a.y, z = a.z;
    return Mat3(Vec3(t * x * x + c, t * x * y - s * z, t * x * z + s * y),
                Vec3(t * x * y + s * z, t * y * y + c, t * y * z - s * x),
                Vec3(t * x * z - s * y, t * y * z + s * x, t * z * z + c));
  }
  static Mat3 EulerXYZ(float rx, float ry, float rz) {
    return AxisAngle(Vec3(1, 0, 0), rx) * AxisAngle(Vec3(0, 1, 0), ry) * AxisAngle(Vec3(0, 0, 1), rz);
  }
};

//==============================================================================
struct Transform {
  Mat3 m;
  Vec3 t;
  Transform() : m(), t() {}
  Transform(const Mat3& m_, const Vec3& t_) : m(m_), t(t_) {}
  const Vec3& RowX() const { return m.r0; }
  const Vec3& RowY() const { return m.r1; }
  const Vec3& RowZ() const { return m.r2; }
  const Vec3& GetTrans() const { return t; }
  void SetTrans(const Vec3& p) { t = p; }
  Transform GetTranspose() const { return Transform(m.Transposed(), m.RotateVecInv(-t)); }
  Vec3 RotateVec(const Vec3& v) const { return m.RotateVec(v); }
  Vec3 TransformPoint(const Vec3& v) const { return m.RotateVec(v) + t; }
  Transform operator*(const Transform& o) const {
    return Transform(m * o.m, m.RotateVec(o.t) + t);
  }
};

//==============================================================================
struct Quat {
  float w, x, y, z;
  Quat() : w(1), x(0), y(0), z(0) {}
  Quat(float w_, float x_, float y_, float z_) : w(w_), x(x_), y(y_), z(z_) {}
  static Quat AxisAngle(const Vec3& axis, float angle) {
    const Vec3 a = axis.Normalised();
    const float s = sinf(0.5f * angle);
    return Quat(cosf(0.5f * angle), a.x * s, a.y * s, a.z * s);
  }
  Vec3 Rotate(const Vec3& v) const {
    const Vec3 u(x, y, z);
    return u * (2.0f * u.Dot(v)) + v * (w * w - u.Dot(u)) + u.Cross(v) * (2.0f * w);
  }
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
