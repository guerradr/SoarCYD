// BandDisplay on the CYD: push each band with TFT_eSPI, or stream it over
// serial when a frame dump was requested (for checking the real output).
#include <Arduino.h>
#include <TFT_eSPI.h>

#include "../render/display.h"

namespace {
bool requested = false;
bool capturing = false;
}  // namespace

void RequestFrameDump() { requested = true; }

class TftBandDisplay : public BandDisplay {
 public:
  explicit TftBandDisplay(TFT_eSPI& tft) : tft_(tft) {}
  void PushBand(int y, int h, const uint16_t* pixels) override {
    // Start the dump on the first band of a frame, end it on the last one.
    if (requested && y == 0) {
      requested = false;
      capturing = true;
    }
    if (capturing) {
      Serial.write((const uint8_t*)pixels, 320 * h * 2);
      if (y + h >= 240) capturing = false;
      return;
    }
    tft_.pushImage(0, y, 320, h, pixels);
  }

 private:
  TFT_eSPI& tft_;
};

BandDisplay* CreateTftBandDisplay(TFT_eSPI& tft) { return new TftBandDisplay(tft); }
