#include "menu.h"

#include <stdio.h>
#include <string.h>

#include "../content.h"
#include "../terrain.h"

const float kWindSpeeds[5] = {0.0f, 3.0f, 6.0f, 9.0f, 12.0f};
const float kTurbulenceLevels[3] = {0.0f, 0.3f, 0.7f};
const float kExpoLevels[3] = {0.0f, 0.35f, 0.6f};
const char* const kTurbulenceNames[3] = {"Off", "Low", "High"};
const char* const kExpoNames[3] = {"0 %", "35 %", "60 %"};
const char* const kViewNames[2] = {"Chase", "Pilot"};
const char* const kLensNames[4] = {"Off", "PIP", "MAG", "Auto"};
const char* const kHudNames[2] = {"On", "Off"};
const char* const kAaNames[2] = {"Off", "On"};

namespace {
const int kTextScale = 2;  // char cell 12x14
const int kLabelX = 58, kValueRight = 262;

const int kPanelX = MenuLayout::kPanelX, kPanelY = MenuLayout::kPanelY;
const int kPanelW = MenuLayout::kPanelW, kPanelH = MenuLayout::kPanelH;
const int kRowX = MenuLayout::kRowX, kRowY = MenuLayout::kRowY;
const int kRowW = MenuLayout::kRowW, kRowH = MenuLayout::kRowH;
const int kRowStep = MenuLayout::kRowStep;
const int kVisibleRows = MenuLayout::kVisibleRows;
const int kListRows = MenuLayout::kListRows;
const int kFooterX = MenuLayout::kFooterX, kFooterY = MenuLayout::kFooterY;
const int kFooterW = MenuLayout::kFooterW, kFooterH = MenuLayout::kFooterH;
const int kFooterBtnW = MenuLayout::kFooterBtnW, kFooterGap = MenuLayout::kFooterGap;

const uint16_t kPanelBg = RGB565(10, 14, 20);
const uint16_t kRowBg = RGB565(28, 38, 48);
const uint16_t kTitleCol = RGB565(120, 220, 140);
const uint16_t kLabelCol = RGB565(225, 232, 240);
const uint16_t kValueCol = RGB565(255, 214, 80);
const uint16_t kHintCol = RGB565(150, 160, 170);
const uint16_t kScrollTrack = RGB565(34, 44, 56);

void ValueText(char* buf, size_t n, char lead, const char* value) {
  snprintf(buf, n, "%c%s", lead, value);
}

void RightText(Renderer& r, int y, const char* text, uint16_t colour) {
  r.Text(kValueRight - (int)strlen(text) * 6 * kTextScale, y, text, colour, kTextScale);
}
}  // namespace

//==============================================================================
bool Menu::InStickZone(int x, int y) {
  const int dx = x - MenuLayout::kStickCx;
  const int dy = y - MenuLayout::kStickCy;
  const int r = MenuLayout::kStickR + MenuLayout::kStickGuard;
  return dx * dx + dy * dy <= r * r;
}

bool Menu::TapOpensSetup(int x0, int y0, int x1, int y1) {
  if (InStickZone(x0, y0)) return false;
  const int dx = x1 - x0, dy = y1 - y0;
  return dx * dx + dy * dy <= MenuLayout::kTapSlop * MenuLayout::kTapSlop;
}

//==============================================================================
int Menu::ActivateRow(int row, Settings* s) {
  switch (row) {
    case 0:
      s->plane = (s->plane + 1) % PlaneCount();
      return kMenuPlane;
    case 1:
      s->view = (s->view + 1) % 2;
      return kMenuView;
    case 2:
      s->lens = (s->lens + 1) % (kLensAuto + 1);
      return kMenuLens;
    case 3:
      s->hud = (s->hud + 1) % 2;
      return kMenuHud;
    case 4:
      s->aa = (s->aa + 1) % 2;
      return kMenuAa;
    case 5:
      s->scenery = (s->scenery + 1) % Terrain::kStyleCount;
      return kMenuScenery;
    case 6:
      s->wind = (s->wind + 1) % 5;
      return kMenuWind;
    case 7:
      s->turbulence = (s->turbulence + 1) % 3;
      return kMenuTurbulence;
    case 8:
      s->expo = (s->expo + 1) % 3;
      return kMenuExpo;
    case 9:
      return kMenuRadio;  // the page itself, not a setting
    default:
      return kMenuNone;
  }
}

