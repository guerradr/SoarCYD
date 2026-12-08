// BandDisplay on the CYD: push each band with TFT_eSPI.
#include <TFT_eSPI.h>

#include "../render/display.h"

class TftBandDisplay : public BandDisplay {
 public:
  explicit TftBandDisplay(TFT_eSPI& tft) : tft_(tft) {}
  void PushBand(int y, int h, const uint16_t* pixels) override {
    tft_.pushImage(0, y, 320, h, pixels);
  }

 private:
  TFT_eSPI& tft_;
};

BandDisplay* CreateTftBandDisplay(TFT_eSPI& tft) { return new TftBandDisplay(tft); }
