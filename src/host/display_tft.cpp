// BandDisplay on the CYD: push each band with TFT_eSPI, or stream it over
// serial when a frame dump was requested (for checking the real output).
#include <Arduino.h>
#include <TFT_eSPI.h>

#include "../render/display.h"

namespace {
bool requested = false;
bool capturing = false;
int bandsLeft = 0;
// Frame dumps start with a marker: the firmware also logs over the same port,
// and a log line arriving just before a dump would shift every pixel by half a
// word (which looks like catastrophic colour corruption). The tools scan for
// this marker instead of trusting the byte position.
const uint8_t kDumpMagic[4] = {0xDE, 0xAD, 0xBE, 0xEF};
}  // namespace

void RequestFrameDump() { requested = true; }
bool FrameDumpPending() { return requested; }

class TftBandDisplay : public BandDisplay {
 public:
  explicit TftBandDisplay(TFT_eSPI& tft) : tft_(tft) {}
  void PushBand(int y, int h, const uint16_t* pixels) override {
    // Bands are pushed bottom-to-top, so capture by count, not by y: the dump
    // tool reassembles them in reverse arrival order.
    if (requested) {
      requested = false;
      capturing = true;
      bandsLeft = 240 / h;
      Serial.write(kDumpMagic, sizeof(kDumpMagic));
    }
    if (capturing) {
      Serial.write((const uint8_t*)pixels, 320 * h * 2);
      if (--bandsLeft <= 0) capturing = false;
      return;
    }
    // v0.19 pushed these bands with pushImageDMA and a manual byte swap for
    // speed. The buffers verified perfectly over serial while the panel showed
    // a garbled half-image, so that path is not trustworthy on this board:
    // this is the v0.18 call that was confirmed on the real display.
    tft_.pushImage(0, y, 320, h, pixels);
  }

 private:
  TFT_eSPI& tft_;
};

BandDisplay* CreateTftBandDisplay(TFT_eSPI& tft) { return new TftBandDisplay(tft); }
