#include "start_screen.h"

#include <stdio.h>
#include <string.h>

#include "../config.h"
#include "../content.h"
#include "../score.h"
#include "../terrain.h"

namespace {
const uint16_t kPanelBg = RGB565(10, 14, 20);
const uint16_t kRowBg = RGB565(28, 38, 48);
const uint16_t kTitleCol = RGB565(120, 220, 140);
const uint16_t kLabelCol = RGB565(225, 232, 240);
const uint16_t kValueCol = RGB565(255, 214, 80);
const uint16_t kHintCol = RGB565(150, 160, 170);
const uint16_t kFlyBg = RGB565(30, 74, 48);

const int kPanelX = StartScreenLayout::kPanelX;
const int kPanelY = StartScreenLayout::kPanelY;
const int kPanelW = StartScreenLayout::kPanelW;
const int kPanelH = StartScreenLayout::kPanelH;
const int kBtnY = StartScreenLayout::kBtnY;
const int kBtnH = StartScreenLayout::kBtnH;
const int kBtnW = StartScreenLayout::kBtnW;
const int kBtnGap = StartScreenLayout::kBtnGap;
const int kBtnX0 = StartScreenLayout::kBtnX0;

void RightValue(Renderer& r, int y, const char* text, uint16_t colour) {
  const int right = kPanelX + kPanelW - 14;
  r.Text(right - (int)strlen(text) * 12, y, text, colour, 2);
}

int ButtonX(int i) { return kBtnX0 + i * (kBtnW + kBtnGap); }
}  // namespace

//==============================================================================
bool StartScreen::ButtonRect(int index, int* x, int* y, int* w, int* h) {
  if (index < 0 || index >= StartScreenLayout::kBtnCount) return false;
  if (x) *x = ButtonX(index);
  if (y) *y = kBtnY;
  if (w) *w = kBtnW;
  if (h) *h = kBtnH;
  return true;
}

int StartScreen::ButtonAt(int x, int y) {
  if (y < kBtnY || y >= kBtnY + kBtnH) return -1;
  for (int i = 0; i != StartScreenLayout::kBtnCount; ++i) {
    const int bx = ButtonX(i);
    if (x >= bx && x < bx + kBtnW) return i;
  }
  return -1;
}

//==============================================================================
int StartScreen::Press(int x, int y, bool* consumed) {
  if (consumed) *consumed = open_;
  if (!open_) return kStartNone;
  pressBtn_ = ButtonAt(x, y);
  pressX_ = x;
  pressY_ = y;
  dragged_ = false;
  return kStartNone;
}

int StartScreen::Move(int x, int y, bool* consumed) {
  if (consumed) *consumed = open_;
  if (!open_) return kStartNone;
  if (pressBtn_ < 0) return kStartNone;
  const int dx = x - pressX_, dy = y - pressY_;
  if (dx * dx + dy * dy >= StartScreenLayout::kTapSlop * StartScreenLayout::kTapSlop)
    dragged_ = true;
  return kStartNone;
}

int StartScreen::Release(int x, int y, bool* consumed) {
  if (consumed) *consumed = open_;
  if (!open_) return kStartNone;
  int action = kStartNone;
  if (pressBtn_ >= 0 && !dragged_ && ButtonAt(x, y) == pressBtn_) {
    if (pressBtn_ == 0)
      action = kStartFly;
    else if (pressBtn_ == 1)
      action = kStartSetup;
    else
      action = kStartRadio;
  }
  pressBtn_ = -1;
  dragged_ = false;
  return action;
}

int StartScreen::Touch(int x, int y, bool* consumed) {
  if (!open_) {
    if (consumed) *consumed = false;
    return kStartNone;
  }
  Press(x, y, consumed);
  return Release(x, y, consumed);
}

//==============================================================================
void StartScreen::Draw(Renderer& r, const Settings& s, float bestTime) const {
  if (!open_) return;

  r.FillRect(kPanelX, kPanelY, kPanelW, kPanelH, kPanelBg);
  r.FillRect(kPanelX + 6, kPanelY + 5, kPanelW - 12, 2, kRowBg);

  // Title and version.
  const char* title = "PICASIM";
  const int titleScale = 3;
  const int titleW = (int)strlen(title) * 6 * titleScale;
  r.Text((SCR_W - titleW) / 2, kPanelY + 12, title, kTitleCol, titleScale);
  char ver[24];
  snprintf(ver, sizeof ver, "v%s", PICASIM_VERSION);
  r.Text((SCR_W - (int)strlen(ver) * 6) / 2, kPanelY + 36, ver, kHintCol, 1);
  r.FillRect(kPanelX + 14, kPanelY + 48, kPanelW - 28, 1, kRowBg);

  // Plane and site summary in the same row style as the settings menu.
  const int rowX = kPanelX + 12, rowW = kPanelW - 24;
  const int rowY[2] = {kPanelY + 52, kPanelY + 72};
  r.FillRect(rowX, rowY[0], rowW, 18, kRowBg);
  r.Text(rowX + 6, rowY[0] + 2, "PLANE", kLabelCol, 2);
  char plane[32];
  snprintf(plane, sizeof plane, "<%s>", PlaneInfo(ClampToRange(s.plane, 0, PlaneCount() - 1)).name);
  RightValue(r, rowY[0] + 2, plane, kValueCol);

  r.FillRect(rowX, rowY[1], rowW, 18, kRowBg);
  r.Text(rowX + 6, rowY[1] + 2, "SITE", kLabelCol, 2);
  char site[32];
  snprintf(site, sizeof site, "<%s>",
           Terrain::StyleAt(ClampToRange(s.scenery, 0, Terrain::kStyleCount - 1)).name);
  RightValue(r, rowY[1] + 2, site, kValueCol);

  // Best flight time and buttons.
  char best[24], t[8];
  FormatDuration(t, sizeof t, bestTime > 0.0f ? bestTime : 0.0f);
  snprintf(best, sizeof best, "BEST %s", t);
  r.Text((SCR_W - (int)strlen(best) * 6) / 2, kPanelY + 98, best,
         bestTime > 0.0f ? kValueCol : kHintCol, 1);

  static const char* const kLabels[StartScreenLayout::kBtnCount] = {"FLY", "SETUP", "RADIO"};
  for (int i = 0; i != StartScreenLayout::kBtnCount; ++i) {
    const int bx = ButtonX(i);
    r.FillRect(bx, kBtnY, kBtnW, kBtnH, i == 0 ? kFlyBg : kRowBg);
    const int tw = (int)strlen(kLabels[i]) * 12;
    r.Text(bx + (kBtnW - tw) / 2, kBtnY + 10, kLabels[i], kLabelCol, 2);
  }
  const char* hint = "tap FLY to launch";
  r.Text((SCR_W - (int)strlen(hint) * 6) / 2, kPanelY + 184, hint, kHintCol, 1);
}
