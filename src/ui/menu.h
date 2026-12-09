// Touch menu: plane, scenery, wind, turbulence and expo, plus a reset. The
// panel is drawn as renderer overlays, so it composites with the 3D image in
// the same bands and never flickers.
#ifndef PICASIM_MENU_H
#define PICASIM_MENU_H

#include "../render/renderer.h"

struct Settings {
  int plane = 0;
  int scenery = 0;
  int wind = 2;        // index into kWindSpeeds
  int turbulence = 1;  // index into kTurbulenceLevels
  int expo = 1;        // index into kExpoLevels
  int view = 0;        // 0 = chase, 1 = ground pilot eye
  int pip = 0;         // attitude window (0 = on), independent of the camera
  // 0 = the transmitter sends "up" as a rising channel, 1 = it is reversed.
  // Default 1 because this radio's elevator channel reads the other way round,
  // which is what made the elevator feel inverted after v0.23.
  int txElev = 1;
};

extern const float kWindSpeeds[5];
extern const float kTurbulenceLevels[3];
extern const float kExpoLevels[3];
extern const char* const kTurbulenceNames[3];
extern const char* const kExpoNames[3];
extern const char* const kViewNames[2];
extern const char* const kPipNames[2];
extern const char* const kTxElevNames[2];

// Row geometry, shared with the PC tests so a layout change cannot silently
// break the tap mapping.
namespace MenuLayout {
const int kRowY = 30;
const int kRowStep = 20;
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
  kMenuTxElev = 1 << 8,
};

class Menu {
 public:
  bool IsOpen() const { return open_; }
  void SetOpen(bool open) { open_ = open; }
  void Toggle() { open_ = !open_; }
  void Close() { open_ = false; }

  // True when (x, y) is on the MENU/CLOSE button.
  static bool OnButton(int x, int y);

  // A new touch at screen (x, y). Returns a bitmask of what changed and sets
  // *consumed when the menu system used the tap (so it must not reach the
  // virtual stick or the relaunch).
  int Touch(int x, int y, Settings* s, bool* consumed);

  void Draw(Renderer& r, const Settings& s, float bestTime = -1.0f) const;

 private:
  bool open_ = false;
};

#endif
