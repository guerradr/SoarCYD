#include "hud.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../score.h"
#include "../wind_vane.h"

namespace {
using namespace HudPalette;
const int kLeftX = HudLayout::kLeftX, kLeftW = HudLayout::kLeftW;
const int kMidX = HudLayout::kMidX, kMidW = HudLayout::kMidW;
const int kCardY = HudLayout::kCardY, kCardH = HudLayout::kCardH;
const int kMidRowX = kMidX + 2, kMidRowW = 64;
const int kMidTextX = kMidRowX + 3;
const int kMidTextRight = kMidRowX + kMidRowW - 2;
}  // namespace

//==============================================================================
void DrawHud(Renderer& r, const HudData& d, uint32_t flags) {
  if ((flags & kHudLayerFlags) == 0) return;
  char buf[32];

  // Top-left compact card: speed, height above ground, climb + bar. Draw the
  // slate panel once and the navy frame/gaps on top: the same visible navy
  // cards with slate rows as drawing navy first and overwriting it with rows,
  // but without replaying thousands of hidden pixels.
  if (flags & (kHudSpeed | kHudAgl | kHudVario | kHudBar)) {
    r.FillRect(kLeftX, kCardY, kLeftW, kCardH, kRowBg);
    r.FillRect(kLeftX, kCardY, kLeftW, 2, kPanelBg);
    r.FillRect(kLeftX, kCardY + kCardH - 2, kLeftW, 2, kPanelBg);
    r.FillRect(kLeftX, kCardY + 2, 2, kCardH - 4, kPanelBg);
    r.FillRect(kLeftX + kLeftW - 2, kCardY + 2, 2, kCardH - 4, kPanelBg);
    if (flags & kHudSpeed) {
      r.Text(kLeftX + 5, kCardY + 3, "SPD", kLabelCol, 1);
      snprintf(buf, sizeof buf, "%.1f m/s", d.speed);
      r.Text(kLeftX + kLeftW - 4 - (int)strlen(buf) * 6, kCardY + 3, buf, kValueCol, 1);
    }
    if (flags & kHudAgl) {
      r.FillRect(kLeftX + 2, kCardY + 12, kLeftW - 4, 1, kPanelBg);
      r.Text(kLeftX + 5, kCardY + 14, "AGL", kLabelCol, 1);
      snprintf(buf, sizeof buf, "%.0f m", d.agl);
      r.Text(kLeftX + kLeftW - 4 - (int)strlen(buf) * 6, kCardY + 14, buf, kValueCol, 1);
    }
    if (flags & (kHudVario | kHudBar)) {
      r.FillRect(kLeftX + 2, kCardY + 23, kLeftW - 4, 1, kPanelBg);
      if (flags & kHudVario) {
        r.Text(kLeftX + 5, kCardY + 26, "CLB", kLabelCol, 1);
        snprintf(buf, sizeof buf, "%+.1f", d.vario);
        r.Text(kLeftX + 27, kCardY + 26, buf, d.vario >= 0.0f ? kLiftCol : kSinkCol, 1);
      }
      if (flags & kHudBar) {
        const int bx = kLeftX + 55, bw = kLeftW - 59, by = kCardY + 29, bh = 5;
        r.FillRect(bx, by, bw, bh, kBarTrack);
        const int cx = bx + bw / 2;
        float v = d.vario;
        if (v > 4.0f) v = 4.0f;
        if (v < -4.0f) v = -4.0f;
        int half = (int)(fabsf(v) / 4.0f * (float)(bw / 2) + 0.5f);
        if (half < 1) half = 1;
        if (v >= 0.0f)
          r.FillRect(cx, by + 1, half, bh - 2, kLiftCol);
        else
          r.FillRect(cx - half, by + 1, half, bh - 2, kSinkCol);
      }
    }
  }

  // Top-centre card: flight timer / best and the wind vane.
  if (flags & (kHudTimer | kHudBest | kHudVane | kHudCoreSink)) {
    r.FillRect(kMidX, kCardY, kMidW, kCardH, kPanelBg);
    char t[8], b[8];
    if (flags & kHudTimer) {
      r.FillRect(kMidRowX, kCardY + 2, kMidRowW, 10, kRowBg);
      r.Text(kMidTextX, kCardY + 3, "TIME", kLabelCol, 1);
      FormatDuration(t, sizeof t, d.timeSec);
      const uint16_t tc = d.beatsBest ? kLiftCol : kValueCol;
      r.Text(kMidTextRight - (int)strlen(t) * 6, kCardY + 3, t, tc, 1);
    }
    if (flags & kHudBest) {
      r.FillRect(kMidRowX, kCardY + 13, kMidRowW, 10, kRowBg);
      r.Text(kMidTextX, kCardY + 14, "BEST", kLabelCol, 1);
      FormatDuration(b, sizeof b, d.bestSec);
      r.Text(kMidTextRight - (int)strlen(b) * 6, kCardY + 14, b, kValueCol, 1);
    }
    if (flags & kHudCoreSink) {
      r.FillRect(kMidRowX, kCardY + 24, kMidRowW, 12, kRowBg);
      const bool core = d.lift > 0.0f;
      r.Text(kMidTextX, kCardY + 26, core ? "CORE" : "SINK", core ? kLiftCol : kSinkCol, 1);
    }
    if (flags & kHudVane) {
      const int cx = kMidX + 88, cy = kCardY + 15, radius = 11;
      r.Ring(cx, cy, radius, kLabelCol);
      float sx, sy;
      if (!WindVaneDir(d.wind, d.camForward, &sx, &sy)) {
        r.Text(cx - 12, kCardY + 29, "calm", kLabelCol, 1);
      } else {
        const int rr = radius - 3;
        const int tx = cx + (int)(sx * rr), ty = cy + (int)(sy * rr);
        r.Line(cx - (int)(sx * rr), cy - (int)(sy * rr), tx, ty, kValueCol, 2);
        const float c = cosf(0.6f), s = sinf(0.6f);
        for (int k = -1; k <= 1; k += 2) {
          const float bx = -sx * c - (-sy) * s * k;
          const float by = -sx * s * k + (-sy) * c;
          r.Line(tx, ty, tx + (int)(bx * 5.0f), ty + (int)(by * 5.0f), kValueCol, 2);
        }
        const float speed = sqrtf(d.wind.x * d.wind.x + d.wind.y * d.wind.y);
        snprintf(buf, sizeof buf, "%.0f m/s", speed);
        r.Text(cx - (int)strlen(buf) * 3, kCardY + 29, buf, kLabelCol, 1);
      }
    }
  }

  // Input source label above the attitude window (top-right): a small card
  // just wide enough for the name.
  if (flags & kHudInput) {
    const char* name = d.inputName ? d.inputName : "touch";
    const int len = (int)strlen(name);
    const int w = len * 6 + 4;
    const int x = HudLayout::kPipX + (HudLayout::kPipW - w) / 2;
    r.FillRect(x, HudLayout::kInputY, w, HudLayout::kInputH, kPanelBg);
    r.Text(x + 2, HudLayout::kInputY + 1, name, d.rcValid ? kLiftCol : kValueCol, 1);
  }

  // FPS readout, dev builds only, bottom-right clear of the touch stick.
  if (flags & kHudFps) {
    snprintf(buf, sizeof buf, "%.0f fps", d.fps);
    const int w = (int)strlen(buf) * 6 + 4;
    const int x = SCR_W - 3 - w;
    r.FillRect(x, HudLayout::kFpsY, w, HudLayout::kFpsH, kPanelBg);
    r.Text(x + 2, HudLayout::kFpsY + 2, buf, kHintCol, 1);
  }
}

//==============================================================================
void DrawBootHint(Renderer& r) {
  r.FillRect(HudLayout::kHintX, HudLayout::kHintY, HudLayout::kHintW, HudLayout::kHintH,
             kPanelBg);
  r.Text(HudLayout::kHintX + 2, HudLayout::kHintY + 2, "tap outside stick: setup", kLabelCol, 1);
}

//==============================================================================
void DrawCrashBanner(Renderer& r, const char* text, bool record) {
  if (!text) return;
  int len = (int)strlen(text);
  if (len > 31) len = 31;
  const int w = len * 6 + 16;
  const int x = (SCR_W - w) / 2;
  const int y = HudLayout::kCrashY, h = HudLayout::kCrashH;
  r.FillRect(x, y, w, h, kPanelBg);
  r.FillRect(x + 2, y + 2, w - 4, h - 4, kRowBg);
  r.Text((SCR_W - len * 6) / 2, y + 7, text, record ? kLiftCol : kSinkCol, 1);
}
