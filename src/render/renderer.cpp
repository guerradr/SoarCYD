#include "renderer.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "font5x7.h"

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
    AddClipped(poly[0], poly[i], poly[i + 1], triCol);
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
                          const uint16_t colours[3]) {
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
}

//==============================================================================
void Renderer::RasteriseTriangle(const RenderSVert& a, const RenderSVert& b, const RenderSVert& c,
                                 const uint16_t colours[3], uint16_t* colourBuf,
                                 uint16_t* depthBuf, int bandY, int bandH) {
#ifdef RASTER_DEBUG
  printf("tri (%.2f,%.2f) (%.2f,%.2f) (%.2f,%.2f) band %d\n", a.x, a.y, b.x, b.y, c.x, c.y, bandY);
#endif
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

  const float minX = a.x < b.x ? (a.x < c.x ? a.x : c.x) : (b.x < c.x ? b.x : c.x);
  const float maxX = a.x > b.x ? (a.x > c.x ? a.x : c.x) : (b.x > c.x ? b.x : c.x);
  const float minY = a.y < b.y ? (a.y < c.y ? a.y : c.y) : (b.y < c.y ? b.y : c.y);
  const float maxY = a.y > b.y ? (a.y > c.y ? a.y : c.y) : (b.y > c.y ? b.y : c.y);

  int y0 = (int)ceilf(minY);
  int y1 = (int)floorf(maxY);
  if (y0 < bandY) y0 = bandY;
  if (y1 > bandY + bandH - 1) y1 = bandY + bandH - 1;
  int x0 = (int)ceilf(minX);
  int x1 = (int)floorf(maxX);
  if (x0 < 0) x0 = 0;
  if (x1 > w_ - 1) x1 = w_ - 1;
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
      case Overlay::OV_RECT: {
        const int y0 = Maximum(o.y, bandY);
        const int y1 = Minimum(o.y + o.h, bandY + bandH);
        for (int y = y0; y < y1; ++y) {
          uint16_t* dst = colourBuf + (y - bandY) * w_;
          for (int x = Maximum(o.x, 0); x < Minimum(o.x + o.w, w_); ++x) dst[x] = o.colour;
        }
        break;
      }
      case Overlay::OV_LINE: {
        int x = o.x, y = o.y;
        const int x1 = o.w, y1 = o.h;
        const int th = o.scale;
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
  for (int i = 1; i < nt_; ++i) {
    const STri t = tris_[i];
    const float key = sv_[t.v[0]].invw + sv_[t.v[1]].invw + sv_[t.v[2]].invw;
    int j = i - 1;
    while (j >= 0) {
      const STri& o = tris_[j];
      const float ok = sv_[o.v[0]].invw + sv_[o.v[1]].invw + sv_[o.v[2]].invw;
      if (ok >= key) break;
      tris_[j + 1] = tris_[j];
      --j;
    }
    tris_[j + 1] = t;
  }
  for (int i = 1; i < nc_; ++i) {
    const CTri t = clipped_[i];
    const float key = t.s[0].invw + t.s[1].invw + t.s[2].invw;
    int j = i - 1;
    while (j >= 0) {
      const CTri& o = clipped_[j];
      if (o.s[0].invw + o.s[1].invw + o.s[2].invw >= key) break;
      clipped_[j + 1] = clipped_[j];
      --j;
    }
    clipped_[j + 1] = t;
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
  return Lerp565(skyHorizon_, ground_, 0.45f);
}

uint16_t Renderer::BackdropColourAtElevation(float elevation) const {
  const float pitch = asinf(ClampToRange(cam_.forward.z, -1.0f, 1.0f));
  const float focal = FocalLength(h_, cam_);
  return BackdropColourAtRow((int)(h_ * 0.5f - focal * tanf(elevation - pitch)));
}

//==============================================================================
void Renderer::Flush() {
  // One band buffer serves both targets: a screen band is SCR_W * BAND_HEIGHT
  // words and an offscreen target may not exceed that (asserted by callers).
  // Allocated once from the heap: .bss is the scarce resource on this board and
  // these are 10 KB each.
  static uint16_t* colourBuf = nullptr;
  static uint16_t* depthBuf = nullptr;
  if (!colourBuf) {
    colourBuf = (uint16_t*)malloc(sizeof(uint16_t) * SCR_W * BAND_HEIGHT);
    depthBuf = (uint16_t*)malloc(sizeof(uint16_t) * SCR_W * BAND_HEIGHT);
    if (!colourBuf || !depthBuf) return;  // no memory: skip the frame
  }
  rasterUs_ = pushUs_ = 0;
  passed_ = rejected_ = 0;

  // Near-to-far ordering. With a depth buffer the result is identical, but the
  // depth test then rejects occluded pixels before their colour is computed,
  // which is where the per-pixel cost goes when a slope covers the screen.
  {
    const uint32_t t0 = FlushNowUs();
    SortNearFirst();
    rasterUs_ += FlushNowUs() - t0;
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
  static uint16_t photoAz[SCR_W];
  const bool useSky = skyline_ != nullptr && skylineN_ > 0;
  int skyRowMin = h_, skyRowMax = -1;
  const float pitch = asinf(ClampToRange(cam_.forward.z, -1.0f, 1.0f));
  const float fovX = 2.0f * atanf(tanf(cam_.fovY * 0.5f) * (float)w_ / (float)h_);
  const float yaw = atan2f(cam_.forward.y, cam_.forward.x);
  if (photo_ && photo_->cell) {
    // Azimuth band per column, once for the frame. Baked photographs run at
    // 512 columns, so the index is 16-bit. The angle is the exact projection
    // angle, atan((x - centre) / focal), not a linear fraction of the field of
    // view: at the pilot's 50-70 degree lens the linear version put the edges
    // several degrees off, which is exactly what made the image feel wrong as
    // the model flew across the view.
    const int azBins = photo_->az;
    const float cx = 0.5f * (float)w_;
    const float azBase = yaw + (photo_->azOffset != 0.0f ? photo_->azOffset : 0.0f);
    for (int x = 0; x != w_; ++x) {
      float th = azBase + atanf(((float)x + 0.5f - cx) / focal);
      while (th > 3.14159265f) th -= 6.2831853f;
      while (th < -3.14159265f) th += 6.2831853f;
      int a = (int)((th + 3.14159265f) / 6.2831853f * (float)azBins);
      if (a < 0) a = 0;
      if (a >= azBins) a = azBins - 1;
      photoAz[x] = (uint16_t)a;
    }
  }
  if (useSky) {
    for (int x = 0; x != w_; ++x) {
      const float dth = ((float)x + 0.5f - w_ * 0.5f) / (float)w_ * fovX;
      float th = yaw + dth;
      while (th > 3.14159265f) th -= 6.2831853f;
      while (th < -3.14159265f) th += 6.2831853f;
      int idx = (int)((th + 3.14159265f) / 6.2831853f * (float)skylineN_);
      if (idx < 0) idx = 0;
      if (idx >= skylineN_) idx = skylineN_ - 1;
      const float e = skyline_[idx] * 0.001f;
      float yy = h_ * 0.5f - focal * tanf(e - pitch);
      int row = (int)yy;
      if (row < 0) row = 0;
      if (row > h_ - 1) row = h_ - 1;
      skyRow[x] = (int16_t)row;
      if (row < skyRowMin) skyRowMin = row;
      if (row > skyRowMax) skyRowMax = row;
    }
  }

  for (int band = numBands - 1; band >= 0; --band) {
    const int bandY = band * bandH_;
    uint16_t* colour = colourBuf;
    const uint32_t tRaster = FlushNowUs();

    for (int row = 0; row != bandH_; ++row) {
      const int y = bandY + row;
      const float t = (float)y / (float)(h_ - 1);
      const uint16_t skyC = Lerp565(skyTop_, skyHorizon_, t);
      uint16_t* dst = colour + row * w_;
      const uint16_t farC = BackdropColourAtRow(y);
      if (photo_ && photo_->cell) {
        // Photofield: one index fetch and one palette fetch per pixel. The
        // elevation row is fixed for the row, so only the column is looked up.
        // The panorama is the whole backdrop: past the top or bottom row the
        // edge row is extended to the zenith or the nadir.
        // Exact elevation for the row: atan, not a linear fraction of the
        // field of view (the linear form was up to four degrees out at the
        // edge of the pilot lens). One atanf per row is nothing next to the
        // 320 palette lookups that follow.
        const float el = pitch + atanf((0.5f * (float)h_ - ((float)y + 0.5f)) / focal);
        int eb = (int)((photo_->elTop - el) / (photo_->elTop - photo_->elBottom) *
                       (float)photo_->el);
        if (eb < 0) eb = 0;
        if (eb >= photo_->el) eb = photo_->el - 1;
          const uint8_t* rowCells = photo_->cell + eb * photo_->az;
          const uint16_t* pal = photo_->palette;
          // One lookup per two pixels, one 32-bit store: the photofield has
          // 1024 columns over the full turn, so a texel is under two screen
          // pixels wide and a shared pair loses nothing.
          int x = 0;
          for (; x + 1 < w_; x += 2) {
            const uint16_t c = pal[rowCells[photoAz[x]]];
            ((uint32_t*)dst)[x >> 1] = (uint32_t)c | ((uint32_t)c << 16);
          }
          for (; x < w_; ++x) dst[x] = pal[rowCells[photoAz[x]]];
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
    }
    memset(depthBuf, 0, (size_t)w_ * bandH_ * sizeof(uint16_t));

    // Span sources (raycast terrain) draw before the 3D triangles so the
    // glider composites over them through the depth buffer. Bands arrive
    // bottom-to-top, which their column marching relies on.
    if (bgFn_) bgFn_(bandY, bandH_, colour, depthBuf, bgCtx_);

    for (int i = 0; i != nt_; ++i) {
      const STri& t = tris_[i];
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
      RasteriseTriangle(a, b, c, colours, colour, depthBuf, bandY, bandH_);
    }
    for (int i = 0; i != nc_; ++i) {
      const CTri& t = clipped_[i];
      if (Maximum(t.s[0].y, Maximum(t.s[1].y, t.s[2].y)) < (float)bandY) continue;
      if (Minimum(t.s[0].y, Minimum(t.s[1].y, t.s[2].y)) >= (float)(bandY + bandH_)) continue;
      RasteriseTriangle(t.s[0], t.s[1], t.s[2], t.c, colour, depthBuf, bandY, bandH_);
    }

    DrawOverlays(colour, bandY, bandH_);
    const uint32_t tPush = FlushNowUs();
    rasterUs_ += tPush - tRaster;

    if (out_) {
      memcpy(out_ + (size_t)bandY * w_, colour, (size_t)w_ * bandH_ * sizeof(uint16_t));
    } else if (display_) {
      display_->PushBand(bandY, bandH_, colour);
    }
    pushUs_ += FlushNowUs() - tPush;
  }
}
