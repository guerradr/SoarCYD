// The radio setup page: channel order, per-axis invert and centre trim, with
// live values so the pilot can see which channel moves when a stick is moved.
// Drawn as renderer overlays like the settings panel, so it composites with the
// 3D bands and never flickers.
//
// The bottom row binds a DSM satellite: BIND starts the wizard, the same button
// becomes STOP while it runs, and the protocol segment cycles 3 / 5 / 9 pulses.
// main.cpp owns the wizard; the page only draws its state and reports taps.
#ifndef PICASIM_RADIO_PAGE_H
#define PICASIM_RADIO_PAGE_H

#include "../host/dsm.h"
#include "../radio.h"
#include "../render/renderer.h"

class RadioPage {
 public:
  void Open() {
    open_ = true;
    sel_ = 0;
    bindRequest_ = false;
    bindCancel_ = false;
  }
  void Close() { open_ = false; }
  bool IsOpen() const { return open_; }
  int Selected() const { return sel_; }

  // The page points at the live wizard so BIND can become STOP and the status
  // line can show its state.  May be null.
  void SetBind(const dsm_bind* b) { bind_ = b; }
  bool TakeBindRequest() {
    const bool v = bindRequest_;
    bindRequest_ = false;
    return v;
  }
  bool TakeBindCancel() {
    const bool v = bindCancel_;
    bindCancel_ = false;
    return v;
  }
  int Protocol() const { return protocol_; }
  int BindPulses() const { return protocol_ == 0 ? 3 : protocol_ == 1 ? 5 : 9; }

  // A tap. Returns true when the page consumed it. *changed is set when a
  // setting was modified, so the caller can save.
  bool Touch(int x, int y, RadioSettings* r, const int mapped[4], bool* changed);

  void Draw(Renderer& r, const RadioSettings& s, const int mapped[4], bool live) const;

  // Button ids, exposed so the tests can hit them without magic numbers.
  enum Button { kChMinus = 0, kChPlus, kInv, kTrim, kBack, kButtonCount };
  static bool OnButton(int x, int y, int* which);

  // Bind row hit zones: the BIND/STOP button and the protocol segment.
  enum BindHit { kBindNone = 0, kBindStart, kBindProtocol };
  static bool OnBind(int x, int y, int* which);

  // Channel-order preset segment (cycles AETR/TAER/RETA/CUSTOM).
  static bool OnOrder(int x, int y);

  // Status text under the bind row.  Exposed so the test can assert it fits
  // the renderer's 31-character overlay limit (it clips silently otherwise).
  static void BindStatus(char* out, int n, const dsm_bind* b);

 private:
  bool open_ = false;
  int sel_ = 0;
  int protocol_ = 0;  // 0 = 3 pulses, 1 = 5, 2 = 9
  bool bindRequest_ = false;
  bool bindCancel_ = false;
  const dsm_bind* bind_ = nullptr;
};

#endif
