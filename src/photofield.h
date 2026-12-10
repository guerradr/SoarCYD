// A test photofield: a photographic-style panorama used as the backdrop instead
// of a sky gradient, for a flat site where the lift comes from thermals.
//
// A real photofield is a photograph wrapped round the site. This is the same
// problem in miniature: a table of colours indexed by azimuth and elevation,
// sampled per pixel. Storing palette indices rather than RGB565 keeps it at
// 256 x 128 bytes, and sampling is one addition and two loads per pixel, which
// is what a real image lookup would cost.
//
// Only the part at and above the horizon is drawn: the near ground is painted by
// the renderer's own ground gradient, so the panorama only has to supply the sky
// and the distant ranges. The ranges sit *above* the true horizon (they are
// above eye level), stacked far-to-near, palest at the back.
#ifndef PICASIM_PHOTOFIELD_H
#define PICASIM_PHOTOFIELD_H

#include <math.h>
#include <stdlib.h>

#include <stdint.h>

#include "render/renderer.h"

struct Photofield {
  static const int kAz = 256;   // azimuth bins over a full turn
  static const int kEl = 128;   // elevation bins, top of the sky to the horizon
  static const int kPalette = 16;

  uint8_t* cell = nullptr;  // kEl rows of kAz indices, heap allocated
  uint16_t palette[kPalette];

  // Elevation covered by the table, in radians. The renderer clamps past the
  // edges, so this has to span everything the screen can show: +-0.6 rad covers
  // a 70 degree lens aimed 10 degrees off level.
  static constexpr float kElTop = 0.60f;
  static constexpr float kElBottom = -0.60f;

  // Fills `cells` (kEl rows of kAz palette indices). The caller owns the memory:
  // one panorama buffer serves every photo site.
  void Build(uint8_t* cells) {
    cell = cells;
    // Palette. Sky: six tones from zenith to horizon, so the gradient is smooth
    // without any per-pixel blending. Then three ridge tones, palest and furthest
    // at the back, and seven field greens for the sliver below the horizon.
    // Sky: eight tones from zenith to horizon. Then three ranges and their lit
    // crests, then the field. Palette indices are what the per-pixel fill reads.
    palette[0] = RGB565(48, 94, 168);
    palette[1] = RGB565(56, 102, 176);
    palette[2] = RGB565(68, 114, 186);
    palette[3] = RGB565(84, 130, 196);
    palette[4] = RGB565(104, 146, 206);
    palette[5] = RGB565(128, 164, 214);
    palette[6] = RGB565(156, 186, 222);
    palette[7] = RGB565(190, 210, 234);   // just above the horizon
    // Each range is a clear step darker than the one behind it, so the layers
    // separate even on a 320 px panel.
    palette[8] = RGB565(132, 150, 168);   // far range
    palette[9] = RGB565(98, 122, 112);    // middle range
    palette[10] = RGB565(66, 90, 74);     // nearest range
    palette[11] = RGB565(158, 174, 190);  // far crest
    palette[12] = RGB565(120, 142, 132);  // middle crest
    palette[13] = RGB565(86, 110, 94);    // near crest
    palette[14] = RGB565(96, 132, 76);    // field
    palette[15] = RGB565(108, 138, 88);   // field further out
    if (!cell) return;

    // Precompute the three ridge lines per azimuth. The shading needs each
    // column's neighbours, so the lines are built first and read afterwards.
    static float lineFar[kAz], lineMid[kAz], lineNear[kAz];
    for (int a = 0; a != kAz; ++a) {
      const float az = -3.14159265f + (a + 0.5f) * 6.2831853f / (float)kAz;
      // Three ranges, far to near. Each base height is high enough that the
      // wave, which only ever lowers it, cannot let one range cross the one
      // behind it: the bands stay separate on every bearing, so none can
      // collapse to a line. The waves are fast enough that several peaks fall
      // across a 70 deg view, so the skyline reads as hills rather than a band.
      const float w1 = 0.5f + 0.5f * sinf(az * 3.1f + 1.9f) +
                       0.25f * sinf(az * 7.3f + 0.4f);
      const float w2 = 0.5f + 0.5f * sinf(az * 5.2f + 0.7f) +
                       0.25f * sinf(az * 9.1f + 2.1f);
      const float w3 = 0.5f + 0.5f * sinf(az * 6.7f + 0.6f) +
                       0.25f * sinf(az * 11.3f + 2.2f);
      lineFar[a] = 0.190f - 0.045f * w1;
      lineMid[a] = 0.120f - 0.030f * w2;
      lineNear[a] = 0.060f - 0.022f * w3;
    }

    for (int e = 0; e != kEl; ++e) {
      // Row 0 is the top of the sky.
      const float el = kElTop + (kElBottom - kElTop) * ((float)e + 0.5f) / (float)kEl;
      for (int a = 0; a != kAz; ++a) {
        const float ridgeFar = lineFar[a];
        const float ridgeMid = lineMid[a];
        const float ridgeNear = lineNear[a];
        // Which way the line runs decides whether that face of the hill catches
        // the light: a slope climbing to the right is lit, a falling one is in
        // shadow. Without this the ranges are flat stripes.
        const int an = (a + 1) % kAz;
        const bool farLit = lineFar[an] > ridgeFar;
        const bool midLit = lineMid[an] > ridgeMid;
        const bool nearLit = lineNear[an] > ridgeNear;

        // A lit crest along the top edge completes the shape.
        const float crest = 0.010f;
        uint8_t c;
        if (el > ridgeFar) {
          // Sky: eight tones between the zenith and the horizon. The table only
          // stores indices, so the gradient is quantised in the bake, not in
          // the fill.
          const float t = (kElTop - el) / (kElTop - 0.014f);  // 0 top, 1 horizon
          int s = (int)(t * 7.0f + 0.5f);
          if (s < 0) s = 0;
          if (s > 7) s = 7;
          c = (uint8_t)s;
        } else if (el > ridgeMid) {
          c = (el > ridgeFar - crest || farLit) ? 11 : 8;
        } else if (el > ridgeNear) {
          c = (el > ridgeMid - crest || midLit) ? 12 : 9;
        } else if (el > 0.0f) {
          c = (el > ridgeNear - crest || nearLit) ? 13 : 10;
        } else {
          c = (el > -0.02f) ? 15 : 14;  // field
        }
        cell[e * kAz + a] = c;
      }
    }
  }

  // Palette index for an azimuth and elevation, both in radians.
  uint8_t IndexAt(float az, float el) const {
    if (!cell) return 0;
    int a = (int)((az + 3.14159265f) / 6.2831853f * (float)kAz);
    if (a < 0) a = 0;
    if (a >= kAz) a = kAz - 1;
    int e = (int)((kElTop - el) / (kElTop - kElBottom) * (float)kEl);
    if (e < 0) e = 0;
    if (e >= kEl) e = kEl - 1;
    return cell[e * kAz + a];
  }
};

#endif
