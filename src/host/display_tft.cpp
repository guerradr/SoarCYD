// BandDisplay on the CYD: push each band with TFT_eSPI, or stream it over
// serial when a frame dump was requested (for checking the real output).
#include <Arduino.h>
#include <TFT_eSPI.h>

#include "../render/display.h"

namespace {
bool requested = false;
bool capturing = false;
int bandsLeft = 0;
}  // namespace

void RequestFrameDump() { requested = true; }

class TftBandDisplay : public BandDisplay {
 public:
  explicit TftBandDisplay(TFT_eSPI& tft) : tft_(tft) {}

  // Waits for any transfer still reading the buffer the renderer is about to
  // overwrite. With alternating buffers this is normally already finished.
  // Bounded: a transfer that never reports completion must not freeze the
  // game (that would look exactly like a crash), so after 100 ms the wait is
  // abandoned and the band is drawn synchronously instead.
  void Wait() override { BoundedWait(); }

  void PushBand(int y, int h, const uint16_t* pixels) override {
    // Bands are pushed bottom-to-top, so capture by count, not by y: the dump
    // tool reassembles them in reverse arrival order.
    if (requested) {
      requested = false;
      capturing = true;
      bandsLeft = 240 / h;
      BoundedWait();  // no transfer may still read the buffer we stream
    }
    if (capturing) {
      Serial.write((const uint8_t*)pixels, 320 * h * 2);
      if (--bandsLeft <= 0) capturing = false;
      return;
    }
    // The ST7789 wants big-endian pixels. TFT_eSPI's own byte-swap path writes
    // one 16-bit word per SPI register access (about 6 ms a band, 90 ms a
    // frame); swapping here costs one pass over 5120 words and then the whole
    // band goes out as one DMA transfer.
    uint16_t* buf = const_cast<uint16_t*>(pixels);
    for (int i = 0, n = 320 * h; i < n; ++i) buf[i] = (uint16_t)(buf[i] >> 8 | buf[i] << 8);
    if (dmaStuck) {
      tft_.pushImage(0, y, 320, h, buf);  // swapping is off: pixels are ready
    } else {
      tft_.pushImageDMA(0, y, 320, h, buf);
    }
  }

 private:
  // dmaWait() spins until the completion callback fires. If that callback is
  // ever missed the loop would hang forever; give up after 100 ms and stop
  // using DMA, which keeps the game alive and visible.
  void BoundedWait() {
    const uint32_t start = millis();
    while (tft_.dmaBusy()) {
      if (millis() - start > 100) {
        dmaStuck = true;
        ++stuckCount;
        Serial.printf("[disp] DMA stalled %u times, using blocking push\n",
                      (unsigned)stuckCount);
        return;
      }
    }
  }

  TFT_eSPI& tft_;
  bool dmaStuck = false;
  uint32_t stuckCount = 0;
};

BandDisplay* CreateTftBandDisplay(TFT_eSPI& tft) { return new TftBandDisplay(tft); }
