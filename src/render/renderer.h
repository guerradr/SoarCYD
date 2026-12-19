// Banded software 3D renderer for the CYD.
//
// No full framebuffer: geometry is collected for the frame, then rasterised
// BAND_HEIGHT rows at a time and pushed to the display. A 16-bit depth buffer
// per band gives correct occlusion.
#ifndef PICASIM_RENDERER_H
#define PICASIM_RENDERER_H

#include "../config.h"
#include "../math3d.h"
#include "display.h"

struct Camera {
  Vec3 pos, forward, up;
  float fovY = 1.0f;  // radians
  float nearZ = 0.3f, farZ = 600.0f;
  Mat3 view;  // rows: right, up, forward
  void Update();
};

// RGB565 helpers.
inline uint16_t RGB565(int r, int g, int b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
inline uint16_t ScaleColour(uint16_t c, float s) {
  if (s <= 0.0f) return 0;
  if (s > 1.0f) s = 1.0f;
  const int r = (int)(((c >> 11) & 0x1F) * s * 8.0f);
  const int g = (int)(((c >> 5) & 0x3F) * s * 4.0f);
  const int b = (int)((c & 0x1F) * s * 8.0f);
  return RGB565(r, g, b);
}

struct RenderVVert {
  float x, y, z;  // view space, +z forward
};
struct RenderSVert {
  float x, y, invw;
};

class Renderer {
 public:
  // Optional per-band span source (e.g. raycast terrain). Called once per band
  // after the background fill, before the 3D triangles. Bands are delivered
  // bottom-to-top: bandY decreases by bandH on each call.
  typedef void (*BandSpanFn)(int bandY, int bandH, uint16_t* colourBuf, uint16_t* depthBuf,
                             void* ctx);
  void SetBackgroundSpans(BandSpanFn fn, void* ctx) {
    bgFn_ = fn;
    bgCtx_ = ctx;
  }

  void Begin(const Camera& camera, BandDisplay* display);
  // Same, but renders into a caller's buffer of w*h RGB565 words instead of
  // pushing bands to a display (used for the attitude picture-in-picture). The
  // whole target is rasterised as one band; w*h must not exceed SCR_W *
  // BAND_HEIGHT, which is the size of the shared band buffer.
  void BeginOffscreen(const Camera& camera, int w, int h);
  void FlushTo(uint16_t* out);
  // Adds a world-space vertex, returns its index in this frame's batch.
  int AddVertex(const Vec3& world);
  // Flat-shaded triangle: the colour is applied to all three vertices.
  void AddTriangle(int i0, int i1, int i2, uint16_t colour);
  // Gouraud triangle: uses the colours set with SetVertexColour.
  void AddTriangleSmooth(int i0, int i1, int i2);
  // Depth-only triangle: updates the depth buffer with no colour write. Drawn
  // before the colour triangles of a band so a closer surface hides them.
  void AddDepthTriangle(int i0, int i1, int i2);
  void SetVertexColour(int index, uint16_t colour);

  void Flush();  // rasterise all bands and push them

  // Debug: draw triangle edges only, instead of filled triangles.
  void SetWireframe(bool on) { wireframe_ = on; }
  // FXAA-style edge antialiasing on the finished band, before the overlays
  // (so the HUD text stays crisp). Off by default; costs a few ms per frame.
  void SetFxaa(bool on) { fxaa_ = on; }
  bool Fxaa() const { return fxaa_; }

  void SetSky(uint16_t top, uint16_t horizon) { skyTop_ = top; skyHorizon_ = horizon; }
  // Fills everything below the horizon line with this colour before geometry.
  // The terrain mesh only reaches 120 m, so looking down a valley would show
  // sky under the horizon without it.
  // Distant skyline: elevation in 0.001 rad per azimuth, n entries over a full
  // turn starting at -PI. With it set, the backdrop fills sky above the
  // silhouette and distant haze below it, so the ground no longer ends at the
  // hill with a flat gradient.
  void SetSkyline(const int16_t* skyline, int n) {
    skyline_ = skyline;
    skylineN_ = n;
  }
  // A photofield replaces the whole backdrop with a panorama image, sampled per
  // pixel: palette[cell[elevationRow * az + azimuthColumn]]. Indices rather than
  // RGB565 because a byte per pixel measured 10 ms a frame faster on the panel.
  struct PhotoFieldData {
    const uint8_t* cell;
    const uint16_t* palette;
    int az, el;  // azimuth and elevation bins
    float elTop, elBottom;
    // Rotation of the photograph against the world frame (PicaSim's
    // Skybox::SetOffset, radians): world azimuth th samples table azimuth
    // th + azOffset.
    float azOffset;
  };
  void SetPhotofield(const PhotoFieldData* pf) { photo_ = pf; }
  void SetGroundBackdrop(uint16_t colour) {
    ground_ = colour;
    hasGround_ = true;
  }
  void ClearGroundBackdrop() { hasGround_ = false; }
  int NumTriangles() const { return nt_ + nc_; }
  int NumVertices() const { return nv_; }
  int DroppedTriangles() const { return dropped_; }
  int ClippedTriangles() const { return nc_; }
  // Overlays queued this frame. If this reaches MAX_OVERLAYS the tail of the
  // list is silently dropped, which is how the radio buttons and the lower menu
  // rows vanished; tests assert the budget is never reached.
  int OverlaysUsed() const { return no_; }
  // Read-only snapshot of a queued overlay (used by the HUD/start-screen
  // tests to check colours, text lengths and bounding boxes). Kind ids:
  // 0 text, 1 rect, 2 line, 3 ring, 4 dot, 5 image, 6 alpha rect (scale=alpha),
  // 7 outlined text (scale=font scale).
  struct OverlayInfo {
    uint8_t kind;
    int16_t x, y, w, h;
    uint16_t colour;
    uint8_t scale;
    char text[32];
  };
  bool OverlayAt(int index, OverlayInfo* out) const;
  // Time split of the last Flush(), for the performance budget. Zero on hosts
  // without micros().
  uint32_t RasterUs() const { return rasterUs_; }
  // Pixels the depth test accepted vs rejected last frame: the overdraw ratio.
  uint32_t RasterPassed() const { return passed_; }
  uint32_t RasterRejected() const { return rejected_; }
  uint32_t PushUs() const { return pushUs_; }
  // The backdrop colour at a screen row, or at an elevation seen from the
  // camera. The terrain's outer rim fades to exactly this, so the mesh edge
  // cannot show as a seam against the sky or the distant ranges.
  uint16_t BackdropColourAtRow(int y) const;
  uint16_t BackdropColourAtElevation(float elevation) const;
  // Backdrop colour of a world vector from the camera (terrain rim fade),
  // projecting with the camera basis instead of asin/tan per vertex.
  uint16_t BackdropColourAtDirection(const Vec3& rel) const;

  // Overlays drawn on top of the 3D image inside the bands (no flicker).
  void Text(int x, int y, const char* text, uint16_t colour, uint8_t scale = 2);
  // Text drawn directly over the scene with a 1-pixel outline in outlineColour
  // (transparent HUD: no opaque backing cards).
  void TextOutlined(int x, int y, const char* text, uint16_t colour,
                    uint16_t outlineColour, uint8_t scale = 1);
  void FillRect(int x, int y, int w, int h, uint16_t colour);
  // Translucent rectangle: alpha 0..255 (255 is opaque). Used by the flight HUD
  // cards so the scene shows through the menu-palette panels.
  void FillRectAlpha(int x, int y, int w, int h, uint16_t colour, uint8_t alpha);
  void Line(int x0, int y0, int x1, int y1, uint16_t colour, uint8_t thickness = 1);
  void Ring(int cx, int cy, int radius, uint16_t colour);
  void Dot(int cx, int cy, int radius, uint16_t colour);
  // Blits an RGB565 image (e.g. the attitude PIP) with no scaling.
  // Blits an RGB565 image (e.g. the attitude window) with no scaling. Pixels
  // equal to keyColour are skipped when useKey is set, so the scene shows
  // through.
  void Image(int x, int y, int w, int h, const uint16_t* pixels, uint16_t keyColour = 0,
             bool useKey = false);

  // Per-face colours need four vertices a face; the ASW15 mesh (248 triangles)
  // plus the terrain needs about 1120, so 1300 leaves headroom.
  static const int MAX_VERTS = 1300;
  static const int MAX_TRIS = 1400;
  static const int MAX_CLIPPED = 64;
  // The radio page plus the HUD, wind vane and attitude-window frame needs about
  // 70. At 48 the tail of the list was silently dropped, which is why the radio
  // buttons and the lower menu rows disappeared.
  static const int MAX_OVERLAYS = 96;

 private:
  struct STri {
    uint16_t v[3];
    uint8_t depthOnly;
  };
  struct CTri {
    RenderSVert s[3];
    uint16_t c[3];
    uint8_t depthOnly;
  };
  struct Overlay {
    enum Kind : uint8_t {
      OV_TEXT,
      OV_RECT,
      OV_LINE,
      OV_RING,
      OV_DOT,
      OV_IMAGE,
      OV_RECT_ALPHA,
      OV_TEXT_OUTLINE
    } kind;
    int16_t x, y, w, h;
    uint16_t colour;
    uint8_t scale;
    const uint16_t* img;  // OV_IMAGE only
    uint16_t key;         // OV_IMAGE: transparent colour
    bool keyed;
    char text[32];
  };

  void AddOverlay(Overlay& o);
  void DrawOverlays(uint16_t* colourBuf, int bandY, int bandH);
  // Orders the frame's triangles nearest-first so the depth test can reject
  // occluded pixels early. Called at the start of Flush().
  void SortNearFirst();
  // Target size of the current frame (the screen, or a small offscreen patch).
  int w_ = SCR_W, h_ = SCR_H, bandH_ = BAND_HEIGHT;
  uint16_t* out_ = nullptr;  // offscreen destination, or null for the display

  void AddTriangleImpl(int i0, int i1, int i2, bool depthOnly);
  void AddClipped(const RenderVVert& a, const RenderVVert& b, const RenderVVert& c,
                  const uint16_t colours[3], bool depthOnly);
  void RasteriseTriangle(const RenderSVert& a, const RenderSVert& b, const RenderSVert& c,
                         const uint16_t colours[3], uint16_t* colourBuf, uint16_t* depthBuf,
                         int bandY, int bandH, bool depthOnly);

  Camera cam_;
  BandDisplay* display_ = nullptr;
  uint16_t skyTop_ = 0x02B5, skyHorizon_ = 0x867D;
  uint16_t ground_ = 0;
  bool hasGround_ = false;
  RenderVVert vv_[MAX_VERTS];
  RenderSVert sv_[MAX_VERTS];
  uint16_t vcol_[MAX_VERTS];
  STri tris_[MAX_TRIS];
  CTri clipped_[MAX_CLIPPED];
  Overlay overlays_[MAX_OVERLAYS];
  int nv_ = 0, nt_ = 0, nc_ = 0, no_ = 0;
  int dropped_ = 0;
  uint32_t rasterUs_ = 0, pushUs_ = 0;
  uint32_t passed_ = 0, rejected_ = 0;
  int depthClipX0_ = 0, depthClipY0_ = 0, depthClipX1_ = SCR_W - 1, depthClipY1_ = SCR_H - 1;
  bool wireframe_ = false;
  bool fxaa_ = false;
  const int16_t* skyline_ = nullptr;
  int skylineN_ = 0;
  const PhotoFieldData* photo_ = nullptr;
  BandSpanFn bgFn_ = nullptr;
  void* bgCtx_ = nullptr;
};

#endif
