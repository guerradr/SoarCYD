// Cheap FXAA-style edge antialiasing for a software-rendered RGB565 band.
//
// The rasteriser is a hard-edged scanline filler, so every triangle edge is a
// staircase - very visible on thin glider wings and ridge lines at 320x240.
// This filter runs on the finished band (before the HUD overlays, so text stays
// crisp): it finds pixels whose 4-neighbour luma range is large, decides
// whether the edge is more horizontal or vertical, and blends the pixel half
// way toward the average of its two neighbours across that edge. Flat areas
// and shallow gradients are untouched.
//
// Cost control: luma is computed once per pixel into three rolling rows (the
// row above, this row, the row below) instead of five times per pixel. That
// took the measured cost on the CYD from ~36 ms to the number in the roadmap.
//
// Rows outside the band are clamped, so a band boundary is one row where the
// filter sees no neighbour. At 16 rows that is invisible in practice and it
// keeps the band pipeline (and its DMA overlap) intact.
#ifndef PICASIM_FXAA_H
#define PICASIM_FXAA_H

#include <stdint.h>
#include <string.h>

namespace fxaa {

// Approximate perceptual luma of an RGB565 colour, 0..~350.
inline int Luma(uint16_t c) {
  return ((c >> 11) & 0x1F) * 2 + ((c >> 5) & 0x3F) * 4 + (c & 0x1F);
}

// Linear blend in RGB565, t = 0..8 (0 = a, 8 = b).
inline uint16_t Blend(uint16_t a, uint16_t b, int t) {
  const int ar = (a >> 11) & 0x1F, ag = (a >> 5) & 0x3F, ab = a & 0x1F;
  const int br = (b >> 11) & 0x1F, bg = (b >> 5) & 0x3F, bb = b & 0x1F;
  return (uint16_t)((((ar * (8 - t) + br * t) >> 3) << 11) |
                    (((ag * (8 - t) + bg * t) >> 3) << 5) |
                    ((ab * (8 - t) + bb * t) >> 3));
}

// Largest band width this filter buffers (the CYD screen is 320).
static const int kMaxWidth = 512;

// Applies the filter to `h` rows of `w` pixels in place. `copy` is scratch of
// w*h words (the source is kept unmodified while the output is written).
inline void ApplyBand(uint16_t* pixels, uint16_t* copy, int w, int h, int threshold = 12) {
  if (!pixels || !copy || w <= 0 || h <= 0 || w > kMaxWidth) return;
  memcpy(copy, pixels, (size_t)w * h * sizeof(uint16_t));

  static uint16_t rows[3][kMaxWidth];
  uint16_t* lumaN = rows[0];
  uint16_t* lumaM = rows[1];
  uint16_t* lumaS = rows[2];
  int minN, maxN, minM, maxM, minS, maxS;
  const uint16_t* row0 = copy;
  const uint16_t* row1 = copy + (size_t)(h > 1 ? 1 : 0) * w;
  minN = minM = minS = 1 << 20;
  maxN = maxM = maxS = -1;
  for (int x = 0; x < w; ++x) {
    const int l0 = Luma(row0[x]);
    lumaN[x] = (uint16_t)l0;
    lumaM[x] = (uint16_t)l0;
    lumaS[x] = (uint16_t)Luma(row1[x]);
    if (l0 < minN) minN = l0;
    if (l0 > maxN) maxN = l0;
    if (l0 < minM) minM = l0;
    if (l0 > maxM) maxM = l0;
    if (lumaS[x] < minS) minS = lumaS[x];
    if (lumaS[x] > maxS) maxS = lumaS[x];
  }

  for (int y = 0; y < h; ++y) {
    const uint16_t* rowM = copy + (size_t)y * w;
    uint16_t* out = pixels + (size_t)y * w;
    // Flat rows (sky, ground, uniform photo areas) cannot hold an edge: skip.
    const int lo = minN < minM ? (minN < minS ? minN : minS) : (minM < minS ? minM : minS);
    const int hi = maxN > maxM ? (maxN > maxS ? maxN : maxS) : (maxM > maxS ? maxM : maxS);
    if (hi - lo < threshold) {
      // nothing to do: `out` still holds the source row
    } else {
      for (int x = 0; x < w; ++x) {
      const int xl = x > 0 ? x - 1 : x;
      const int xr = x < w - 1 ? x + 1 : x;
      const int m = lumaM[x];
      const int n = lumaN[x];
      const int s = lumaS[x];
      const int e = lumaM[xr];
      const int l = lumaM[xl];
      // A horizontal edge (high |N+S-2M|) is blurred vertically and vice versa.
      const int edgeH = (n + s) - 2 * m;
      const int edgeV = (e + l) - 2 * m;
      const int ah = edgeH < 0 ? -edgeH : edgeH;
      const int av = edgeV < 0 ? -edgeV : edgeV;
      int hi = n, lo = n;
      if (s > hi) hi = s;
      if (s < lo) lo = s;
      if (e > hi) hi = e;
      if (e < lo) lo = e;
      if (l > hi) hi = l;
      if (l < lo) lo = l;
      if (m > hi) hi = m;
      if (m < lo) lo = m;
      if (hi - lo < threshold || (ah < threshold && av < threshold)) continue;
      if (av >= ah) {
        // Vertical edge: blend halfway toward the horizontal neighbour average.
        out[x] = Blend(rowM[x], Blend(rowM[xl], rowM[xr], 4), 4);
      } else {
        const uint16_t* rowN = copy + (size_t)(y > 0 ? y - 1 : y) * w;
        const uint16_t* rowS = copy + (size_t)(y < h - 1 ? y + 1 : y) * w;
        out[x] = Blend(rowM[x], Blend(rowN[x], rowS[x], 4), 4);
      }
      }
    }
    // Roll the luma rows: N <- M, M <- S, S <- the next source row.
    uint16_t* tmp = lumaN;
    lumaN = lumaM;
    lumaM = lumaS;
    lumaS = tmp;
    minN = minM;
    maxN = maxM;
    minM = minS;
    maxM = maxS;
    if (y + 2 < h) {
      const uint16_t* r = copy + (size_t)(y + 2) * w;
      minS = 1 << 20;
      maxS = -1;
      for (int x = 0; x < w; ++x) {
        const int v = Luma(r[x]);
        lumaS[x] = (uint16_t)v;
        if (v < minS) minS = v;
        if (v > maxS) maxS = v;
      }
    } else {
      memcpy(lumaS, lumaM, (size_t)w * sizeof(uint16_t));
      minS = minM;
      maxS = maxM;
    }
  }
}

}  // namespace fxaa

#endif
