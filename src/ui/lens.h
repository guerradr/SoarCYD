// One lens setting for Pilot view: Off, PIP, MAG or Auto (PIP normally, MAG
// when the model is only a few pixels across). Only one lens is ever active.
#ifndef PICASIM_LENS_H
#define PICASIM_LENS_H

const int kLensOff = 0;
const int kLensPip = 1;
const int kLensMag = 2;
const int kLensAuto = 3;

const int kLensDisplayNone = 0;
const int kLensDisplayPip = 1;
const int kLensDisplayMag = 2;

// Resolve the menu setting to the one lens shown this frame. `modelSmall` is
// true when the model's projected screen radius is below the MAG trigger.
// Returning None means no lens is drawn; there is no path that returns two.
inline int LensDisplayFor(int setting, bool modelSmall) {
  switch (setting) {
    case kLensPip:
      return kLensDisplayPip;
    case kLensMag:
      return modelSmall ? kLensDisplayMag : kLensDisplayNone;
    case kLensAuto:
      return modelSmall ? kLensDisplayMag : kLensDisplayPip;
    case kLensOff:
    default:
      return kLensDisplayNone;
  }
}

#endif
