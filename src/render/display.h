// The display the renderer pushes finished bands to.
// On the CYD this is TFT_eSPI; on the PC it writes an image file.
#ifndef PICASIM_DISPLAY_H
#define PICASIM_DISPLAY_H

#include <stdint.h>

class BandDisplay {
 public:
  virtual ~BandDisplay() {}
  // pixels is SCR_W wide, h rows of RGB565. With blocking displays this returns
  // once the band has been sent; with asynchronous overlap (DMA) it may return
  // while the band is still being transferred, and Wait()/the next PushBand()
  // completes it before the buffer is reused.
  virtual void PushBand(int y, int h, const uint16_t* pixels) = 0;
  // Blocks until every previously pushed band has been sent and releases any
  // bus/CS lock held for the transfer.
  virtual void Wait() {}
  // Runtime switch for the asynchronous overlap path; the default display
  // (and the PC dump display) stays synchronous.
  virtual void SetDma(bool on) { (void)on; }
  virtual bool DmaActive() const { return false; }
};

#endif
