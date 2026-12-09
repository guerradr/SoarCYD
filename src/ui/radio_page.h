// The radio setup page: channel order, per-axis invert and centre trim, with
// live values so the pilot can see which channel moves when a stick is moved.
// Drawn as renderer overlays like the settings panel, so it composites with the
// 3D bands and never flickers.
#ifndef PICASIM_RADIO_PAGE_H
#define PICASIM_RADIO_PAGE_H

#include "../radio.h"
#include "../render/renderer.h"

class RadioPage {
 public:
  void Open() {
    open_ = true;
    sel_ = 0;
  }
  void Close() { open_ = false; }
  bool IsOpen() const { return open_; }
  int Selected() const { return sel_; }

  // A tap. Returns true when the page consumed it. *changed is set when a
  // setting was modified, so the caller can save.
  bool Touch(int x, int y, RadioSettings* r, const int mapped[4], bool* changed);

  void Draw(Renderer& r, const RadioSettings& s, const int mapped[4], bool live) const;

  // Button ids, exposed so the tests can hit them without magic numbers.
  enum Button { kChMinus = 0, kChPlus, kInv, kTrim, kBack, kButtonCount };
  static bool OnButton(int x, int y, int* which);

 private:
  bool open_ = false;
  int sel_ = 0;
};

#endif
