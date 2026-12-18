// One lens setting for Pilot view: Off, PIP, MAG or Auto (PIP normally, MAG
// once the model is barely readable). Only one lens is ever active.
#ifndef PICASIM_LENS_H
#define PICASIM_LENS_H

const int kLensOff = 0;
const int kLensPip = 1;
const int kLensMag = 2;
const int kLensAuto = 3;

const int kLensDisplayNone = 0;
const int kLensDisplayPip = 1;
const int kLensDisplayMag = 2;

// Auto's small-model latch: MAG takes over once the projected wing span drops
// below `onPx` and hands back to PIP only above `offPx`, so a model hovering at
// the threshold cannot flicker between the two lenses.
struct LensLatch {
  bool active = false;
  bool Update(float spanPx, float onPx = 16.0f, float offPx = 22.0f) {
    if (active) {
      if (spanPx > offPx) active = false;
    } else if (spanPx > 0.0f && spanPx < onPx) {
      active = true;
    }
    return active;
  }
};

// Resolve the menu setting to the one lens shown this frame. `modelSmall` is
// the latched span test above. Explicit MAG always magnifies - the trigger is
// only an Auto rule - and there is no path that returns two lenses.
inline int LensDisplayFor(int setting, bool modelSmall) {
  switch (setting) {
    case kLensPip:
      return kLensDisplayPip;
    case kLensMag:
      return kLensDisplayMag;
    case kLensAuto:
      return modelSmall ? kLensDisplayMag : kLensDisplayPip;
    case kLensOff:
    default:
      return kLensDisplayNone;
  }
}

#endif
