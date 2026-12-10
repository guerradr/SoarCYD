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
const char* const kPipNames[2] = {"On", "Off"};


namespace {
const int kRowCount = 10;
const int kPanelX = 46, kPanelY = 12, kPanelW = 228, kPanelH = 222;
const int kRowX = 52, kRowY = MenuLayout::kRowY, kRowW = 216, kRowH = 18;
const int kRowStep = MenuLayout::kRowStep;
const int kTextScale = 2;  // char cell 12x14
const int kLabelX = 58, kValueRight = 262;

// The button lives bottom-right, clear of the touch stick (centre 86,168,
// radius 64, so it never reaches past x=150) and clear of the fps readout.
// It used to sit bottom-left, inside the stick's own circle, so pushing the
// stick down-left opened the menu and paused the flight - which read as a
// frozen game.
const int kBtnX = 212, kBtnW = 58, kBtnY = SCR_H - 16, kBtnH = 14;

const uint16_t kPanelBg = RGB565(10, 14, 20);
const uint16_t kRowBg = RGB565(28, 38, 48);
const uint16_t kTitleCol = RGB565(120, 220, 140);
const uint16_t kLabelCol = RGB565(225, 232, 240);
const uint16_t kValueCol = RGB565(255, 214, 80);
const uint16_t kHintCol = RGB565(150, 160, 170);

void ValueText(char* buf, size_t n, char lead, const char* value) {
  snprintf(buf, n, "%c%s", lead, value);
}

void RightText(Renderer& r, int y, const char* text, uint16_t colour) {
  r.Text(kValueRight - (int)strlen(text) * 6 * kTextScale, y, text, colour, kTextScale);
}
}  // namespace

//==============================================================================
bool Menu::OnButton(int x, int y) {
  return x >= kBtnX && x < kBtnX + kBtnW && y >= kBtnY && y < kBtnY + kBtnH;
}

//==============================================================================
int Menu::Touch(int x, int y, Settings* s, bool* consumed) {
  *consumed = false;
  if (OnButton(x, y)) {
    open_ = !open_;
    *consumed = true;
    return kMenuNone;
  }
  if (!open_) return kMenuNone;

  *consumed = true;
  if (x < kPanelX || x >= kPanelX + kPanelW || y < kPanelY || y >= kPanelY + kPanelH) {
    open_ = false;  // tap outside the panel dismisses it
    return kMenuNone;
  }
  if (y < kRowY) return kMenuNone;  // title strip

  const int row = (y - kRowY) / kRowStep;
  if (row < 0 || row >= kRowCount) return kMenuNone;

  int action = kMenuNone;
  switch (row) {
    case 0:
      s->plane = (s->plane + 1) % PlaneCount();
      action = kMenuPlane;
      break;
    case 1:
      s->view = (s->view + 1) % 2;
      action = kMenuView;
      break;
    case 2:
      s->pip = (s->pip + 1) % 2;
      action = kMenuPip;
      break;
    case 3:
      s->scenery = (s->scenery + 1) % Terrain::kStyleCount;
      action = kMenuScenery;
      break;
    case 4:
      s->wind = (s->wind + 1) % 5;
      action = kMenuWind;
      break;
    case 5:
      s->turbulence = (s->turbulence + 1) % 3;
      action = kMenuTurbulence;
      break;
    case 6:
      s->expo = (s->expo + 1) % 3;
      action = kMenuExpo;
      break;
    case 7:
      action = kMenuRadio;  // the page itself, not a setting
      break;
    case 8:
      *s = Settings();
      action = kMenuReset | kMenuPlane | kMenuScenery | kMenuWind | kMenuTurbulence |
               kMenuExpo | kMenuView | kMenuPip;
      break;
    case 9:
      open_ = false;
      break;
  }
  return action;
}

//==============================================================================
void Menu::Draw(Renderer& r, const Settings& s, float bestTime) const {
  // The always-visible button.
  const bool on = open_;
  r.FillRect(kBtnX, kBtnY + 1, kBtnW, kBtnH - 2, RGB565(20, 28, 36));
  r.Text(kBtnX + 4, kBtnY + 2, on ? "CLOSE" : "SETUP", on ? kValueCol : kLabelCol, 1);

  if (!open_) return;

  r.FillRect(kPanelX, kPanelY, kPanelW, kPanelH, kPanelBg);
  for (int i = 0; i != kRowCount; ++i)
    r.FillRect(kRowX, kRowY + i * kRowStep, kRowW, kRowH, kRowBg);

  r.Text(kLabelX, kPanelY + 4, "SETTINGS", kTitleCol, kTextScale);
  if (bestTime >= 0.0f) {
    char best[24];
    const int secs = (int)(bestTime + 0.5f);
    snprintf(best, sizeof best, "best %d:%02d", secs / 60, secs % 60);
    r.Text(kValueRight - (int)strlen(best) * 6, kPanelY + 10, best, kHintCol, 1);
  }

  static const char* const kLabels[kRowCount] = {
      "PLANE", "VIEW", "ATTITUDE", "SCENERY", "WIND",
      "TURB",  "EXPO", "RADIO",   "RESET",   "RESUME"};
  for (int i = 0; i != kRowCount; ++i)
    r.Text(kLabelX, kRowY + i * kRowStep + 3, kLabels[i], kLabelCol, kTextScale);

  char buf[32];
  ValueText(buf, sizeof buf, '<', PlaneInfo(s.plane).name);
  RightText(r, kRowY + 0 * kRowStep + 3, buf, kValueCol);

  // A photofield can only be flown from the pilot's eye, so the row says so
  // instead of cycling to a view that will not render.
  if (ViewLockedForScenery(s.scenery)) {
    snprintf(buf, sizeof buf, "%s (lock)", kViewNames[1]);
  } else {
    ValueText(buf, sizeof buf, '<', kViewNames[ClampToRange(s.view, 0, 1)]);
  }
  RightText(r, kRowY + 1 * kRowStep + 3, buf, kValueCol);

  ValueText(buf, sizeof buf, '<', kPipNames[ClampToRange(s.pip, 0, 1)]);
  RightText(r, kRowY + 2 * kRowStep + 3, buf, kValueCol);

  ValueText(buf, sizeof buf, '<', Terrain::StyleAt(s.scenery).name);
  RightText(r, kRowY + 3 * kRowStep + 3, buf, kValueCol);

  snprintf(buf, sizeof buf, "%.0f m/s", kWindSpeeds[s.wind]);
  RightText(r, kRowY + 4 * kRowStep + 3, buf, kValueCol);

  ValueText(buf, sizeof buf, '<', kTurbulenceNames[s.turbulence]);
  RightText(r, kRowY + 5 * kRowStep + 3, buf, kValueCol);

  ValueText(buf, sizeof buf, '<', kExpoNames[s.expo]);
  RightText(r, kRowY + 6 * kRowStep + 3, buf, kValueCol);

  RightText(r, kRowY + 7 * kRowStep + 3, "setup >", kHintCol);

  RightText(r, kRowY + 8 * kRowStep + 3, "defaults", kHintCol);
  RightText(r, kRowY + 9 * kRowStep + 3, "flying", kHintCol);
}
