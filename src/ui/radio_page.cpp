#include "radio_page.h"

#include <stdio.h>
#include <string.h>

namespace {
// Full-screen panel: this page is a mode of its own, unlike the settings drawer.
const int kPanelX = 6, kPanelY = 6, kPanelW = 308, kPanelH = 228;
const int kTitleX = 14, kTitleY = 8;

// Channel-order preset segment, between the title and the four axis rows.
const int kOrderX = 86, kOrderY = 25, kOrderW = 222, kOrderH = 19;

// Row layout, left to right: label, physical channel, INV, live bar, value. The
// bar used to run under the value text, which is why the numbers looked misplaced.
const int kRowX = 12, kRowY = 46, kRowW = 296, kRowH = 21, kRowStep = 24;
const int kRowCount = 4;
const int kAxisX = 18, kChX = 62, kInvX = 104, kBarX = 182, kBarHalf = 34, kValueRight = 304;

const int kBtnY = 190, kBtnH = 34;
const int kBtnW = 56, kBtnStep = 59, kBtnX0 = 12;

// Bind row: the button (BIND while idle, STOP while running) and the protocol
// segment.  The status line sits where the old hint was, just above the
// buttons.
const int kBindY = 142, kBindH = 24;
const int kBindBtnX = 12, kBindBtnW = 66;
const int kProtoX = 82, kProtoW = 132;
const int kStatusY = 170;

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

bool RadioPage::OnBind(int x, int y, int* which) {
  if (y < kBindY || y >= kBindY + kBindH) return false;
  if (x >= kBindBtnX && x < kBindBtnX + kBindBtnW) {
    if (which) *which = kBindStart;
    return true;
  }
  if (x >= kProtoX && x < kProtoX + kProtoW) {
    if (which) *which = kBindProtocol;
    return true;
  }
  return false;
}

bool RadioPage::OnOrder(int x, int y) {
  return x >= kOrderX && x < kOrderX + kOrderW && y >= kOrderY && y < kOrderY + kOrderH;
}

//==============================================================================
bool RadioPage::Touch(int x, int y, RadioSettings* r, const int mapped[4], bool* changed) {
  *changed = false;
  if (!open_) return false;
  const bool binding = bind_ != nullptr && DsmBindActive(bind_);
  if (x < kPanelX || x >= kPanelX + kPanelW || y < kPanelY || y >= kPanelY + kPanelH) {
    // A running bind must not die because of a stray tap: STOP or BACK.
    if (!binding) open_ = false;
    return true;
  }

  if (OnOrder(x, y)) {
    RadioSetOrder(*r, (uint8_t)((r->order + 1) % kRadioOrderCount));
    *changed = true;
    return true;
  }

  int bindHit = -1;
  if (OnBind(x, y, &bindHit)) {
    if (bindHit == kBindStart) {
      if (binding)
        bindCancel_ = true;
      else
        bindRequest_ = true;
    } else if (bindHit == kBindProtocol && !binding) {
      protocol_ = (protocol_ + 1) % 3;
    }
    return true;
  }

  int button = -1;
  if (OnButton(x, y, &button)) {
    switch (button) {
      case kChMinus:
        RadioEditChannel(*r, sel_, (uint8_t)((r->ch[sel_] + 3) & 3));
        *changed = true;
        break;
      case kChPlus:
        RadioEditChannel(*r, sel_, (uint8_t)((r->ch[sel_] + 1) & 3));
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
        if (!binding) open_ = false;
        break;
    }
    return true;
  }

  if (y >= kRowY) {
    const int rel = y - kRowY;
    const int row = rel / kRowStep;
    if (row >= 0 && row < kRowCount && (rel % kRowStep) < kRowH) {
      sel_ = row;
      return true;
    }
  }
  return true;
}

//==============================================================================
void RadioPage::BindStatus(char* out, int n, const dsm_bind* b) {
  if (n <= 0) return;
  if (!b) {
    snprintf(out, (size_t)n, "BIND a DSM2/DSMX satellite");
    return;
  }
  switch (b->state) {
    case DSM_BIND_WAIT_UNPLUG:
      snprintf(out, (size_t)n, "unplug the satellite now");
      break;
    case DSM_BIND_WAIT_REPLUG:
      snprintf(out, (size_t)n, "now plug it back in");
      break;
    case DSM_BIND_SETTLE:
      snprintf(out, (size_t)n, "sending %d pulses...", b->pulses);
      break;
    case DSM_BIND_LISTEN:
      snprintf(out, (size_t)n, "listening - TX in bind mode");
      break;
    case DSM_BIND_DONE:
      snprintf(out, (size_t)n, "BOUND: %u frames", (unsigned)b->frames_end);
      break;
    case DSM_BIND_FAILED:
      snprintf(out, (size_t)n, "no frames - tap BIND to retry");
      break;
    case DSM_BIND_CANCELLED:
      snprintf(out, (size_t)n, "cancelled - tap BIND to retry");
      break;
    default:
      snprintf(out, (size_t)n, "BIND a DSM2/DSMX satellite");
      break;
  }
}

//==============================================================================
void RadioPage::Draw(Renderer& r, const RadioSettings& s, const int mapped[4],
                     bool live) const {
  if (!open_) return;

  r.FillRect(kPanelX, kPanelY, kPanelW, kPanelH, kPanelBg);
  r.Text(kTitleX, kTitleY, "RADIO SETUP", kTitleCol, 2);
  r.Text(kTitleX + 168, kTitleY + 4, live ? "live" : "no frames", live ? kTitleCol : kHintCol, 1);
  char trim[24];
  snprintf(trim, sizeof trim, "trim %d/%d/%d", (int)s.trim[0], (int)s.trim[1], (int)s.trim[2]);
  r.Text(kValueRight - (int)strlen(trim) * 6, kTitleY + 4, trim, kHintCol, 1);

  // Channel-order preset segment: raw transmitter channels -> axes.
  r.Text(kAxisX, kOrderY + 3, "ORDER", kLabelCol, 2);
  r.FillRect(kOrderX, kOrderY, kOrderW, kOrderH, kRowBg);
  char order[24];
  snprintf(order, sizeof order, "< %s >", RadioOrderName(s.order));
  r.Text(kOrderX + (kOrderW - (int)strlen(order) * 6 * 2) / 2, kOrderY + 3, order, kValueCol, 2);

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

  // Bind row: BIND/STOP button, protocol, and the wizard's status line.
  const int bstate = bind_ ? bind_->state : DSM_BIND_IDLE;
  const bool running = bind_ != nullptr && DsmBindActive(bind_);
  const bool done = bstate == DSM_BIND_DONE;
  const bool failed = bstate == DSM_BIND_FAILED || bstate == DSM_BIND_CANCELLED;

  r.FillRect(kBindBtnX, kBindY, kBindBtnW, kBindH, running ? kBarSink : done ? kBarLift : kBtnBg);
  const char* bindText = running ? "STOP" : "BIND";
  r.Text(kBindBtnX + (kBindBtnW - (int)strlen(bindText) * 12) / 2, kBindY + 6, bindText, kLabelCol, 2);

  const int shownPulses = (bind_ != nullptr && (running || done)) ? bind_->pulses : BindPulses();
  r.FillRect(kProtoX, kBindY, kProtoW, kBindH, kRowBg);
  const char* proto = DsmBindName(shownPulses);
  r.Text(kProtoX + (kProtoW - (int)strlen(proto) * 6) / 2, kBindY + 9, proto, kValueCol, 1);

  char status[32];
  BindStatus(status, (int)sizeof status, bstate == DSM_BIND_IDLE ? nullptr : bind_);
  const uint16_t statusCol = done ? kBarLift : failed ? kBarSink : running ? kLabelCol : kHintCol;
  r.Text(kRowX, kStatusY, status, statusCol, 1);

  for (int i = 0; i != kButtonCount; ++i) {
    const int bx = kBtnX0 + i * kBtnStep;
    r.FillRect(bx, kBtnY, kBtnW, kBtnH, kBtnBg);
    const int w = (int)strlen(kButtonText[i]) * 6 * 2;
    r.Text(bx + (kBtnW - w) / 2, kBtnY + 10, kButtonText[i], kLabelCol, 2);
  }
}
