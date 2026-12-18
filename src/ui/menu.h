// Touch menu: plane, view, attitude window, HUD, magnifier, scenery, wind,
// turbulence, expo and radio setup in a scrollable list, with a fixed
// RESET/RESUME footer.
// The panel is drawn as renderer overlays, so it composites with the 3D image
// in the same bands and never flickers. There is no always-drawn SETUP button:
// a single tap outside the touch-stick circle (which is not a drag) opens it.
#ifndef PICASIM_MENU_H
#define PICASIM_MENU_H

#include <stdint.h>

#include "../render/renderer.h"

struct Settings {
  int plane = 0;
  int scenery = 0;
  int wind = 2;        // index into kWindSpeeds
  int turbulence = 1;  // index into kTurbulenceLevels
  int expo = 1;        // index into kExpoLevels
  int view = 0;        // 0 = chase, 1 = ground pilot eye
  int pip = 0;         // attitude window (0 = on), independent of the camera
  int hud = 0;         // HUD overlay (0 = on, 1 = off)
  int mag = 0;         // centre magnifier for a distant model (0 = on, 1 = off)
};

extern const float kWindSpeeds[5];
extern const float kTurbulenceLevels[3];
extern const float kExpoLevels[3];
extern const char* const kTurbulenceNames[3];
extern const char* const kExpoNames[3];
extern const char* const kViewNames[2];
extern const char* const kPipNames[2];
extern const char* const kHudNames[2];
extern const char* const kMagNames[2];

// Row and panel geometry, shared with the PC tests so a layout change cannot
// silently break the tap mapping.
namespace MenuLayout {
const int kPanelX = 46, kPanelY = 12, kPanelW = 228, kPanelH = 222;
const int kRowX = 52, kRowY = 32, kRowW = 216, kRowH = 18, kRowStep = 20;
const int kVisibleRows = 8;
const int kListRows = 10;  // PLANE .. RADIO (includes MAG)
const int kMaxScroll = kListRows - kVisibleRows;
const int kFooterX = 52, kFooterY = 202, kFooterW = 216, kFooterH = 20;
const int kFooterBtnW = 104;
const int kFooterGap = 8;
const int kStickCx = 86, kStickCy = 168, kStickR = 64, kStickGuard = 8;
const int kTapSlop = 8;
}  // namespace MenuLayout

enum MenuAction {
  kMenuNone = 0,
  kMenuPlane = 1 << 0,
  kMenuScenery = 1 << 1,
  kMenuWind = 1 << 2,
  kMenuTurbulence = 1 << 3,
  kMenuExpo = 1 << 4,
  kMenuReset = 1 << 5,
  kMenuView = 1 << 6,
  kMenuPip = 1 << 7,
  kMenuRadio = 1 << 8,  // open the radio setup page
  kMenuHud = 1 << 9,
  kMenuMag = 1 << 10,
};

class Menu {
 public:
  static const uint32_t kIdleMs = 30000;

  bool IsOpen() const { return open_; }
  void SetOpen(bool open) {
    open_ = open;
    if (open) scroll_ = 0;
    pendingRow_ = pendingButton_ = -1;
    dragged_ = false;
  }
  void Toggle() { SetOpen(!open_); }
  void Close() { SetOpen(false); }
  int Scroll() const { return scroll_; }
  void ScrollBy(int rows) {
    int next = scroll_ + rows;
    if (next < 0) next = 0;
    if (next > MenuLayout::kMaxScroll) next = MenuLayout::kMaxScroll;
    scroll_ = next;
  }

  // True within the touch-stick circle plus its fat-finger guard; taps there
  // belong to the stick and never open the menu.
  static bool InStickZone(int x, int y);
  // True when a press at (x0,y0) released at (x1,y1) is a setup tap: started
  // outside the stick zone and did not move beyond the tap slop.
  static bool TapOpensSetup(int x0, int y0, int x1, int y1);
  // Menu idle timeout helper (shared with the main loop and tests).
  static bool IdleExpired(uint32_t nowMs, uint32_t lastTouchMs) {
    return (uint32_t)(nowMs - lastTouchMs) > kIdleMs;
  }

  // Real touch sequence: Press on finger-down, Move while dragging, Release on
  // finger-up. Row/footer actions happen on Release only when the finger did
  // not drag; a drag scrolls whole rows. Returns a bitmask of actions.
  int Press(int x, int y, Settings* s, bool* consumed);
  int Move(int x, int y, bool* consumed);
  int Release(Settings* s, bool* consumed);

  // Compatibility single tap (Press + Release): used by the synthetic serial
  // tap and the PC tests. Only acts when the menu is already open.
  int Touch(int x, int y, Settings* s, bool* consumed);

  void Draw(Renderer& r, const Settings& s, float bestTime = -1.0f) const;

 private:
  int ActivateRow(int row, Settings* s);
  bool open_ = false;
  int scroll_ = 0;
  int pressX_ = 0, pressY_ = 0, startScroll_ = 0;
  int pendingRow_ = -1;
  int pendingButton_ = -1;  // 0 = RESET, 1 = RESUME
  bool dragged_ = false;
};

#endif
