#include "renderer.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../sim/fast_math.h"
#include "font5x7.h"
#include "fxaa.h"

#if defined(ARDUINO)
#include <Arduino.h>
static inline uint32_t FlushNowUs() { return micros(); }
#else
static inline uint32_t FlushNowUs() { return 0; }
#endif

namespace {
// Focal length and projection for an arbitrary target size, so the same
// rasteriser can fill the screen or the small attitude window.
inline float FocalLength(int h, const Camera& cam) {
  return (h * 0.5f) / tanf(cam.fovY * 0.5f);
}

inline RenderSVert ProjectPoint(int w, int h, float focal, const RenderVVert& v) {
  RenderSVert s;
  const float iz = 1.0f / v.z;
  s.x = w * 0.5f + focal * v.x * iz;
  s.y = h * 0.5f - focal * v.y * iz;
  s.invw = iz;
  return s;
}

inline RenderVVert LerpV(const RenderVVert& a, const RenderVVert& b, float t) {
  return RenderVVert{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

inline uint16_t Lerp565(uint16_t a, uint16_t b, float t) {
  const int ar = (a >> 11) & 0x1F, ag = (a >> 5) & 0x3F, ab = a & 0x1F;
  const int br = (b >> 11) & 0x1F, bg = (b >> 5) & 0x3F, bb = b & 0x1F;
  const int r = (int)(ar + (br - ar) * t);
  const int g = (int)(ag + (bg - ag) * t);
  const int bl = (int)(ab + (bb - ab) * t);
  return (uint16_t)((r << 11) | (g << 5) | bl);
}

// v0.42 item 2: smooth three-stop sky gradient. A linear top->horizon ramp
// looked flat and banded; this eases into a richer mid-sky and a softer
// horizon haze, and is shared by the backdrop fill and the terrain rim fade so
// the two never disagree at the silhouette.
inline uint16_t SkyGradientColour(uint16_t top, uint16_t horizon, float t) {
  if (t <= 0.0f) return top;
  if (t >= 1.0f) return horizon;
  const float u = t * (0.35f + 0.65f * t);
  const uint16_t mid = Lerp565(top, horizon, 0.45f);
  if (u < 0.62f) return Lerp565(top, mid, u * (1.0f / 0.62f));
  return Lerp565(mid, horizon, (u - 0.62f) * (1.0f / 0.38f));
}

// v0.42 item 3: a handful of distant clouds in the analytic sky. Positions and
// sizes are generated procedurally around the horizon (no flash rodata table,
// no persistent buffer); the per-frame projection list is a tiny stack array.
// Clouds are painted into the sky background before the 3D pass and clipped
// against the skyline rows, so terrain and the sun obscure them correctly;
// photo sites keep their own photographed clouds.
struct CloudScreen {
  float cx, cy, rx, ry;
};

// Fast atan2 for the exact fallback cells near a pole. A degree-3 minimax
// polynomial for atan(x)/x on [0,1] is within 0.00024 rad (0.014 deg), far
// inside the 0.25 deg budget, and uses hardware float multiply/add/divide
// instead of libm's slow atan2f (~4x faster overall on the CYD).
inline float FastAtanUnit(float x) {  // 0 <= x <= 1
  const float u = x * x;
  return x * (1.0f + u * (-0.326086445f + u * (0.155323199f + u * (-0.0440791591f))));
}

inline float FastAtan2f(float y, float x) {
  const float ax = fabsf(x), ay = fabsf(y);
  if (ax == 0.0f && ay == 0.0f) return 0.0f;
  float a;
  if (ay <= ax)
    a = FastAtanUnit(ay / ax);
  else
    a = 1.57079633f - FastAtanUnit(ax / ay);
  if (x < 0.0f) a = 3.14159265f - a;
  return y < 0.0f ? -a : a;
}

// Photofield spherical sampler: screen-space knots every 16 pixels hold the
// exact azimuth/elevation bin coordinate of dense spherical rays; each pixel
// bilinearly interpolates between them. 16 divides both screen dimensions, so
// cell and weight are bit operations (no tables, saving ~3 KB of DRAM). Kept
// as fixed-point bin units (Q8): a few integer multiplies and shifts, no trig.
// Away from a pole the worst direction error is <=0.23 deg up to a 70 deg lens
// (fovY 1.22). Cells whose corner azimuths spread more than 22 deg are marked
// in sPhotoExactMask (this happens only around the zenith/nadir in steep
// views, where azimuth winds around a singularity); those cells alone use the
// exact per-pixel ray with FastAtan2f. pc/photo_test checks the mapping.
const int kPhotoSpacingShift = 4;
const int kPhotoSpacing = 1 << kPhotoSpacingShift;
const int kPhotoMaxCellsX = SCR_W / kPhotoSpacing;
const int kPhotoMaxCellsY = SCR_H / kPhotoSpacing;
const int kPhotoMaxKnotsX = kPhotoMaxCellsX + 1;
const int kPhotoMaxKnotsY = kPhotoMaxCellsY + 1;
static_assert(SCR_W % kPhotoSpacing == 0 && SCR_H % kPhotoSpacing == 0,
              "photo knot grid needs screen dimensions divisible by spacing");
static int32_t sPhotoAzK[kPhotoMaxKnotsY][kPhotoMaxKnotsX];
static int32_t sPhotoElK[kPhotoMaxKnotsY][kPhotoMaxKnotsX];
static uint32_t sPhotoExactMask[kPhotoMaxCellsY];
}  // namespace

//==============================================================================
void Camera::Update() {
  forward.Normalise();
  Vec3 u = up - forward * up.Dot(forward);
  if (u.LengthSquared() < 1e-8f) u = fabsf(forward.z) < 0.9f ? Vec3(0, 0, 1) : Vec3(0, 1, 0);
  u.Normalise();
  // True screen right in PicaSim's world (X forward, Y left, Z up).
  const Vec3 r = forward.Cross(u);
  view = Mat3(r, u, forward);
  up = u;
}

//==============================================================================
void Renderer::Begin(const Camera& camera, BandDisplay* display) {
  cam_ = camera;
  display_ = display;
  w_ = SCR_W;
  h_ = SCR_H;
  bandH_ = BAND_HEIGHT;
  out_ = nullptr;
  nv_ = nt_ = nc_ = no_ = 0;
  dropped_ = 0;
}

//==============================================================================
void Renderer::BeginOffscreen(const Camera& camera, int w, int h) {
  cam_ = camera;
  display_ = nullptr;
  // The offscreen target has its own flat background: no panorama, no skyline.
  photo_ = nullptr;
  skyline_ = nullptr;
  skylineN_ = 0;
  w_ = w;
  h_ = h;
  bandH_ = h;  // one band: the target is small
  out_ = nullptr;
  nv_ = nt_ = nc_ = no_ = 0;
  dropped_ = 0;
}

//==============================================================================
void Renderer::FlushTo(uint16_t* out) {
  out_ = out;
  Flush();
  out_ = nullptr;
}

//==============================================================================
int Renderer::AddVertex(const Vec3& world) {
  if (nv_ >= MAX_VERTS) {
    dropped_++;
    return MAX_VERTS - 1;
  }
  const Vec3 d = world - cam_.pos;
  RenderVVert& v = vv_[nv_];
  v.x = cam_.view.r0.Dot(d);
  v.y = cam_.view.r1.Dot(d);
  v.z = cam_.view.r2.Dot(d);
  sv_[nv_] = ProjectPoint(w_, h_, FocalLength(h_, cam_), v);
  return nv_++;
}

//==============================================================================
void Renderer::SetVertexColour(int index, uint16_t colour) {
  if (index >= 0 && index < MAX_VERTS) vcol_[index] = colour;
}

//==============================================================================
void Renderer::AddTriangleSmooth(int i0, int i1, int i2) {
  AddTriangleImpl(i0, i1, i2, false);
}

//==============================================================================
void Renderer::AddDepthTriangle(int i0, int i1, int i2) {
  AddTriangleImpl(i0, i1, i2, true);
}

//==============================================================================
void Renderer::AddTriangleImpl(int i0, int i1, int i2, bool depthOnly) {
  const RenderVVert in[3] = {vv_[i0], vv_[i1], vv_[i2]};
  const uint16_t colours[3] = {vcol_[i0], vcol_[i1], vcol_[i2]};
  const float nearZ = cam_.nearZ;
  int inside = 0;
  for (int i = 0; i != 3; ++i) inside += in[i].z >= nearZ ? 1 : 0;
  if (inside == 0) return;

  if (inside == 3) {
    if (nt_ >= MAX_TRIS) {
      dropped_++;
      return;
    }
    STri& t = tris_[nt_++];
    t.v[0] = (uint16_t)i0;
    t.v[1] = (uint16_t)i1;
    t.v[2] = (uint16_t)i2;
    t.depthOnly = depthOnly ? 1 : 0;
    return;
  }

  // Near-plane clip (Sutherland-Hodgman), then fan-triangulate.
  RenderVVert poly[4];
  uint16_t polyCol[4];
  int n = 0;
  for (int i = 0; i != 3; ++i) {
    const RenderVVert& a = in[i];
    const RenderVVert& b = in[(i + 1) % 3];
    const uint16_t ca = colours[i];
    const float da = a.z - nearZ;
    const float db = b.z - nearZ;
    if (da >= 0.0f) {
      polyCol[n] = ca;
      poly[n++] = a;
    }
    if ((da >= 0.0f) != (db >= 0.0f)) {
      const float t = da / (da - db);
      polyCol[n] = ca;
      poly[n++] = LerpV(a, b, t);
    }
  }
  for (int i = 1; i + 1 < n; ++i) {
    const uint16_t triCol[3] = {polyCol[0], polyCol[i], polyCol[i + 1]};
    AddClipped(poly[0], poly[i], poly[i + 1], triCol, depthOnly);
  }
}

//==============================================================================
void Renderer::AddTriangle(int i0, int i1, int i2, uint16_t colour) {
  vcol_[i0] = colour;
  vcol_[i1] = colour;
  vcol_[i2] = colour;
  AddTriangleSmooth(i0, i1, i2);
}

//==============================================================================
void Renderer::AddClipped(const RenderVVert& a, const RenderVVert& b, const RenderVVert& c,
                          const uint16_t colours[3], bool depthOnly) {
  const float focal = FocalLength(h_, cam_);
  const RenderSVert s0 = ProjectPoint(w_, h_, focal, a);
  const RenderSVert s1 = ProjectPoint(w_, h_, focal, b);
  const RenderSVert s2 = ProjectPoint(w_, h_, focal, c);
  // Near-plane clipping produces many triangles that are entirely off screen;
  // reject them before they fill the buffer.
  const float minX = Minimum(s0.x, Minimum(s1.x, s2.x));
  const float maxX = Maximum(s0.x, Maximum(s1.x, s2.x));
  const float minY = Minimum(s0.y, Minimum(s1.y, s2.y));
  const float maxY = Maximum(s0.y, Maximum(s1.y, s2.y));
  if (maxX < 0.0f || minX > w_ - 1 || maxY < 0.0f || minY > h_ - 1) return;
  if (nc_ >= MAX_CLIPPED) {
    dropped_++;
    return;
  }
  CTri& t = clipped_[nc_++];
  for (int i = 0; i != 3; ++i) t.c[i] = colours[i];
  t.s[0] = s0;
  t.s[1] = s1;
  t.s[2] = s2;
  t.depthOnly = depthOnly ? 1 : 0;
}

//==============================================================================
void Renderer::RasteriseTriangle(const RenderSVert& a, const RenderSVert& b, const RenderSVert& c,
                                 const uint16_t colours[3], uint16_t* colourBuf,
                                 uint16_t* depthBuf, int bandY, int bandH, bool depthOnly) {
#ifdef RASTER_DEBUG
  printf("tri (%.2f,%.2f) (%.2f,%.2f) (%.2f,%.2f) band %d\n", a.x, a.y, b.x, b.y, c.x, c.y, bandY);
#endif
  const float minX = a.x < b.x ? (a.x < c.x ? a.x : c.x) : (b.x < c.x ? b.x : c.x);
  const float maxX = a.x > b.x ? (a.x > c.x ? a.x : c.x) : (b.x > c.x ? b.x : c.x);
  const float minY = a.y < b.y ? (a.y < c.y ? a.y : c.y) : (b.y < c.y ? b.y : c.y);
  const float maxY = a.y > b.y ? (a.y > c.y ? a.y : c.y) : (b.y > c.y ? b.y : c.y);
  if (depthOnly) {
    // Depth-only surfaces only matter where a colour triangle can be drawn;
    // the caller clipped this box to the frame's colour geometry. On the
    // photofield that is the glider/shadow, so the heightfield costs almost
    // nothing instead of rasterising the whole panel.
    if (maxX < (float)depthClipX0_ || minX > (float)depthClipX1_ ||
        maxY < (float)depthClipY0_ || minY > (float)depthClipY1_)
      return;
  }
  const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
  if (area == 0.0f) return;
  const float invArea = 1.0f / area;
  // Colour channel weights, pre-multiplied by 1/area.
  const float ar = ((colours[0] >> 11) & 0x1F) * invArea, ag = ((colours[0] >> 5) & 0x3F) * invArea,
              ab = (colours[0] & 0x1F) * invArea;
  const float br = ((colours[1] >> 11) & 0x1F) * invArea, bg = ((colours[1] >> 5) & 0x3F) * invArea,
              bb = (colours[1] & 0x1F) * invArea;
  const float cr = ((colours[2] >> 11) & 0x1F) * invArea, cg = ((colours[2] >> 5) & 0x3F) * invArea,
              cb = (colours[2] & 0x1F) * invArea;

  int y0 = (int)ceilf(minY);
  int y1 = (int)floorf(maxY);
  if (y0 < bandY) y0 = bandY;
  if (y1 > bandY + bandH - 1) y1 = bandY + bandH - 1;
  int x0 = (int)ceilf(minX);
  int x1 = (int)floorf(maxX);
  if (x0 < 0) x0 = 0;
  if (x1 > w_ - 1) x1 = w_ - 1;
  if (depthOnly) {
    if (x0 < depthClipX0_) x0 = depthClipX0_;
    if (x1 > depthClipX1_) x1 = depthClipX1_;
    if (y0 < depthClipY0_) y0 = depthClipY0_;
    if (y1 > depthClipY1_) y1 = depthClipY1_;
  }
  if (y0 > y1 || x0 > x1) return;

  // Edge functions E(p) = (b-a) x (p-a); each is proportional to the opposite vertex's
  // weight.
  const float e0dx = b.x - a.x, e0dy = b.y - a.y;
  const float e1dx = c.x - b.x, e1dy = c.y - b.y;
  const float e2dx = a.x - c.x, e2dy = a.y - c.y;
  // Inverse edge lengths: turn w values into pixel distances.
  const float l0 = 1.0f / sqrtf(e0dx * e0dx + e0dy * e0dy);
  const float l1 = 1.0f / sqrtf(e1dx * e1dx + e1dy * e1dy);
  const float l2 = 1.0f / sqrtf(e2dx * e2dx + e2dy * e2dy);
  // Conservative edge test: a pixel within 0.05 px of every edge counts as
  // inside, so two triangles sharing an edge both cover it and no crack can
  // open between them. Overdraw is harmless (opaque, depth-tested).
  const float eps0 = 0.05f / l0, eps1 = 0.05f / l1, eps2 = 0.05f / l2;
  // Wireframe mode draws only pixels within ~1.2 px of an edge.
  const bool wire = wireframe_;
  // The edge tests are solved for x per row instead of being evaluated per
  // pixel: each test is linear in x, so their intersection is one span. This
  // was the rasteriser's hot spot, because a large terrain triangle used to
  // test every pixel of its bounding box.
  const float sgn = area > 0.0f ? 1.0f : -1.0f;

  for (int y = y0; y <= y1; ++y) {
    const float py = (float)y + 0.5f;
    const float px = (float)x0 + 0.5f;
    float w0 = e0dx * (py - a.y) - e0dy * (px - a.x);
    float w1 = e1dx * (py - b.y) - e1dy * (px - b.x);
    float w2 = e2dx * (py - c.y) - e2dy * (px - c.x);

    // Intersect the three half-lines w >= -eps (after flipping by the winding).
    float lo = (float)x0, hi = (float)x1;
    bool row = true;
    {
      const float w[3] = {w0, w1, w2};
      const float edy[3] = {e0dy, e1dy, e2dy};
      const float eps[3] = {eps0, eps1, eps2};
      for (int e = 0; e != 3; ++e) {
        const float A = sgn * w[e];
        const float B = -sgn * edy[e];
        if (fabsf(B) < 1e-6f) {
          if (A < -eps[e]) row = false;
          continue;
        }
        const float bound = (float)x0 + (-eps[e] - A) / B;
        if (B > 0.0f)
          lo = Maximum(lo, bound);
        else
          hi = Minimum(hi, bound);
      }
    }
    if (!row) continue;
    int xs = (int)ceilf(lo), xe = (int)floorf(hi);
    if (xs < x0) xs = x0;
    if (xe > x1) xe = x1;
    if (xs > xe) continue;

    const int dx = xs - x0;
    w0 -= e0dy * dx;
    w1 -= e1dy * dx;
    w2 -= e2dy * dx;

    const int rowIdx = (y - bandY) * w_;
    uint16_t* col = colourBuf + rowIdx;
    uint16_t* dep = depthBuf + rowIdx;

    if (depthOnly) {
      // Depth-only pass (heightfield occluder): no colour fetch or write.
      float invw = (w0 * a.invw + w1 * b.invw + w2 * c.invw) * invArea;
      const float invwStep = -(e0dy * a.invw + e1dy * b.invw + e2dy * c.invw) * invArea;
      for (int x = xs; x <= xe; ++x) {
        const float v = invw * 16384.0f;
        const uint16_t d = (uint16_t)(v < 0.0f ? 0.0f : (v > 65535.0f ? 65535.0f : v));
        if (d > dep[x]) dep[x] = d;
        invw += invwStep;
      }
      continue;
    }

    if (wire) {
      for (int x = xs; x <= xe; ++x) {
        const float invw = (w0 * a.invw + w1 * b.invw + w2 * c.invw) * invArea;
        const uint16_t d = (uint16_t)ClampToRange(invw * 16384.0f, 0.0f, 65535.0f);
        if (d > dep[x]) {
          const float m = Minimum(fabsf(w0) * l0, Minimum(fabsf(w1) * l1, fabsf(w2) * l2));
          if (m < 1.2f) {
            dep[x] = d;
            col[x] = 0xFFFF;
          }
        }
        w0 -= e0dy;
        w1 -= e1dy;
        w2 -= e2dy;
      }
      continue;
    }

    // All the interpolants are linear in x, so one step per pixel replaces the
    // per-pixel multiply chain. Only the depth needs clamping; the colour
    // channels are masked, which also keeps rounding drift harmless.
    float invw = (w0 * a.invw + w1 * b.invw + w2 * c.invw) * invArea;
    const float invwStep = -(e0dy * a.invw + e1dy * b.invw + e2dy * c.invw) * invArea;
    float r = w0 * ar + w1 * br + w2 * cr;
    float g = w0 * ag + w1 * bg + w2 * cg;
    float bl = w0 * ab + w1 * bb + w2 * cb;
    const float rStep = -(e0dy * ar + e1dy * br + e2dy * cr);
    const float gStep = -(e0dy * ag + e1dy * bg + e2dy * cg);
    const float bStep = -(e0dy * ab + e1dy * bb + e2dy * cb);
    for (int x = xs; x <= xe; ++x) {
      float v = invw * 16384.0f;
      const uint16_t d = (uint16_t)(v < 0.0f ? 0.0f : (v > 65535.0f ? 65535.0f : v));
      if (d > dep[x]) {
        ++passed_;
        dep[x] = d;
        // Clamp, do not mask: interpolating at a triangle edge can push a
        // channel one step past its maximum, and masking would wrap it to
        // zero (saturated snow turned magenta). Same reason the depth above
        // is clamped. The +0.5 rounds instead of truncating, which keeps a
        // flat-filled colour exact and makes gradients a half step truer.
        const int rr = (int)(r + 0.5f), gg = (int)(g + 0.5f), bb2 = (int)(bl + 0.5f);
        col[x] = (uint16_t)(((rr < 0 ? 0 : (rr > 31 ? 31 : rr)) << 11) |
                            ((gg < 0 ? 0 : (gg > 63 ? 63 : gg)) << 5) |
                            (bb2 < 0 ? 0 : (bb2 > 31 ? 31 : bb2)));
      } else {
        ++rejected_;
      }
      invw += invwStep;
      r += rStep;
      g += gStep;
      bl += bStep;
    }
  }
}

//==============================================================================
void Renderer::AddOverlay(Overlay& o) {
  if (no_ >= MAX_OVERLAYS) return;
  overlays_[no_++] = o;
}

//==============================================================================
bool Renderer::OverlayAt(int index, OverlayInfo* out) const {
  if (!out || index < 0 || index >= no_) return false;
  const Overlay& o = overlays_[index];
  out->kind = (uint8_t)o.kind;
  out->x = o.x;
  out->y = o.y;
  out->w = o.w;
  out->h = o.h;
  out->colour = o.colour;
  out->scale = o.scale;
  size_t i = 0;
  for (; o.text[i] != 0 && i + 1 < sizeof(out->text); ++i) out->text[i] = o.text[i];
  out->text[i] = 0;
  return true;
}

//==============================================================================
void Renderer::Text(int x, int y, const char* text, uint16_t colour, uint8_t scale) {
  Overlay o;
  o.kind = Overlay::OV_TEXT;
  o.x = (int16_t)x;
  o.y = (int16_t)y;
  o.w = o.h = 0;
  o.colour = colour;
  o.scale = scale == 0 ? 1 : scale;
  size_t i = 0;
  for (; text[i] != 0 && i + 1 < sizeof(o.text); ++i) o.text[i] = text[i];
  o.text[i] = 0;
  AddOverlay(o);
}

//==============================================================================
void Renderer::TextOutlined(int x, int y, const char* text, uint16_t colour,
                            uint16_t outlineColour, uint8_t scale) {
  Overlay o;
  o.kind = Overlay::OV_TEXT_OUTLINE;
  o.x = (int16_t)x;
  o.y = (int16_t)y;
  o.w = o.h = 0;
  o.colour = colour;
  o.key = outlineColour;  // OV_TEXT_OUTLINE: outline colour (OV_IMAGE uses key)
  o.scale = scale == 0 ? 1 : scale;
  size_t i = 0;
  for (; text[i] != 0 && i + 1 < sizeof(o.text); ++i) o.text[i] = text[i];
  o.text[i] = 0;
  AddOverlay(o);
}

//==============================================================================
void Renderer::FillRect(int x, int y, int w, int h, uint16_t colour) {
  Overlay o;
  o.kind = Overlay::OV_RECT;
  o.x = (int16_t)x;
  o.y = (int16_t)y;
  o.w = (int16_t)w;
  o.h = (int16_t)h;
  o.colour = colour;
  o.scale = 1;
  o.text[0] = 0;
  AddOverlay(o);
}

//==============================================================================
void Renderer::FillRectAlpha(int x, int y, int w, int h, uint16_t colour, uint8_t alpha) {
  if (alpha == 0 || w <= 0 || h <= 0) return;
  if (alpha == 255) {
    FillRect(x, y, w, h, colour);
    return;
  }
  Overlay o;
  o.kind = Overlay::OV_RECT_ALPHA;
  o.x = (int16_t)x;
  o.y = (int16_t)y;
  o.w = (int16_t)w;
  o.h = (int16_t)h;
  o.colour = colour;
  o.scale = alpha;
  o.text[0] = 0;
  AddOverlay(o);
}

//==============================================================================
void Renderer::Line(int x0, int y0, int x1, int y1, uint16_t colour, uint8_t thickness) {
  Overlay o;
  o.kind = Overlay::OV_LINE;
  o.x = (int16_t)x0;
  o.y = (int16_t)y0;
  o.w = (int16_t)x1;
  o.h = (int16_t)y1;
  o.colour = colour;
  o.scale = thickness == 0 ? 1 : thickness;
  o.text[0] = 0;
  AddOverlay(o);
}

//==============================================================================
void Renderer::Ring(int cx, int cy, int radius, uint16_t colour) {
  Overlay o;
  o.kind = Overlay::OV_RING;
  o.x = (int16_t)cx;
  o.y = (int16_t)cy;
  o.w = (int16_t)radius;
  o.h = 0;
  o.colour = colour;
  o.scale = 1;
  o.text[0] = 0;
  AddOverlay(o);
}

//==============================================================================
void Renderer::Dot(int cx, int cy, int radius, uint16_t colour) {
  Overlay o;
  o.kind = Overlay::OV_DOT;
  o.x = (int16_t)cx;
  o.y = (int16_t)cy;
  o.w = (int16_t)radius;
  o.h = 0;
  o.colour = colour;
  o.scale = 1;
  o.text[0] = 0;
  AddOverlay(o);
}

//==============================================================================
void Renderer::Image(int x, int y, int w, int h, const uint16_t* pixels, uint16_t keyColour,
                     bool useKey) {
  Overlay o;
  o.kind = Overlay::OV_IMAGE;
  o.x = (int16_t)x;
  o.y = (int16_t)y;
  o.w = (int16_t)w;
  o.h = (int16_t)h;
  o.colour = 0;
  o.scale = 1;
  o.img = pixels;
  o.key = keyColour;
  o.keyed = useKey;
  o.text[0] = 0;
  AddOverlay(o);
}

//==============================================================================
void Renderer::DrawOverlays(uint16_t* colourBuf, int bandY, int bandH) {
  for (int i = 0; i != no_; ++i) {
    const Overlay& o = overlays_[i];
    switch (o.kind) {
      case Overlay::OV_TEXT: {
        const int s = o.scale;
        // Reject the whole string for bands it cannot touch (most bands).
        if (o.y + 7 * s <= bandY || o.y >= bandY + bandH) break;
        if (s == 1) {
          // HUD labels are scale 1: write glyph pixels directly without the
          // per-pixel scale loops.
          int cx = o.x;
          for (const char* p = o.text; *p != 0; ++p) {
            const uint8_t ch = (uint8_t)*p;
            for (int col = 0; col != 5; ++col) {
              const uint8_t bits = kFont5x7[ch * 5 + col];
              if (bits == 0) continue;
              const int px = cx + col;
              if (px < 0 || px >= w_) continue;
              for (int row = 0; row != 7; ++row) {
                if ((bits & (1u << row)) == 0) continue;
                const int py = o.y + row;
                if (py >= bandY && py < bandY + bandH)
                  colourBuf[(py - bandY) * w_ + px] = o.colour;
              }
            }
            cx += 6;
          }
          break;
        }
        int cx = o.x;
        for (const char* p = o.text; *p != 0; ++p) {
          const uint8_t ch = (uint8_t)*p;
          for (int col = 0; col != 5; ++col) {
            const uint8_t bits = kFont5x7[ch * 5 + col];
            for (int row = 0; row != 7; ++row) {
              if ((bits & (1 << row)) == 0) continue;
              const int px = cx + col * s;
              const int py = o.y + row * s;
              for (int yy = 0; yy != s; ++yy) {
                const int sy = py + yy - bandY;
                if (sy < 0 || sy >= bandH) continue;
                uint16_t* dst = colourBuf + sy * w_;
                for (int xx = 0; xx != s; ++xx) {
                  const int sx = px + xx;
                  if (sx >= 0 && sx < w_) dst[sx] = o.colour;
                }
              }
            }
          }
          cx += 6 * s;
        }
        break;
      }
      case Overlay::OV_TEXT_OUTLINE: {
        const int s = o.scale;
        // Expanded glyph bounds: each glyph pixel gets a 1 px outline.
        if (o.y - 1 + 7 * s <= bandY || o.y + 1 >= bandY + bandH) break;
        if (s == 1) {
          // Scale-1 HUD fast path: 4-neighbour outline, direct row writes.
          int cx = o.x;
          for (const char* p = o.text; *p != 0; ++p) {
            const uint8_t ch = (uint8_t)*p;
            for (int col = 0; col != 5; ++col) {
              const uint8_t bits = kFont5x7[ch * 5 + col];
              if (bits == 0) continue;
              const int px = cx + col;
              for (int row = 0; row != 7; ++row) {
                if ((bits & (1u << row)) == 0) continue;
                const int py = o.y + row;
                if (py >= bandY && py < bandY + bandH) {
                  uint16_t* dst = colourBuf + (py - bandY) * w_;
                  if (px > 0) dst[px - 1] = o.key;
                  if (px + 1 < w_) dst[px + 1] = o.key;
                }
                if (py - 1 >= bandY && py - 1 < bandY + bandH) {
                  if (px >= 0 && px < w_) colourBuf[(py - 1 - bandY) * w_ + px] = o.key;
                }
                if (py + 1 >= bandY && py + 1 < bandY + bandH) {
                  if (px >= 0 && px < w_) colourBuf[(py + 1 - bandY) * w_ + px] = o.key;
                }
              }
            }
            cx += 6;
          }
          cx = o.x;
          for (const char* p = o.text; *p != 0; ++p) {
            const uint8_t ch = (uint8_t)*p;
            for (int col = 0; col != 5; ++col) {
              const uint8_t bits = kFont5x7[ch * 5 + col];
              if (bits == 0) continue;
              const int px = cx + col;
              if (px < 0 || px >= w_) continue;
              for (int row = 0; row != 7; ++row) {
                if ((bits & (1u << row)) == 0) continue;
                const int py = o.y + row;
                if (py >= bandY && py < bandY + bandH)
                  colourBuf[(py - bandY) * w_ + px] = o.colour;
              }
            }
            cx += 6;
          }
          break;
        }
        // Generic scale fallback.
        int cx = o.x;
        for (const char* p = o.text; *p != 0; ++p) {
          const uint8_t ch = (uint8_t)*p;
          for (int col = 0; col != 5; ++col) {
            const uint8_t bits = kFont5x7[ch * 5 + col];
            if (bits == 0) continue;
            const int px = cx + col * s;
            for (int row = 0; row != 7; ++row) {
              if ((bits & (1u << row)) == 0) continue;
              const int py = o.y + row * s;
              for (int yy = py - 1; yy <= py + s; ++yy) {
                if (yy < bandY || yy >= bandY + bandH) continue;
                uint16_t* dst = colourBuf + (yy - bandY) * w_;
                for (int xx = px - 1; xx <= px + s; ++xx) {
                  if (xx >= px && xx < px + s && yy >= py && yy < py + s) continue;
                  if (xx >= 0 && xx < w_) dst[xx] = o.key;
                }
              }
            }
          }
          cx += 6 * s;
        }
        cx = o.x;
        for (const char* p = o.text; *p != 0; ++p) {
          const uint8_t ch = (uint8_t)*p;
          for (int col = 0; col != 5; ++col) {
            const uint8_t bits = kFont5x7[ch * 5 + col];
            if (bits == 0) continue;
            const int px = cx + col * s;
            for (int row = 0; row != 7; ++row) {
              if ((bits & (1u << row)) == 0) continue;
              const int py = o.y + row * s;
              for (int yy = 0; yy != s; ++yy) {
                const int y = py + yy;
                if (y < bandY || y >= bandY + bandH) continue;
                uint16_t* dst = colourBuf + (y - bandY) * w_;
                for (int xx = 0; xx != s; ++xx) {
                  const int x = px + xx;
                  if (x >= 0 && x < w_) dst[x] = o.colour;
                }
              }
            }
          }
          cx += 6 * s;
        }
        break;
      }
      case Overlay::OV_RECT: {
        const int y0 = Maximum(o.y, bandY);
        const int y1 = Minimum(o.y + o.h, bandY + bandH);
        const int x0 = Maximum(o.x, 0);
        const int x1 = Minimum(o.x + o.w, w_);
        if (x0 >= x1 || y0 >= y1) break;
        // Overlays are HUD/menu panels: fill two RGB565 pixels per 32-bit
        // store (handling odd alignment) so the panels cost far less raster.
        typedef uint32_t __attribute__((may_alias)) U32Alias;
        const uint16_t col = o.colour;
        const uint32_t pair = ((uint32_t)col << 16) | col;
        for (int y = y0; y < y1; ++y) {
          uint16_t* dst = colourBuf + (y - bandY) * w_ + x0;
          int n = x1 - x0;
          if (((uintptr_t)dst & 2u) != 0) {
            *dst++ = col;
            --n;
          }
          U32Alias* d32 = (U32Alias*)dst;
          while (n >= 2) {
            *d32++ = pair;
            n -= 2;
          }
          if (n != 0) *dst = col;
        }
        break;
      }
      case Overlay::OV_RECT_ALPHA: {
        const int y0 = Maximum(o.y, bandY);
        const int y1 = Minimum(o.y + o.h, bandY + bandH);
        const int x0 = Maximum(o.x, 0);
        const int x1 = Minimum(o.x + o.w, w_);
        if (x0 >= x1 || y0 >= y1) break;
        const int a = o.scale;
        const int ia = 256 - a;
        const int cr = (o.colour >> 11) & 0x1F;
        const int cg = (o.colour >> 5) & 0x3F;
        const int cb = o.colour & 0x1F;
        for (int y = y0; y < y1; ++y) {
          uint16_t* dst = colourBuf + (y - bandY) * w_ + x0;
          const int n = x1 - x0;
          for (int x = 0; x != n; ++x) {
            const uint16_t s = dst[x];
            const int r = ((((s >> 11) & 0x1F) * ia + cr * a) >> 8);
            const int g = ((((s >> 5) & 0x3F) * ia + cg * a) >> 8);
            const int b = (((s & 0x1F) * ia + cb * a) >> 8);
            dst[x] = (uint16_t)((r << 11) | (g << 5) | b);
          }
        }
        break;
      }
      case Overlay::OV_LINE: {
        const int th = o.scale;
        if (Maximum(o.y, o.h) + th <= bandY || Minimum(o.y, o.h) >= bandY + bandH) break;
        int x = o.x, y = o.y;
        const int x1 = o.w, y1 = o.h;
        const int dx = abs(x1 - x), sx = x < x1 ? 1 : -1;
        const int dy = -abs(y1 - y), sy = y < y1 ? 1 : -1;
        int err = dx + dy;
        for (;;) {
          for (int t = 0; t != th; ++t) {
            const int py = y + t;
            if (py < bandY || py >= bandY + bandH) continue;
            uint16_t* dst = colourBuf + (py - bandY) * w_;
            for (int u = 0; u != th; ++u) {
              const int px = x + u;
              if (px >= 0 && px < w_) dst[px] = o.colour;
            }
          }
          if (x == x1 && y == y1) break;
          const int e2 = 2 * err;
          if (e2 >= dy) {
            err += dy;
            x += sx;
          }
          if (e2 <= dx) {
            err += dx;
            y += sy;
          }
        }
        break;
      }
      case Overlay::OV_DOT:
      case Overlay::OV_RING: {
        const int r = o.w;
        for (int dy = -r; dy <= r; ++dy) {
          const int y = o.y + dy;
          if (y < bandY || y >= bandY + bandH) continue;
          const int half = (int)sqrtf((float)(r * r - dy * dy));
          uint16_t* dst = colourBuf + (y - bandY) * w_;
          if (o.kind == Overlay::OV_DOT) {
            for (int x = Maximum(o.x - half, 0); x <= Minimum(o.x + half, w_ - 1); ++x)
              dst[x] = o.colour;
          } else {
            const int xl = o.x - half, xr = o.x + half;
            if (xl >= 0 && xl < w_) dst[xl] = o.colour;
            if (xr >= 0 && xr < w_) dst[xr] = o.colour;
          }
        }
        break;
      }
      case Overlay::OV_IMAGE: {
        if (!o.img) break;
        if (o.y + o.h <= bandY || o.y >= bandY + bandH) break;
        for (int sy = 0; sy != o.h; ++sy) {
          const int y = o.y + sy;
          if (y < bandY || y >= bandY + bandH) continue;
          uint16_t* dst = colourBuf + (y - bandY) * w_;
          const uint16_t* src = o.img + sy * o.w;
          for (int sx = 0; sx != o.w; ++sx) {
            const int x = o.x + sx;
            if (x < 0 || x >= w_) continue;
            const uint16_t c = src[sx];
            if (o.keyed && c == o.key) continue;  // transparent: keep the scene
            dst[x] = c;
          }
        }
        break;
      }
    }
  }
}

//==============================================================================
// Insertion sort, nearest first, on the depth key each triangle already carries
// (the sum of its vertices' inverse w). In place: no extra buffer, and the
// lists are a few hundred entries, so an O(n^2) sort costs well under a
// millisecond and saves far more than that in rejected pixels.
void Renderer::SortNearFirst() {
  // Shell sort keeps the comparison count near n log n; the photofield's
  // depth-only heightfield mesh plus the glider pushes the list past a
  // thousand triangles, where the old O(n^2) insertion sort was measurable.
  static const int kGaps[] = {701, 301, 132, 57, 23, 10, 4, 1};
  for (int g = 0; g != 8; ++g) {
    const int gap = kGaps[g];
    for (int i = gap; i < nt_; ++i) {
      const STri t = tris_[i];
      const float key = sv_[t.v[0]].invw + sv_[t.v[1]].invw + sv_[t.v[2]].invw;
      int j = i;
      while (j >= gap) {
        const STri& o = tris_[j - gap];
        const float ok = sv_[o.v[0]].invw + sv_[o.v[1]].invw + sv_[o.v[2]].invw;
        if (ok >= key) break;
        tris_[j] = o;
        j -= gap;
      }
      tris_[j] = t;
    }
    for (int i = gap; i < nc_; ++i) {
      const CTri t = clipped_[i];
      const float key = t.s[0].invw + t.s[1].invw + t.s[2].invw;
      int j = i;
      while (j >= gap) {
        const CTri& o = clipped_[j - gap];
        if (o.s[0].invw + o.s[1].invw + o.s[2].invw >= key) break;
        clipped_[j] = o;
        j -= gap;
      }
      clipped_[j] = t;
    }
  }
}

//==============================================================================
uint16_t Renderer::BackdropColourAtRow(int y) const {
  if (h_ < 2) return skyHorizon_;
  if (y < 0) y = 0;
  if (y > h_ - 1) y = h_ - 1;
  const float focal = FocalLength(h_, cam_);
  const int horizonY = (int)(h_ * 0.5f + focal * (cam_.forward.z / cam_.up.z));
  // Above the horizon: haze over the distant ranges. Below: the near slope
  // fading to the valley floor. This is the colour the backdrop paints, and
  // the terrain rim fades into it.
  if (hasGround_ && fabsf(cam_.up.z) > 0.1f && y > horizonY) {
    const float gt = (float)(y - horizonY) / (float)(h_ - 1 - horizonY);
    return Lerp565(ground_, ScaleColour(ground_, 0.65f), gt);
  }
  return SkyGradientColour(skyTop_, skyHorizon_, (float)y / (float)(h_ - 1));
}

uint16_t Renderer::BackdropColourAtElevation(float elevation) const {
  const float pitch = asinf(ClampToRange(cam_.forward.z, -1.0f, 1.0f));
  const float focal = FocalLength(h_, cam_);
  return BackdropColourAtRow((int)(h_ * 0.5f - focal * tanf(elevation - pitch)));
}

uint16_t Renderer::BackdropColourAtDirection(const Vec3& rel) const {
  const float vz = cam_.view.r2.Dot(rel);
  if (vz <= 0.05f) return BackdropColourAtRow(rel.z > 0.0f ? 0 : h_ - 1);
  const float vy = cam_.view.r1.Dot(rel);
  const float focal = FocalLength(h_, cam_);
  return BackdropColourAtRow((int)(h_ * 0.5f - focal * (vy / vz)));
}

//==============================================================================
void Renderer::Flush() {
  // One depth buffer plus two colour band buffers: the second colour buffer
  // lets band N+1 rasterise while band N is still being pushed asynchronously
  // (DMA overlap, v0.43). Each band is SCR_W * BAND_HEIGHT words = 10 KB and
  // is allocated once from the heap (.bss is the scarce resource); if only one
  // colour buffer can be allocated the flush falls back to serialised bands.
  static uint16_t* colourBufs[2] = {nullptr, nullptr};
  static uint16_t* depthBuf = nullptr;
  static int colourBufCount = 0;
  if (!colourBufs[0]) {
    colourBufs[0] = (uint16_t*)malloc(sizeof(uint16_t) * SCR_W * BAND_HEIGHT);
    colourBufs[1] = (uint16_t*)malloc(sizeof(uint16_t) * SCR_W * BAND_HEIGHT);
    depthBuf = (uint16_t*)malloc(sizeof(uint16_t) * SCR_W * BAND_HEIGHT);
    if (!colourBufs[0] || !depthBuf) {
      free(colourBufs[0]);
      free(colourBufs[1]);
      free(depthBuf);
      colourBufs[0] = colourBufs[1] = depthBuf = nullptr;
      return;  // no memory: skip the frame
    }
    colourBufCount = colourBufs[1] ? 2 : 1;
  }
  rasterUs_ = pushUs_ = 0;
  passed_ = rejected_ = 0;
  const uint32_t tPre = FlushNowUs();

  // Near-to-far ordering. With a depth buffer the result is identical, but the
  // depth test then rejects occluded pixels before their colour is computed,
  // which is where the per-pixel cost goes when a slope covers the screen.
  SortNearFirst();

  // Depth-only occluders only matter where a colour triangle can be drawn.
  // Their rasterisation is clipped to the colour geometry's screen bounding
  // box: on the photofield that is just the glider and its shadow, so the
  // heightfield never scans the whole panel. Exact because no other pass reads
  // the depth buffer.
  bool hasDepth = false;
  for (int i = 0; i != nt_; ++i)
    if (tris_[i].depthOnly) {
      hasDepth = true;
      break;
    }
  if (!hasDepth)
    for (int i = 0; i != nc_; ++i)
      if (clipped_[i].depthOnly) {
        hasDepth = true;
        break;
      }
  if (hasDepth) {
    float bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
    bool any = false;
    for (int i = 0; i != nt_; ++i) {
      const STri& t = tris_[i];
      if (t.depthOnly) continue;
      float tx0 = sv_[t.v[0]].x, tx1 = tx0, ty0 = sv_[t.v[0]].y, ty1 = ty0;
      for (int k = 1; k != 3; ++k) {
        const RenderSVert& s = sv_[t.v[k]];
        tx0 = Minimum(tx0, s.x);
        tx1 = Maximum(tx1, s.x);
        ty0 = Minimum(ty0, s.y);
        ty1 = Maximum(ty1, s.y);
      }
      if (tx1 < 0.0f || tx0 > (float)(w_ - 1) || ty1 < 0.0f || ty0 > (float)(h_ - 1))
        continue;
      bx0 = Minimum(bx0, Maximum(tx0, 0.0f));
      bx1 = Maximum(bx1, Minimum(tx1, (float)(w_ - 1)));
      by0 = Minimum(by0, Maximum(ty0, 0.0f));
      by1 = Maximum(by1, Minimum(ty1, (float)(h_ - 1)));
      any = true;
    }
    for (int i = 0; i != nc_; ++i) {
      const CTri& t = clipped_[i];
      if (t.depthOnly) continue;
      float tx0 = t.s[0].x, tx1 = tx0, ty0 = t.s[0].y, ty1 = ty0;
      for (int k = 1; k != 3; ++k) {
        tx0 = Minimum(tx0, t.s[k].x);
        tx1 = Maximum(tx1, t.s[k].x);
        ty0 = Minimum(ty0, t.s[k].y);
        ty1 = Maximum(ty1, t.s[k].y);
      }
      if (tx1 < 0.0f || tx0 > (float)(w_ - 1) || ty1 < 0.0f || ty0 > (float)(h_ - 1))
        continue;
      bx0 = Minimum(bx0, Maximum(tx0, 0.0f));
      bx1 = Maximum(bx1, Minimum(tx1, (float)(w_ - 1)));
      by0 = Minimum(by0, Maximum(ty0, 0.0f));
      by1 = Maximum(by1, Minimum(ty1, (float)(h_ - 1)));
      any = true;
    }
    if (!any) {
      hasDepth = false;
    } else {
      int x0 = (int)floorf(bx0) - 1, x1 = (int)ceilf(bx1) + 1;
      int y0 = (int)floorf(by0) - 1, y1 = (int)ceilf(by1) + 1;
      if (x0 < 0) x0 = 0;
      if (y0 < 0) y0 = 0;
      if (x1 > w_ - 1) x1 = w_ - 1;
      if (y1 > h_ - 1) y1 = h_ - 1;
      depthClipX0_ = x0;
      depthClipY0_ = y0;
      depthClipX1_ = x1;
      depthClipY1_ = y1;
      hasDepth = x0 <= x1 && y0 <= y1;
    }
  }

  // Horizon row: where a horizontal view ray projects. This camera has no
  // roll, so the horizon is a single row. Everything below it is ground.
  const float focal = FocalLength(h_, cam_);
  const bool groundFill = hasGround_ && fabsf(cam_.up.z) > 0.1f;
  const int horizonY = (int)(h_ * 0.5f + focal * (cam_.forward.z / cam_.up.z));
  const int numBands = h_ / bandH_;

  // Distant silhouette rows, one per column, computed once for the frame. Rows
  // wholly above the minimum or below the maximum are single-colour fills, so
  // only the few rows that straddle the skyline pay per-pixel work.
  static int16_t skyRow[SCR_W];
  static float photoColA[SCR_W];
  static int32_t photoRowAz[kPhotoMaxKnotsX];
  static int32_t photoRowEl[kPhotoMaxKnotsX];
  const bool useSky = skyline_ != nullptr && skylineN_ > 0;
  int skyRowMin = h_, skyRowMax = -1;
  const float pitch = asinf(ClampToRange(cam_.forward.z, -1.0f, 1.0f));
  const float yaw = atan2f(cam_.forward.y, cam_.forward.x);
  const float cx = 0.5f * (float)w_;
  const float cy = 0.5f * (float)h_;
  const bool photoOk =
      photo_ != nullptr && photo_->cell != nullptr && photo_->az > 0 && photo_->el > 0;
  bool photoFast = false;
  bool photoRowPair = false;
  int photoCellsX = 0, photoCellsY = 0;
  float photoDx = 1.0f, photoDy = 1.0f;
  float photoCp = 1.0f, photoSp = 0.0f;
  float photoAzScaleBins = 0.0f, photoElScaleBins = 0.0f, photoAzBaseRad = 0.0f;
  int32_t photoAzBaseQ = 0;
  if (photoOk) {
    // True spherical mapping: each screen pixel is a world ray, not a column
    // of a cylinder. For a no-roll camera (yaw/pitch) a pixel's view-space ray
    // is (a, b, 1); its horizontal forward part is D = cos(p) - b sin(p), its
    // vertical part V = sin(p) + b cos(p), so
    //   azimuth relative to heading = atan2(-a, D)   (screen +x is right/lower az)
    //   elevation                   = atan2(V, sqrt(D^2 + a^2)).
    // The grid covers the whole screen; only cells flagged exact (around a
    // pole singularity in steep views) bypass it for per-pixel exact rays.
    photoFast = w_ == SCR_W && h_ == SCR_H;
    // When one elevation texel is at least ~1.55 screen rows tall (the
    // full-sphere MtnPhoto table and the 0.9-lens photo sites), sampling every
    // second row and copying the pair is at the photograph's own vertical
    // resolution and nearly halves the photo fill cost. Larger lenses (where
    // texels shrink towards 1 px) keep per-row sampling.
    const float elSpanAll = photo_->elTop - photo_->elBottom;
    const float texelRows = elSpanAll > 0.0f ? (elSpanAll / (float)photo_->el) * ((float)h_ / cam_.fovY)
                                             : 0.0f;
    photoRowPair = photoFast && texelRows >= 1.55f && (h_ & 1) == 0;
    photoCp = cosf(pitch);
    photoSp = sinf(pitch);
    photoAzScaleBins = (float)photo_->az / 6.2831853f;
    const float elSpan = photo_->elTop - photo_->elBottom;
    photoElScaleBins = elSpan != 0.0f ? (float)photo_->el / elSpan : 0.0f;
    photoAzBaseRad = yaw + (photo_->azOffset != 0.0f ? photo_->azOffset : 0.0f) + 3.14159265f;
    if (photoFast) {
      photoCellsX = kPhotoMaxCellsX;
      photoCellsY = kPhotoMaxCellsY;
      photoDx = (float)kPhotoSpacing;
      photoDy = (float)kPhotoSpacing;
      const float azScaleQ = photoAzScaleBins * 256.0f;
      const float elScaleQ = photoElScaleBins * 256.0f;
      for (int j = 0; j <= photoCellsY; ++j) {
        const float b = (cy - (float)j * photoDy) / focal;
        const float D = photoCp - b * photoSp;
        const float V = photoSp + b * photoCp;
        for (int i = 0; i <= photoCellsX; ++i) {
          const float a = ((float)i * photoDx - cx) / focal;
          const float azRel = FastAtan2f(-a, D);
          const float el = FastAtan2f(V, sqrtf(D * D + a * a));
          const float azv = azRel * azScaleQ;
          sPhotoAzK[j][i] = (int32_t)(azv >= 0.0f ? azv + 0.5f : azv - 0.5f);
          const float elv = (photo_->elTop - el) * elScaleQ;
          sPhotoElK[j][i] = (int32_t)(elv >= 0.0f ? elv + 0.5f : elv - 0.5f);
        }
      }
      const float azBase = photoAzBaseRad * azScaleQ;
      photoAzBaseQ = (int32_t)(azBase >= 0.0f ? azBase + 0.5f : azBase - 0.5f);
      // Normalise the base to [0, azBins) so the inner loop only needs two
      // conditional subtracts (azRel is within [-pi, pi] = +-half a turn).
      const int32_t azTurnQ = photo_->az << 8;
      while (photoAzBaseQ >= azTurnQ) photoAzBaseQ -= azTurnQ;
      while (photoAzBaseQ < 0) photoAzBaseQ += azTurnQ;
      // Flag the cells around a pole/cut where bilinear azimuth interpolation
      // exceeds the direction-error budget. 22 degrees of corner azimuth spread
      // flags <= ~40 cells only in steep views and keeps unflagged error
      // <= 0.23 deg up to a 70 degree lens.
      const int32_t azRangeQ = (int32_t)(22.0f * 0.0174532925f * azScaleQ);
      for (int j = 0; j != photoCellsY; ++j) {
        uint32_t mask = 0;
        for (int c = 0; c != photoCellsX; ++c) {
          int32_t mn = sPhotoAzK[j][c], mx = mn;
          int32_t v = sPhotoAzK[j][c + 1];
          if (v < mn) mn = v;
          if (v > mx) mx = v;
          v = sPhotoAzK[j + 1][c];
          if (v < mn) mn = v;
          if (v > mx) mx = v;
          v = sPhotoAzK[j + 1][c + 1];
          if (v < mn) mn = v;
          if (v > mx) mx = v;
          if (mx - mn > azRangeQ) mask |= (1u << c);
        }
        sPhotoExactMask[j] = mask;
      }
    } else {
      for (int x = 0; x != w_; ++x) photoColA[x] = ((float)x + 0.5f - cx) / focal;
    }
  }
  if (useSky) {
    for (int x = 0; x != w_; ++x) {
      // Screen +x is the camera's right (forward x up), which is a SMALLER
      // world azimuth. Subtract the exact projected angle; the old plus sign
      // panned the skyline backwards. Fast math avoids the libm atanf/tanf /
      // instruction-cache cliff per column (measured ~12 ms/frame on device).
      const float dth = fastmath::Atan2((float)x + 0.5f - cx, focal);
      float th = yaw - dth;
      while (th > 3.14159265f) th -= 6.2831853f;
      while (th < -3.14159265f) th += 6.2831853f;
      int idx = (int)((th + 3.14159265f) / 6.2831853f * (float)skylineN_);
      if (idx < 0) idx = 0;
      if (idx >= skylineN_) idx = skylineN_ - 1;
      const float e = skyline_[idx] * 0.001f;
      const float ang = e - pitch;
      const float cs = fastmath::Cos(ang);
      const float tt = fabsf(cs) > 0.05f ? fastmath::Sin(ang) / cs : 0.0f;
      float yy = h_ * 0.5f - focal * tt;
      int row = (int)yy;
      if (row < 0) row = 0;
      if (row > h_ - 1) row = h_ - 1;
      skyRow[x] = (int16_t)row;
      if (row < skyRowMin) skyRowMin = row;
      if (row > skyRowMax) skyRowMax = row;
    }
  }

  // Project the clouds once per frame into screen ellipses.
  CloudScreen cloudScreens[10];
  int cloudCount = 0;
  const uint16_t kCloudShade = RGB565(196, 211, 234);
  const uint16_t kCloudMain = RGB565(232, 240, 252);
  const uint16_t kCloudLight = RGB565(248, 251, 255);
  if (useSky && !photoOk) {
    for (int ci = 0; ci != 10; ++ci) {
      const float az = -3.14159265f + (ci + 0.5f) * 0.62831853f +
                       0.22f * fastmath::Sin((float)ci * 2.3f + 0.4f);
      // Half the clouds sit low near the horizon (visible in the chase view),
      // half higher up (visible in the pilot view looking up at the model).
      const bool high = (ci & 1) != 0;
      const float el =
          high ? 0.30f + 0.10f * (0.5f + 0.5f * fastmath::Sin((float)ci * 1.7f + 0.9f))
               : 0.115f + 0.045f * (0.5f + 0.5f * fastmath::Sin((float)ci * 1.7f + 0.9f));
      const float crx = (high ? 0.155f : 0.125f) +
                        0.035f * (0.5f + 0.5f * fastmath::Cos((float)ci * 1.3f + 0.2f));
      const float cry = (high ? 0.045f : 0.030f) +
                        0.014f * (0.5f + 0.5f * fastmath::Sin((float)ci * 0.9f + 1.2f));
      if (!high && fabsf(az - 0.174f) < crx + 0.10f && fabsf(el - 0.122f) < 0.09f) continue;
      const float ce = fastmath::Cos(el), se = fastmath::Sin(el);
      const Vec3 dir(fastmath::Cos(az) * ce, fastmath::Sin(az) * ce, se);
      const float vx = dir.x * cam_.view.r0.x + dir.y * cam_.view.r0.y + dir.z * cam_.view.r0.z;
      const float vy = dir.x * cam_.view.r1.x + dir.y * cam_.view.r1.y + dir.z * cam_.view.r1.z;
      const float vz = dir.x * cam_.view.r2.x + dir.y * cam_.view.r2.y + dir.z * cam_.view.r2.z;
      if (vz <= 0.15f) continue;
      const float sx = cx + focal * (vx / vz);
      const float sy = cy - focal * (vy / vz);
      const float rx = focal * (crx / vz);
      const float ry = focal * (cry / vz);
      if (rx < 2.0f || ry < 1.0f) continue;
      if (sx + rx < 0.0f || sx - rx >= (float)w_ || sy + ry < 0.0f || sy - ry >= (float)h_)
        continue;
      if (cloudCount < 10) cloudScreens[cloudCount++] = {sx, sy, rx, ry};
    }
  }

  rasterUs_ += FlushNowUs() - tPre;  // sort + per-frame backdrop/cloud setup
  int colourSlot = 0;
  for (int band = numBands - 1; band >= 0; --band) {
    const int bandY = band * bandH_;
    uint16_t* colour = colourBufs[colourSlot];
    if (colourBufCount == 2) colourSlot ^= 1;
    const uint32_t tRaster = FlushNowUs();

    for (int row = 0; row != bandH_; ++row) {
      const int y = bandY + row;
      const float t = (float)y / (float)(h_ - 1);
      const uint16_t skyC = SkyGradientColour(skyTop_, skyHorizon_, t);
      uint16_t* dst = colour + row * w_;
      const uint16_t farC = BackdropColourAtRow(y);
      if (photoOk) {
        // Vertical pair reuse: row y+1 copies this row's photo pixels. Band
        // starts are multiples of 16 (even), so odd rows always have row-1
        // already filled in the same band.
        if (photoRowPair && (y & 1)) {
          memcpy(dst, colour + (row - 1) * w_, (size_t)w_ * sizeof(uint16_t));
          continue;
        }
        const uint8_t* cellBase = photo_->cell;
        const uint16_t* pal = photo_->palette;
        const int azBins = photo_->az;
        const int elBins = photo_->el;
        if (photoFast) {
          // Interpolate the two knot rows down to this row once, then each
          // pixel is two bilinear lookups in fixed-point bin units. With
          // vertical pairing the sample is at the midpoint of rows y and y+1
          // (continuous coordinate y+1), keeping the duplicated colour unbiased.
          const int j0 = y >> kPhotoSpacingShift;
          const int fy = photoRowPair
                             ? (int)((((unsigned)y & (kPhotoSpacing - 1)) + 1)
                                     << (8 - kPhotoSpacingShift))
                             : (int)((((unsigned)y & (kPhotoSpacing - 1))
                                      << (8 - kPhotoSpacingShift)) +
                                     (1 << (7 - kPhotoSpacingShift)));
          for (int i = 0; i <= photoCellsX; ++i) {
            const int32_t a0 = sPhotoAzK[j0][i], a1 = sPhotoAzK[j0 + 1][i];
            photoRowAz[i] = a0 + (((a1 - a0) * fy + 128) >> 8);
            const int32_t e0 = sPhotoElK[j0][i], e1 = sPhotoElK[j0 + 1][i];
            photoRowEl[i] = e0 + (((e1 - e0) * fy + 128) >> 8);
          }
          // One lookup per two pixels, one 32-bit store (the v0.18 path): the
          // 1024-column photograph has nearly two screen pixels per texel, and
          // halving the flash index+palette loads is worth ~15 ms on the CYD.
          // Cells flagged exact (around a pole) evaluate every pixel instead.
          const uint32_t exactMask = sPhotoExactMask[j0];
          const float rowY = photoRowPair ? ((float)y + 1.0f) : ((float)y + 0.5f);
          const float rowB = (cy - rowY) / focal;
          const float rowD = photoCp - rowB * photoSp;
          const float rowV = photoSp + rowB * photoCp;
          const int azTurn = azBins << 8;  // +1 turn keeps the shift non-negative
          int azShift = 0;
          while ((1 << azShift) < azBins) ++azShift;
          const bool azPow2 = (1 << azShift) == azBins;
          for (int c = 0; c < photoCellsX; ++c) {
            const int xStart = c << kPhotoSpacingShift;
            const int xMax = Minimum(xStart + kPhotoSpacing, w_);
            if (exactMask & (1u << c)) {
              // Exact ray per pixel (also the fast polynomial atan2); only a
              // few cells near the zenith/nadir ever take this branch.
              for (int x = xStart; x < xMax; ++x) {
                const float a = ((float)x + 0.5f - cx) / focal;
                const float azRel = FastAtan2f(-a, rowD);
                const float el = FastAtan2f(rowV, sqrtf(rowD * rowD + a * a));
                const float u = (photoAzBaseRad + azRel) * photoAzScaleBins;
                int ab = (int)floorf(u);
                while (ab >= azBins) ab -= azBins;
                while (ab < 0) ab += azBins;
                int eb = (int)floorf((photo_->elTop - el) * photoElScaleBins);
                if (eb < 0) eb = 0;
                else if (eb >= elBins) eb = elBins - 1;
                dst[x] = pal[cellBase[eb * azBins + ab]];
              }
              continue;
            }
            const int32_t daz = photoRowAz[c + 1] - photoRowAz[c];
            const int32_t del = photoRowEl[c + 1] - photoRowEl[c];
            // The first pair's midpoint is 1/16 into the cell; each pair steps
            // 2/16 = 1/8. Incrementing avoids two multiplies per pixel pair.
            int32_t azQ = photoAzBaseQ + photoRowAz[c] + ((daz + 8) >> 4);
            int32_t elQ = photoRowEl[c] + ((del + 8) >> 4);
            const int32_t azStep = daz >> 3;
            const int32_t elStep = del >> 3;
            for (int x = xStart; x < xMax; x += 2) {
              int a = (azQ + azTurn) >> 8;
              if (a >= azBins) a -= azBins;
              if (a >= azBins) a -= azBins;
              int e = elQ >> 8;
              if (e < 0) e = 0;
              else if (e >= elBins) e = elBins - 1;
              const int cellIdx = azPow2 ? ((e << azShift) | a) : (e * azBins + a);
              const uint16_t col = pal[cellBase[cellIdx]];
              if (x + 1 < w_) {
                // Screen rows are SCR_W=320 wide and x is even, so this is aligned.
                ((uint32_t*)dst)[x >> 1] = (uint32_t)col | ((uint32_t)col << 16);
              } else {
                dst[x] = col;
              }
              azQ += azStep;
              elQ += elStep;
            }
          }
          continue;
        }
        // Exact per-pixel spherical rays for non-screen targets (never the
        // 320x240 panel, which always uses the grid above).
        const float b = (cy - ((float)y + 0.5f)) / focal;
        const float D = photoCp - b * photoSp;
        const float V = photoSp + b * photoCp;
        for (int x = 0; x != w_; ++x) {
          const float a = photoColA[x];
          const float azRel = FastAtan2f(-a, D);
          const float el = FastAtan2f(V, sqrtf(D * D + a * a));
          const float u = (photoAzBaseRad + azRel) * photoAzScaleBins;
          int ab = (int)floorf(u);
          while (ab >= azBins) ab -= azBins;
          while (ab < 0) ab += azBins;
          int eb = (int)floorf((photo_->elTop - el) * photoElScaleBins);
          if (eb < 0) eb = 0;
          else if (eb >= elBins) eb = elBins - 1;
          dst[x] = pal[cellBase[eb * azBins + ab]];
        }
        continue;
      }
      if (!useSky) {
        // No skyline: the original backdrop - sky above the horizon, ground
        // below it.
        const uint16_t c = (groundFill && y > horizonY) ? farC : skyC;
        for (int x = 0; x != w_; ++x) dst[x] = c;
        continue;
      }
      if (y < skyRowMin) {
        for (int x = 0; x != w_; ++x) dst[x] = skyC;
      } else if (y > skyRowMax) {
        for (int x = 0; x != w_; ++x) dst[x] = farC;
      } else {
        const int16_t* sr = skyRow;
        for (int x = 0; x != w_; ++x) dst[x] = (y >= sr[x]) ? farC : skyC;
      }
      // Clouds live in the sky only: above the skyline row (far backdrop keeps
      // its haze), and never when the site has a photographic panorama.
      if (cloudCount > 0 && y <= skyRowMax) {
        const int16_t* sr = skyRow;
        for (int ci = 0; ci != cloudCount; ++ci) {
          const CloudScreen& cs = cloudScreens[ci];
          for (int lobe = 0; lobe != 3; ++lobe) {
            float ocx, ocy, orx, ory;
            if (lobe == 0) {
              ocx = cs.cx + cs.rx * 0.05f; ocy = cs.cy + cs.ry * 0.22f;
              orx = cs.rx * 0.95f; ory = cs.ry * 0.75f;
            } else if (lobe == 1) {
              ocx = cs.cx - cs.rx * 0.08f; ocy = cs.cy + cs.ry * 0.02f;
              orx = cs.rx * 0.82f; ory = cs.ry * 0.78f;
            } else {
              ocx = cs.cx + cs.rx * 0.16f; ocy = cs.cy - cs.ry * 0.22f;
              orx = cs.rx * 0.52f; ory = cs.ry * 0.52f;
            }
            if (y < ocy - ory || y > ocy + ory) continue;
            const float dy = (y - ocy) / ory;
            const float t2 = 1.0f - dy * dy;
            if (t2 <= 0.0f) continue;
            const int half = (int)(orx * sqrtf(t2) + 0.5f);
            int x0 = (int)(ocx + 0.5f) - half;
            int x1 = (int)(ocx + 0.5f) + half;
            if (x0 < 0) x0 = 0;
            if (x1 >= w_) x1 = w_ - 1;
            if (x0 > x1) continue;
            const uint16_t col = lobe == 0 ? kCloudShade : (lobe == 1 ? kCloudMain : kCloudLight);
            if (y < skyRowMin) {
              for (int x = x0; x <= x1; ++x) dst[x] = col;
            } else {
              for (int x = x0; x <= x1; ++x)
                if (y < sr[x]) dst[x] = col;
            }
          }
        }
      }
    }
    memset(depthBuf, 0, (size_t)w_ * bandH_ * sizeof(uint16_t));

    // Span sources (raycast terrain) draw before the 3D triangles so the
    // glider composites over them through the depth buffer. Bands arrive
    // bottom-to-top, which their column marching relies on.
    if (bgFn_) bgFn_(bandY, bandH_, colour, depthBuf, bgCtx_);

    // Depth-only occluders first: they seed the depth buffer without writing
    // colour (the photofield's heightfield), so the colour triangles below are
    // rejected behind photographed ridges while the photo itself is untouched.
    if (hasDepth) {
      for (int i = 0; i != nt_; ++i) {
        const STri& t = tris_[i];
        if (!t.depthOnly) continue;
        const RenderSVert& a = sv_[t.v[0]];
        const RenderSVert& b = sv_[t.v[1]];
        const RenderSVert& c = sv_[t.v[2]];
        if (Maximum(a.y, Maximum(b.y, c.y)) < (float)bandY) continue;
        if (Minimum(a.y, Minimum(b.y, c.y)) >= (float)(bandY + bandH_)) continue;
        const uint16_t colours[3] = {vcol_[t.v[0]], vcol_[t.v[1]], vcol_[t.v[2]]};
        RasteriseTriangle(a, b, c, colours, colour, depthBuf, bandY, bandH_, true);
      }
      for (int i = 0; i != nc_; ++i) {
        const CTri& t = clipped_[i];
        if (!t.depthOnly) continue;
        if (Maximum(t.s[0].y, Maximum(t.s[1].y, t.s[2].y)) < (float)bandY) continue;
        if (Minimum(t.s[0].y, Minimum(t.s[1].y, t.s[2].y)) >= (float)(bandY + bandH_)) continue;
        RasteriseTriangle(t.s[0], t.s[1], t.s[2], t.c, colour, depthBuf, bandY, bandH_, true);
      }
    }
    for (int i = 0; i != nt_; ++i) {
      const STri& t = tris_[i];
      if (t.depthOnly) continue;
      const RenderSVert& a = sv_[t.v[0]];
      const RenderSVert& b = sv_[t.v[1]];
      const RenderSVert& c = sv_[t.v[2]];
      // Band cull before the setup: RasteriseTriangle spends a few hundred
      // cycles on edges, three sqrtf and divisions, and repeating that for the
      // 14 bands a small triangle never touches was the rasteriser's largest
      // cost. Six comparisons here skip all of it.
      if (Maximum(a.y, Maximum(b.y, c.y)) < (float)bandY) continue;
      if (Minimum(a.y, Minimum(b.y, c.y)) >= (float)(bandY + bandH_)) continue;
      const uint16_t colours[3] = {vcol_[t.v[0]], vcol_[t.v[1]], vcol_[t.v[2]]};
      RasteriseTriangle(a, b, c, colours, colour, depthBuf, bandY, bandH_, false);
    }
    for (int i = 0; i != nc_; ++i) {
      const CTri& t = clipped_[i];
      if (t.depthOnly) continue;
      if (Maximum(t.s[0].y, Maximum(t.s[1].y, t.s[2].y)) < (float)bandY) continue;
      if (Minimum(t.s[0].y, Minimum(t.s[1].y, t.s[2].y)) >= (float)(bandY + bandH_)) continue;
      RasteriseTriangle(t.s[0], t.s[1], t.s[2], t.c, colour, depthBuf, bandY, bandH_, false);
    }

    // Edge antialiasing on the finished 3D band, before the HUD overlays so
    // text stays crisp. One 10 KB scratch band from the heap (static DRAM is
    // the scarce resource), allocated once on first use.
    if (fxaa_) {
      static uint16_t* sFxaaCopy = nullptr;
      if (!sFxaaCopy) sFxaaCopy = (uint16_t*)malloc(sizeof(uint16_t) * SCR_W * BAND_HEIGHT);
      if (sFxaaCopy) fxaa::ApplyBand(colour, sFxaaCopy, w_, bandH_);
    }

    DrawOverlays(colour, bandY, bandH_);
    const uint32_t tPush = FlushNowUs();
    rasterUs_ += tPush - tRaster;

    if (out_) {
      memcpy(out_ + (size_t)bandY * w_, colour, (size_t)w_ * bandH_ * sizeof(uint16_t));
    } else if (display_) {
      if (colourBufCount == 1) display_->Wait();  // single buffer: finish before reuse
      display_->PushBand(bandY, bandH_, colour);
    }
    pushUs_ += FlushNowUs() - tPush;
  }
  // Complete the final band before returning: the next frame starts with an
  // offscreen attitude-window pass that would reuse the same colour buffers.
  if (!out_ && display_) {
    const uint32_t tWait = FlushNowUs();
    display_->Wait();
    pushUs_ += FlushNowUs() - tWait;
  }
}