//==============================================================================
int Menu::Press(int x, int y, Settings* s, bool* consumed) {
  if (consumed) *consumed = false;
  if (!open_) return kMenuNone;
  if (consumed) *consumed = true;
  pendingRow_ = pendingButton_ = -1;
  dragged_ = false;
  pressX_ = x;
  pressY_ = y;
  startScroll_ = scroll_;
  (void)s;

  if (x < kPanelX || x >= kPanelX + kPanelW || y < kPanelY || y >= kPanelY + kPanelH) {
    open_ = false;  // tap outside the panel dismisses it
    return kMenuNone;
  }
  // Fixed footer buttons: RESET and RESUME.
  if (y >= kFooterY && y < kFooterY + kFooterH) {
    const int b0x = kFooterX;
    const int b1x = kFooterX + kFooterBtnW + kFooterGap;
    if (x >= b0x && x < b0x + kFooterBtnW)
      pendingButton_ = 0;
    else if (x >= b1x && x < b1x + kFooterBtnW)
      pendingButton_ = 1;
    return kMenuNone;
  }
  if (y < kRowY) return kMenuNone;  // title strip
  const int rel = y - kRowY;
  const int slot = rel / kRowStep;
  if (slot < 0 || slot >= kVisibleRows || (rel % kRowStep) >= kRowH) return kMenuNone;
  const int row = scroll_ + slot;
  if (row >= 0 && row < kListRows) pendingRow_ = row;
  return kMenuNone;
}

//==============================================================================
int Menu::Move(int x, int y, bool* consumed) {
  if (consumed) *consumed = false;
  if (!open_) return kMenuNone;
  if (consumed) *consumed = true;
  if (pendingRow_ < 0 && pendingButton_ < 0 && !dragged_) return kMenuNone;
  if (!dragged_) {
    const int dx = x - pressX_, dy = y - pressY_;
    if (dx * dx + dy * dy >= MenuLayout::kTapSlop * MenuLayout::kTapSlop) dragged_ = true;
  }
  if (!dragged_) return kMenuNone;
  // A drag cancels the row/footer tap and scrolls whole rows by vertical travel.
  pendingRow_ = pendingButton_ = -1;
  const int dy = pressY_ - y;  // upward drag (dy > 0) shows later rows
  int deltaRows = 0;
  if (dy >= kRowStep / 2)
    deltaRows = (dy + kRowStep / 2) / kRowStep;
  else if (dy <= -kRowStep / 2)
    deltaRows = (dy - kRowStep / 2) / kRowStep;
  int next = startScroll_ + deltaRows;
  if (next < 0) next = 0;
  if (next > MenuLayout::kMaxScroll) next = MenuLayout::kMaxScroll;
  scroll_ = next;
  return kMenuNone;
}

//==============================================================================
int Menu::Release(Settings* s, bool* consumed) {
  if (consumed) *consumed = false;
  if (!open_) return kMenuNone;
  if (consumed) *consumed = true;
  int action = kMenuNone;
  if (!dragged_) {
    if (pendingButton_ == 0) {
      *s = Settings();
      action = kMenuReset | kMenuPlane | kMenuScenery | kMenuWind | kMenuTurbulence |
               kMenuExpo | kMenuView | kMenuLens | kMenuHud | kMenuAa;
    } else if (pendingButton_ == 1) {
      open_ = false;
    } else if (pendingRow_ >= 0) {
      action = ActivateRow(pendingRow_, s);
    }
  }
  pendingRow_ = pendingButton_ = -1;
  dragged_ = false;
  return action;
}

//==============================================================================
int Menu::Touch(int x, int y, Settings* s, bool* consumed) {
  if (!open_) {
    if (consumed) *consumed = false;
    return kMenuNone;
  }
  Press(x, y, s, consumed);
  return Release(s, consumed);
}

