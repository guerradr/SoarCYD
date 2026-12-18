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

// Consecutive-frame identity soak (serial I): hashes every 16-row band as it
// arrives at the display, logs one line per frame so serial output interleaves
// with the DMA pushes, and reports any frame that differs from the first.
bool identityActive = false;
int identityTarget = 0, identityDone = 0, identityMismatch = 0;
bool identityHaveRef = false;
uint32_t identityRefHash = 0, identityFrameHash = 2166136261u;

void IdentityHashBand(int y, int h, const uint16_t* pixels) {
  if (!identityActive) return;
  const uint32_t* p32 = (const uint32_t*)pixels;
  const int words = (320 * h) / 2;
  uint32_t hash = identityFrameHash;
  for (int i = 0; i != words; ++i) {
    const uint32_t v = p32[i];
    hash = (hash ^ (v & 0xFFFFu)) * 16777619u;
    hash = (hash ^ (v >> 16)) * 16777619u;
  }
  identityFrameHash = hash;
  if (y == 0) {  // last band of the frame (bands arrive bottom-to-top)
    if (!identityHaveRef) {
      identityRefHash = hash;
      identityHaveRef = true;
    } else if (hash != identityRefHash) {
      ++identityMismatch;
    }
    ++identityDone;
    Serial.printf("[disp] identity %d/%d hash %08x%s\n", identityDone, identityTarget,
                  (unsigned)hash, hash == identityRefHash ? "" : " MISMATCH");
    if (identityDone >= identityTarget) {
      Serial.printf("[disp] identity done %d/%d mismatches %d hash %08x\n", identityDone,
                    identityTarget, identityMismatch, (unsigned)identityRefHash);
      identityActive = false;
    }
    identityFrameHash = 2166136261u;
  }
}
}  // namespace

void RequestFrameDump() { requested = true; }
bool FrameDumpPending() { return requested; }
void StartFrameIdentityCheck(int frames) {
  identityActive = frames > 0;
  identityTarget = frames;
  identityDone = identityMismatch = 0;
  identityHaveRef = false;
  identityFrameHash = 2166136261u;
  identityRefHash = 0;
  Serial.printf("[disp] identity start %d frames\n", frames);
}

class TftBandDisplay : public BandDisplay {
 public:
  explicit TftBandDisplay(TFT_eSPI& tft) : tft_(tft) {
#ifdef PICASIM_PUSH_OVERLAP
    useDma_ = tft_.DMA_Enabled;
#endif
  }

  void SetDma(bool on) override {
#ifdef PICASIM_PUSH_OVERLAP
    Wait();
    useDma_ = on && tft_.DMA_Enabled;
#else
    (void)on;
#endif
  }
  bool DmaActive() const override { return useDma_; }

  void Wait() override {
#ifdef PICASIM_PUSH_OVERLAP
    if (writeOpen_) {
      // endWrite() waits for DMA_BUSY_CHECK and releases CS / the SPI
      // transaction opened by startWrite() for the asynchronous transfer.
      tft_.endWrite();
      writeOpen_ = false;
    }
#endif
  }

  void PushBand(int y, int h, const uint16_t* pixels) override {
    IdentityHashBand(y, h, pixels);
    // Bands are pushed bottom-to-top, so capture by count, not by y: the dump
    // tool reassembles them in reverse arrival order.
    if (requested) {
      requested = false;
      capturing = true;
      bandsLeft = 240 / h;
      Wait();  // no transfer may still be in flight while capturing
      Serial.write(kDumpMagic, sizeof(kDumpMagic));
    }
    if (capturing) {
      Serial.write((const uint8_t*)pixels, 320 * h * 2);
      if (--bandsLeft <= 0) capturing = false;
      return;
    }
#ifdef PICASIM_PUSH_OVERLAP
    if (useDma_) {
      // Swap to the ST7789's big-endian byte order here, before waiting for
      // the previous band: with two colour buffers the previous DMA reads the
      // other band, so this CPU pass overlaps that transfer. Then use the
      // non-swapping pushImageDMA(const uint16_t*) overload (a non-const
      // pointer would pick the overload that swaps a second time). startWrite
      // holds CS low across the asynchronous transfer.
      uint32_t* words = (uint32_t*)const_cast<uint16_t*>(pixels);
      const int n = (320 * h) / 2;
      for (int i = 0; i != n; ++i) {
        const uint32_t v = words[i];
        words[i] = ((v & 0x00FF00FFu) << 8) | ((v & 0xFF00FF00u) >> 8);
      }
      if (!writeOpen_) {
        tft_.startWrite();
        writeOpen_ = true;
      }
      tft_.pushImageDMA(0, y, 320, h, (const uint16_t*)pixels);
      return;
    }
#endif
    // Proven v0.18 blocking path: TFT_eSPI's own byte swap and pushImage.
    tft_.pushImage(0, y, 320, h, pixels);
  }

 private:
  TFT_eSPI& tft_;
  bool useDma_ = false;
  bool writeOpen_ = false;
};

BandDisplay* CreateTftBandDisplay(TFT_eSPI& tft) { return new TftBandDisplay(tft); }
