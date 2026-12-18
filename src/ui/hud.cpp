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

  // Flight HUD is fully transparent: outlined text directly over the scene
  // (no opaque or alpha-blended backing cards). The small climb bar keeps a
  // compact dark track/border only.
  if (flags & (kHudSpeed | kHudAgl | kHudVario | kHudBar)) {
    if (flags & kHudSpeed) {
      r.TextOutlined(kLeftX + 5, kCardY + 3, "SPD", kLabelCol, kPanelBg, 1);
      snprintf(buf, sizeof buf, "%.1f m/s", d.speed);
      r.TextOutlined(kLeftX + kLeftW - 4 - (int)strlen(buf) * 6, kCardY + 3, buf, kValueCol,
                     kPanelBg, 1);
    }
    if (flags & kHudAgl) {
      r.TextOutlined(kLeftX + 5, kCardY + 14, "AGL", kLabelCol, kPanelBg, 1);
      snprintf(buf, sizeof buf, "%.0f m", d.agl);
      r.TextOutlined(kLeftX + kLeftW - 4 - (int)strlen(buf) * 6, kCardY + 14, buf, kValueCol,
                     kPanelBg, 1);
    }
    if (flags & (kHudVario | kHudBar)) {
      if (flags & kHudVario) {
        r.TextOutlined(kLeftX + 5, kCardY + 26, "CLB", kLabelCol, kPanelBg, 1);
        snprintf(buf, sizeof buf, "%+.1f", d.vario);
        r.TextOutlined(kLeftX + 27, kCardY + 26, buf, d.vario >= 0.0f ? kLiftCol : kSinkCol,
                       kPanelBg, 1);
      }
      if (flags & kHudBar) {
        const int bx = kLeftX + 55, bw = kLeftW - 59, by = kCardY + 29, bh = 5;
        r.FillRect(bx - 1, by - 1, bw + 2, bh + 2, kPanelBg);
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

  if (flags & (kHudTimer | kHudBest | kHudVane | kHudCoreSink)) {
    char t[8], b[8];
    if (flags & kHudTimer) {
      r.TextOutlined(kMidTextX, kCardY + 3, "TIME", kLabelCol, kPanelBg, 1);
      FormatDuration(t, sizeof t, d.timeSec);
      const uint16_t tc = d.beatsBest ? kLiftCol : kValueCol;
      r.TextOutlined(kMidTextRight - (int)strlen(t) * 6, kCardY + 3, t, tc, kPanelBg, 1);
    }
    if (flags & kHudBest) {
      r.TextOutlined(kMidTextX, kCardY + 14, "BEST", kLabelCol, kPanelBg, 1);
      FormatDuration(b, sizeof b, d.bestSec);
      r.TextOutlined(kMidTextRight - (int)strlen(b) * 6, kCardY + 14, b, kValueCol, kPanelBg, 1);
    }
    if (flags & kHudCoreSink) {
      const bool core = d.lift > 0.0f;
      r.TextOutlined(kMidTextX, kCardY + 26, core ? "CORE" : "SINK", core ? kLiftCol : kSinkCol,
                     kPanelBg, 1);
    }
    if (flags & kHudVane) {
      const int cx = kMidX + 88, cy = kCardY + 15, radius = 11;
      // Dark backing ring/needle keeps the vane readable over bright sky.
      r.Ring(cx, cy, radius + 1, kPanelBg);
      r.Ring(cx, cy, radius, kLabelCol);
      float sx, sy;
      if (!WindVaneDir(d.wind, d.camForward, &sx, &sy)) {
        r.TextOutlined(cx - 12, kCardY + 29, "calm", kLabelCol, kPanelBg, 1);
      } else {
        const int rr = radius - 3;
        const int tx = cx + (int)(sx * rr), ty = cy + (int)(sy * rr);
        r.Line(cx - (int)(sx * rr), cy - (int)(sy * rr), tx, ty, kPanelBg, 4);
        r.Line(cx - (int)(sx * rr), cy - (int)(sy * rr), tx, ty, kValueCol, 2);
        const float c = cosf(0.6f), s = sinf(0.6f);
        for (int k = -1; k <= 1; k += 2) {
          const float bx = -sx * c - (-sy) * s * k;
          const float by = -sx * s * k + (-sy) * c;
          const int ex = tx + (int)(bx * 5.0f), ey = ty + (int)(by * 5.0f);
          r.Line(tx, ty, ex, ey, kPanelBg, 4);
          r.Line(tx, ty, ex, ey, kValueCol, 2);
        }
        const float speed = sqrtf(d.wind.x * d.wind.x + d.wind.y * d.wind.y);
        snprintf(buf, sizeof buf, "%.0f m/s", speed);
        r.TextOutlined(cx - (int)strlen(buf) * 3, kCardY + 29, buf, kLabelCol, kPanelBg, 1);
      }
    }
  }

  // Input source label in the lower-left corner, clear of the touch stick
  // ring and the top-right attitude window.
  if (flags & kHudInput) {
    const char* name = d.inputName ? d.inputName : "touch";
    const int len = (int)strlen(name);
    r.TextOutlined(HudLayout::kInputX, HudLayout::kInputY + 1, name,
                   d.rcValid ? kLiftCol : kValueCol, kPanelBg, 1);
  }

  // FPS readout, dev builds only, bottom-right clear of the touch stick.
  if (flags & kHudFps) {
    snprintf(buf, sizeof buf, "%.0f fps", d.fps);
    r.TextOutlined(SCR_W - 3 - (int)strlen(buf) * 6, HudLayout::kFpsY + 2, buf, kHintCol,
                   kPanelBg, 1);
  }
}

//==============================================================================
void DrawBootHint(Renderer& r) {
  r.TextOutlined(HudLayout::kHintX, HudLayout::kHintY + 2, "tap outside stick: setup", kLabelCol,
                 kPanelBg, 1);
}

//==============================================================================
void DrawCrashBanner(Renderer& r, const char* text, bool record) {
  if (!text) return;
  int len = (int)strlen(text);
  if (len > 31) len = 31;
  const int w = len * 6 + 16;
  const int x = (SCR_W - w) / 2;
  const int y = HudLayout::kCrashY, h = HudLayout::kCrashH;
  r.FillRectAlpha(x, y, w, h, kPanelBg, kPanelAlpha);
  r.FillRectAlpha(x + 2, y + 2, w - 4, h - 4, kRowBg, kRowAlpha);
  r.Text((SCR_W - len * 6) / 2, y + 7, text, record ? kLiftCol : kSinkCol, 1);
}
