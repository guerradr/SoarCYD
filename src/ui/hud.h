// Flight HUD drawn in the menu palette: navy cards with slate borders, white
// labels, yellow values, green/orange lift/sink. No opaque black rectangles.
// The attitude window (PIP), touch-stick ring and crash message are independent
// of the HUD On/Off switch; HudVisibleFlags() is the single source of truth
// shared by the main loop and the PC HUD tests.
#ifndef PICASIM_HUD_H
#define PICASIM_HUD_H

#include <stdint.h>

#include "../render/renderer.h"

namespace HudLayout {
const int kCardY = 4, kCardH = 38;
const int kLeftX = 4, kLeftW = 88;
const int kMidX = 94, kMidW = 112;
const int kPipX = SCR_W - 80 - 4, kPipY = 2, kPipW = 80, kPipH = 48;
const int kInputX = 4, kInputY = SCR_H - 11, kInputH = 9;
const int kFpsX = SCR_W - 47, kFpsY = SCR_H - 11, kFpsW = 44, kFpsH = 10;
const int kHintX = 4, kHintY = 52, kHintW = 146, kHintH = 11;
const int kStickCx = 86, kStickCy = 168, kStickR = 64, kStickGuard = 8;
const int kTouchRingR = 40;
const int kCrashY = 72, kCrashH = 22;
}  // namespace HudLayout

// Shared menu-style palette (navy cards, slate rows, white labels, yellow
// values, green lift, orange sink). Exposed so the HUD tests can assert that
// no overlay uses opaque black and can find the climb bar / lift colours.
namespace HudPalette {
const uint16_t kPanelBg = RGB565(10, 14, 20);
const uint16_t kRowBg = RGB565(28, 38, 48);
const uint16_t kBarTrack = RGB565(34, 44, 56);
const uint16_t kLabelCol = RGB565(225, 232, 240);
const uint16_t kValueCol = RGB565(255, 214, 80);
const uint16_t kHintCol = RGB565(150, 160, 170);
const uint16_t kLiftCol = RGB565(80, 230, 120);
const uint16_t kSinkCol = RGB565(255, 150, 40);
// HUD card translucency (0..255); text and small gauges stay opaque.
const uint8_t kPanelAlpha = 176;
const uint8_t kRowAlpha = 150;
}  // namespace HudPalette

enum HudFlag : uint32_t {
  kHudSpeed = 1u << 0,
  kHudAgl = 1u << 1,
  kHudVario = 1u << 2,
  kHudBar = 1u << 3,
  kHudTimer = 1u << 4,
  kHudBest = 1u << 5,
  kHudVane = 1u << 6,
  kHudInput = 1u << 7,
  kHudCoreSink = 1u << 8,
  kHudFps = 1u << 9,
  kHudPip = 1u << 10,
  kHudStickRing = 1u << 11,
  kHudCrash = 1u << 12,
};
const uint32_t kHudLayerFlags =
    kHudSpeed | kHudAgl | kHudVario | kHudBar | kHudTimer | kHudBest | kHudVane | kHudInput |
    kHudCoreSink | kHudFps;

struct HudData {
  float speed = 0.0f;
  float agl = 0.0f;
  float vario = 0.0f;
  float fps = 0.0f;
  float lift = 0.0f;
  float timeSec = 0.0f;
  float bestSec = 0.0f;
  bool beatsBest = false;
  const char* inputName = "touch";
  bool rcValid = false;
  Vec3 wind;
  Vec3 camForward;
};

// Exact element visibility for the current state. HUD On adds the flight HUD
// layer; HUD Off removes all of it while PIP, stick ring and crash message keep
// their own independent flags.
inline uint32_t HudVisibleFlags(bool hudOn, bool devBuild, bool touchActive, bool crashed,
                                bool pipOn, float lift) {
  uint32_t f = 0;
  if (hudOn) {
    f |= kHudSpeed | kHudAgl | kHudVario | kHudBar | kHudTimer | kHudBest | kHudVane | kHudInput;
    if (lift > 1.2f || lift < -0.8f) f |= kHudCoreSink;
    if (devBuild) f |= kHudFps;
  }
  if (pipOn) f |= kHudPip;
  if (touchActive) f |= kHudStickRing;
  if (crashed) f |= kHudCrash;
  return f;
}

void DrawHud(Renderer& r, const HudData& d, uint32_t flags);
void DrawBootHint(Renderer& r);
void DrawCrashBanner(Renderer& r, const char* text, bool record);

#endif
