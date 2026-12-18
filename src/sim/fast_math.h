// Hardware-float fast approximations for the flight model hot path. Each has
// been checked against libm over the flight envelope (see pc/physics_test.cpp
// and the trajectory reference gate); they avoid ESP32's very slow libm
// powf/atan2f/sinf routines (powf measured 14.7 us/call on the CYD).
#ifndef PICASIM_FAST_MATH_H
#define PICASIM_FAST_MATH_H

#include <math.h>
#include <stdint.h>

namespace fastmath {
const float kPi = 3.14159265358979323846f;
const float kHalfPi = kPi * 0.5f;

// degree-5 minimax polynomial for atan(x)/x on [0,1]; max error 4.9e-6 rad.
inline float Atan2(float y, float x) {
  const float ax = fabsf(x), ay = fabsf(y);
  if (ax == 0.0f && ay == 0.0f) return 0.0f;
  float a;
  if (ay <= ax) {
    const float t = ay / ax, u = t * t;
    a = t * (1.0f + u * (-0.332923442f + u * (0.194929563f +
        u * (-0.119329154f + u * (0.0554457064f + u * (-0.0127294313f))))));
  } else {
    const float t = ax / ay, u = t * t;
    a = kHalfPi - t * (1.0f + u * (-0.332923442f + u * (0.194929563f +
        u * (-0.119329154f + u * (0.0554457064f + u * (-0.0127294313f))))));
  }
  if (x < 0.0f) a = kPi - a;
  return y < 0.0f ? -a : a;
}

// degree-13 odd polynomial on [-pi,pi] (max error 4e-9) with Cody-Waite split
// 2*pi range reduction (residual <2e-7 rad at 500 rad).
inline float Sin(float x) {
  int k = (int)(x * 0.15915494309189535f + (x >= 0.0f ? 0.5f : -0.5f));
  const float fk = (float)k;
  const float y = (x - fk * 6.28125f) - fk * 0.00193530718f;
  const float y2 = y * y;
  return y * (0.999999995973f + y2 * (-0.166666650436f + y2 * (0.00833331451342f +
         y2 * (-0.000198403112299f + y2 * (2.75322948138e-6f + y2 * (-2.47016359198e-8f +
         y2 * 1.35333593003e-10f))))));
}
inline float Cos(float x) { return Sin(x + kHalfPi); }

// 2^x: degree-6 polynomial on [0,1] (abs error 2.7e-9) times a bit-built power.
inline float Exp2(float x) {
  int i = (int)x;
  if ((float)i > x) --i;  // floor
  if (i < -126) return 0.0f;
  if (i > 127) i = 127;
  const float f = x - (float)i;
  float p = 0.000218775045732f;
  p = p * f + 0.00123878215335f;
  p = p * f + 0.00968458044673f;
  p = p * f + 0.0554804263284f;
  p = p * f + 0.240230502044f;
  p = p * f + 0.693146928693f;
  p = p * f + 1.00000000259f;
  union {
    float f;
    uint32_t u;
  } scale;
  scale.u = (uint32_t)(i + 127) << 23;
  return p * scale.f;
}

// log2(x) for x > 0: degree-8 polynomial on [1,2] (abs error 4.9e-8) + exponent.
inline float Log2(float x) {
  union {
    float f;
    uint32_t u;
  } v;
  v.f = x;
  const int e = (int)((v.u >> 23) & 0xFFu) - 127;
  v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;
  const float m = v.f;
  float p = -0.0088746966596f;
  p = p * m + 0.121275080679f;
  p = p * m - 0.734968312528f;
  p = p * m + 2.59924785686f;
  p = p * m - 5.94110966642f;
  p = p * m + 9.20200508169f;
  p = p * m - 9.94671092941f;
  p = p * m + 8.13017465666f;
  p = p * m - 3.42103902200f;
  return p + (float)e;
}

inline float Pow(float x, float power) { return Exp2(power * Log2(x)); }
}  // namespace fastmath

#endif
