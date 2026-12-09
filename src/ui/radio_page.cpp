#include "radio_page.h"

#include <stdio.h>
#include <string.h>

namespace {
// Full-screen panel: this page is a mode of its own, unlike the settings drawer.
const int kPanelX = 6, kPanelY = 6, kPanelW = 308, kPanelH = 228;
const int kTitleX = 14, kTitleY = 12;

// Row layout, left to right: label, channel, INV, live bar, value. The bar used
// to run under the value text, which is why the numbers looked misplaced.
const int kRowX = 12, kRowY = 34, kRowW = 296, kRowH = 24, kRowStep = 27;
const int kRowCount = 4;
const int kAxisX = 18, kChX = 62, kInvX = 104, kBarX = 182, kBarHalf = 34, kValueRight = 304;

const int kBtnY = 190, kBtnH = 34;
const int kBtnW = 56, kBtnStep = 59, kBtnX0 = 12;

const uint16_t kPanelBg = RGB565(10, 14, 20);
const uint16_t kRowBg = RGB565(28, 38, 48);
const uint16_t kRowSel = RGB565(40, 70, 110);
const uint16_t kTitleCol = RGB565(120, 220, 140);
const uint16_t kLabelCol = RGB565(225, 232, 240);
const uint16_t kValueCol = RGB565(255, 214, 80);
const uint16_t kHintCol = RGB565(150, 160, 170);
const uint16_t kBtnBg = RGB565(24, 34, 44);
const uint16_t kInvCol = RGB565(255, 150, 40);
const uint16_t kBarLift = RGB565(80, 230, 120);
const uint16_t kBarSink = RGB565(255, 150, 40);

const char* const kAxisNames[4] = {"AIL", "ELE", "RUD", "THR"};
const char* const kButtonText[RadioPage::kButtonCount] = {"CH-", "CH+", "INV", "TRIM", "BACK"};
}  // namespace

//==============================================================================
bool RadioPage::OnButton(int x, int y, int* which) {
  if (y < kBtnY || y >= kBtnY + kBtnH) return false;
  for (int i = 0; i != kButtonCount; ++i) {
    const int bx = kBtnX0 + i * kBtnStep;
    if (x >= bx && x < bx + kBtnW) {
      if (which) *which = i;
      return true;
    }
  }
  return false;
}

//==============================================================================
bool RadioPage::Touch(int x, int y, RadioSettings* r, const int mapped[4], bool* changed) {
  *changed = false;
  if (!open_) return false;
  if (x < kPanelX || x >= kPanelX + kPanelW || y < kPanelY || y >= kPanelY + kPanelH) {
    open_ = false;  // tap outside closes
    return true;
  }

  int button = -1;
  if (OnButton(x, y, &button)) {
    switch (button) {
      case kChMinus:
        r->ch[sel_] = (uint8_t)((r->ch[sel_] + 3) & 3);
        *changed = true;
        break;
      case kChPlus:
        r->ch[sel_] = (uint8_t)((r->ch[sel_] + 1) & 3);
        *changed = true;
        break;
      case kInv:
        r->inv[sel_] ^= 1;
        *changed = true;
        break;
      case kTrim:
        // Capture the current sticks as centre, for all three stick axes.
        RadioCaptureTrim(*r, mapped);
        *changed = true;
        break;
      case kBack:
      default:
        open_ = false;
        break;
    }
    return true;
  }

  if (y >= kRowY) {
    const int row = (y - kRowY) / kRowStep;
    if (row >= 0 && row < kRowCount) {
      sel_ = row;
      return true;
    }
  }
  return true;
}

//==============================================================================
void RadioPage::Draw(Renderer& r, const RadioSettings& s, const int mapped[4],
                     bool live) const {
  if (!open_) return;

  r.FillRect(kPanelX, kPanelY, kPanelW, kPanelH, kPanelBg);
  r.Text(kTitleX, kTitleY, "RADIO SETUP", kTitleCol, 2);
  r.Text(kTitleX + 168, kTitleY + 4, live ? "live" : "no frames", live ? kTitleCol : kHintCol, 1);

  for (int i = 0; i != kRowCount; ++i) {
    const int y = kRowY + i * kRowStep;
    r.FillRect(kRowX, y, kRowW, kRowH, i == sel_ ? kRowSel : kRowBg);
    r.Text(kAxisX, y + 5, kAxisNames[i], kLabelCol, 2);

    char buf[32];
    snprintf(buf, sizeof buf, "CH%u", (unsigned)(s.ch[i] + 1));
    r.Text(kChX, y + 5, buf, kValueCol, 2);

    if (s.inv[i]) r.Text(kInvX, y + 5, "INV", kInvCol, 2);

    // Live position: a bar from the centre, clear of the value text.
    const int v = RadioAxis(s, i, mapped);
    r.FillRect(kBarX, y + 10, 2, 5, kHintCol);
    const int len = v * kBarHalf / 1024;
    if (len > 0)
      r.FillRect(kBarX, y + 11, len, 3, kBarLift);
    else if (len < 0)
      r.FillRect(kBarX + len, y + 11, -len, 3, kBarSink);

    snprintf(buf, sizeof buf, "%+5d", v);
    r.Text(kValueRight - (int)strlen(buf) * 6 * 2, y + 5, buf, kLabelCol, 2);
  }

  for (int i = 0; i != kButtonCount; ++i) {
    const int bx = kBtnX0 + i * kBtnStep;
    r.FillRect(bx, kBtnY, kBtnW, kBtnH, kBtnBg);
    const int w = (int)strlen(kButtonText[i]) * 6 * 2;
    r.Text(bx + (kBtnW - w) / 2, kBtnY + 10, kButtonText[i], kLabelCol, 2);
  }

  char hint[64];
  snprintf(hint, sizeof hint, "tap a row, then a button   trim AIL %d ELE %d RUD %d",
           (int)s.trim[0], (int)s.trim[1], (int)s.trim[2]);
  r.Text(kRowX, kBtnY - 18, hint, kHintCol, 1);
}
