// The display the renderer pushes finished bands to.
// On the CYD this is TFT_eSPI; on the PC it writes an image file.
#ifndef PICASIM_DISPLAY_H
#define PICASIM_DISPLAY_H

#include <stdint.h>

class BandDisplay {
 public:
  virtual ~BandDisplay() {}
  // pixels is SCR_W wide, h rows of RGB565. h rows must be sent before this
  // returns unless Wait() is used to start an asynchronous transfer.
  virtual void PushBand(int y, int h, const uint16_t* pixels) = 0;
  // Blocks until every previously pushed band has been sent. Called before a
  // band buffer is reused, so rasterising the next band can overlap a transfer.
  virtual void Wait() {}
};

#endif
