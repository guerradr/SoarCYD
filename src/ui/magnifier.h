// Centre magnifier for a model that is only a few pixels across: a small
// offscreen view aimed at the glider, blitted over the scene with the
// renderer's keyed transparency and a thin frame.
#ifndef PICASIM_MAGNIFIER_H
#define PICASIM_MAGNIFIER_H

#include <math.h>
#include <stdint.h>

#include "../render/renderer.h"

namespace MagnifierLayout {
const int kSize = 64;
const int kX = (SCR_W - kSize) / 2;
const int kY = (SCR_H - kSize) / 2;
const int kRadius = kSize / 2;
const float kTriggerRadiusPx = 5.0f;
}  // namespace MagnifierLayout

// Projected screen radius of the model's bounding radius (pixels). A zero or
// negative distance is treated as invalid/large so the magnifier stays off.
inline float ModelScreenRadiusPx(float focalPx, float modelRadiusM, float distanceM) {
  if (!(distanceM > 0.1f) || !(focalPx > 0.0f) || !(modelRadiusM > 0.0f)) return 1e9f;
  return focalPx * modelRadiusM / distanceM;
}

// The magnifier is a Pilot-view aid: hide it in chase view and when the user
// switched MAG Off. It appears only while the model is below the trigger size.
inline bool MagnifierActive(bool pilotView, bool enabled, float projectedRadiusPx) {
  return pilotView && enabled && projectedRadiusPx > 0.0f &&
         projectedRadiusPx < MagnifierLayout::kTriggerRadiusPx;
}

inline void DrawMagnifier(Renderer& r, const uint16_t* pixels, uint16_t keyColour) {
  if (!pixels) return;
  const int cx = SCR_W / 2, cy = SCR_H / 2;
  r.Ring(cx, cy, MagnifierLayout::kRadius, RGB565(205, 215, 225));
  r.Image(MagnifierLayout::kX, MagnifierLayout::kY, MagnifierLayout::kSize,
          MagnifierLayout::kSize, pixels, keyColour, true);
}

#endif