//==============================================================================
void Menu::Draw(Renderer& r, const Settings& s, float bestTime) const {
  if (!open_) return;

  r.FillRect(kPanelX, kPanelY, kPanelW, kPanelH, kPanelBg);
  r.Text(kLabelX, kPanelY + 4, "SETTINGS", kTitleCol, kTextScale);
  if (bestTime >= 0.0f) {
    char best[24];
    const int secs = (int)(bestTime + 0.5f);
    snprintf(best, sizeof best, "best %d:%02d", secs / 60, secs % 60);
    r.Text(kValueRight - (int)strlen(best) * 6, kPanelY + 10, best, kHintCol, 1);
  }

  static const char* const kLabels[kListRows] = {
      "PLANE", "VIEW", "LENS", "HUD", "AA", "SCENERY", "WIND", "TURB", "EXPO", "RADIO"};
  for (int slot = 0; slot != kVisibleRows; ++slot) {
    const int row = scroll_ + slot;
    if (row < 0 || row >= kListRows) break;
    const int y = kRowY + slot * kRowStep;
    r.FillRect(kRowX, y, kRowW, kRowH, kRowBg);
    r.Text(kLabelX, y + 3, kLabels[row], kLabelCol, kTextScale);

    char buf[32];
    switch (row) {
      case 0:
        ValueText(buf, sizeof buf, '<', PlaneInfo(s.plane).name);
        RightText(r, y + 3, buf, kValueCol);
        break;
      case 1:
        // A photofield can only be flown from the pilot's eye, so the row says
        // so instead of cycling to a view that will not render.
        if (ViewLockedForScenery(s.scenery))
          snprintf(buf, sizeof buf, "%s (lock)", kViewNames[1]);
        else
          ValueText(buf, sizeof buf, '<', kViewNames[ClampToRange(s.view, 0, 1)]);
        RightText(r, y + 3, buf, kValueCol);
        break;
      case 2:
        ValueText(buf, sizeof buf, '<', kLensNames[ClampToRange(s.lens, 0, kLensAuto)]);
        RightText(r, y + 3, buf, kValueCol);
        break;
      case 3:
        ValueText(buf, sizeof buf, '<', kHudNames[ClampToRange(s.hud, 0, 1)]);
        RightText(r, y + 3, buf, kValueCol);
        break;
      case 4:
        ValueText(buf, sizeof buf, '<', kAaNames[ClampToRange(s.aa, 0, 1)]);
        RightText(r, y + 3, buf, kValueCol);
        break;
      case 5:
        ValueText(buf, sizeof buf, '<', Terrain::StyleAt(s.scenery).name);
        RightText(r, y + 3, buf, kValueCol);
        break;
      case 6:
        snprintf(buf, sizeof buf, "%.0f m/s", kWindSpeeds[s.wind]);
        RightText(r, y + 3, buf, kValueCol);
        break;
      case 7:
        ValueText(buf, sizeof buf, '<', kTurbulenceNames[s.turbulence]);
        RightText(r, y + 3, buf, kValueCol);
        break;
      case 8:
        ValueText(buf, sizeof buf, '<', kExpoNames[s.expo]);
        RightText(r, y + 3, buf, kValueCol);
        break;
      case 9:
        RightText(r, y + 3, "setup >", kHintCol);
        break;
      default:
        break;
    }
  }

  // Thin scrollbar on the right of the list: track plus a proportional thumb.
  {
    const int trackX = kRowX + kRowW + 2;
    const int trackY = kRowY, trackH = kVisibleRows * kRowStep - 2;
    r.FillRect(trackX, trackY, 3, trackH, kScrollTrack);
    if (MenuLayout::kMaxScroll > 0) {
      const int thumbH = (trackH * kVisibleRows) / kListRows;
      const int span = trackH - thumbH;
      const int thumbY = trackY + (span * scroll_) / MenuLayout::kMaxScroll;
      r.FillRect(trackX, thumbY, 3, thumbH, kTitleCol);
    }
  }

  // Fixed footer: RESET and RESUME are always visible and hit-testable.
  const int bx[2] = {kFooterX, kFooterX + kFooterBtnW + kFooterGap};
  const char* const labels[2] = {"RESET", "RESUME"};
  for (int i = 0; i != 2; ++i) {
    r.FillRect(bx[i], kFooterY, kFooterBtnW, kFooterH, kRowBg);
    const int w = (int)strlen(labels[i]) * 6 * kTextScale;
    r.Text(bx[i] + (kFooterBtnW - w) / 2, kFooterY + 3, labels[i], kLabelCol, kTextScale);
  }
}
