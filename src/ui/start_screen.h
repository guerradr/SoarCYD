// Start screen: SOARCYD title, version, plane/site summary and FLY / SETUP /
// RADIO buttons in the same navy/slate palette as the settings menu. It pauses
// the flight and is redrawn only on input (main caches the rendered frame).
#ifndef PICASIM_START_SCREEN_H
#define PICASIM_START_SCREEN_H

#include <stdint.h>

#include "../render/renderer.h"
#include "menu.h"

namespace StartScreenLayout {
const int kPanelX = 44, kPanelY = 20, kPanelW = 232, kPanelH = 200;
const int kBtnY = 162, kBtnH = 34, kBtnW = 68, kBtnGap = 6;
const int kBtnX0 = 52;
const int kBtnCount = 3;
const int kTapSlop = 8;
}  // namespace StartScreenLayout

enum StartAction {
  kStartNone = 0,
  kStartFly = 1,
  kStartSetup = 2,
  kStartRadio = 3,
};

class StartScreen {
 public:
  bool IsOpen() const { return open_; }
  void Open() {
    open_ = true;
    pressBtn_ = -1;
    dragged_ = false;
  }
  void Close() {
    open_ = false;
    pressBtn_ = -1;
    dragged_ = false;
  }

  // Button geometry shared with the tests. index 0 = FLY, 1 = SETUP, 2 = RADIO.
  static bool ButtonRect(int index, int* x, int* y, int* w, int* h);
  static int ButtonAt(int x, int y);

  // Real touch sequence: press records the button, a drag cancels it, release
  // on the same button returns its action. Every touch is consumed while the
  // start screen is open.
  int Press(int x, int y, bool* consumed);
  int Move(int x, int y, bool* consumed);
  int Release(int x, int y, bool* consumed);
  // Compatibility single tap (synthetic serial tap and tests).
  int Touch(int x, int y, bool* consumed);

  void Draw(Renderer& r, const Settings& s, float bestTime) const;

 private:
  bool open_ = false;
  int pressBtn_ = -1;
  int pressX_ = 0, pressY_ = 0;
  bool dragged_ = false;
};

#endif
