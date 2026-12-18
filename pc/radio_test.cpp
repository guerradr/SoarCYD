// Radio setup checks:
//   R1 default mapping, invert and trim produce the expected axis values
//   R2 channel order really swaps which raw channel feeds an axis
//   R3 invert flips the sign, trim removes the centre, both are clamped
//   R4 the throttle is never trimmed
//   R5 TRIM captures the current sticks as centre
//   R6 the page's rows and buttons respond where they are drawn
//   R7 a tap outside the page closes it, and BACK closes it
//   R8 the bind row: hit zones, protocol cycle, start and stop
//   R9 a running bind is not closed by an outside tap
//   R10 every bind status line fits the 31-character overlay limit
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/radio.h"
#include "../src/ui/radio_page.h"

static int gFail = 0;

static void Check(const char* name, bool ok, const char* detail) {
  printf("%-52s %s  %s\n", name, ok ? "PASS" : "FAIL", detail);
  if (!ok) ++gFail;
}

int main() {
  char buf[200];

  // R1: defaults. Axis order AIL, ELE, RUD, THR; channels AETR.
  RadioSettings d;
  Check("R1 default channel order is AETR",
        d.ch[0] == 0 && d.ch[1] == 1 && d.ch[2] == 3 && d.ch[3] == 2, "AIL 1, ELE 2, RUD 4, THR 3");

  // R2: a raw set where each channel is distinguishable.
  const int mapped[4] = {100, 200, 300, 400};
  // With no invert and no trim, each axis reads its own channel.
  {
    RadioSettings r;
    r.inv[0] = r.inv[1] = 0;
    const bool ok = RadioAxis(r, 0, mapped) == 100 && RadioAxis(r, 1, mapped) == 200 &&
                    RadioAxis(r, 2, mapped) == 400 && RadioAxis(r, 3, mapped) == 300;
    snprintf(buf, sizeof buf, "AIL %d ELE %d RUD %d THR %d", RadioAxis(r, 0, mapped),
             RadioAxis(r, 1, mapped), RadioAxis(r, 2, mapped), RadioAxis(r, 3, mapped));
    Check("R2 channel order maps the axes", ok, buf);
  }

  // R3: invert and trim.
  {
    RadioSettings r;
    r.inv[0] = 1;   // aileron inverted
    r.trim[0] = 20; // 20 counts off centre
    const bool invOk = RadioAxis(r, 0, mapped) == -120;
    r.inv[0] = 0;
    const bool trimOk = RadioAxis(r, 0, mapped) == 80;
    r.inv[0] = 1;
    r.trim[0] = 0;
    snprintf(buf, sizeof buf, "inverted %d, trimmed %d", RadioAxis(r, 0, mapped),
             RadioAxis(r, 0, mapped) + 20);
    Check("R3 invert flips the sign and trim removes the centre", invOk && trimOk, buf);
  }

  // R4: clamping, and the throttle is never trimmed.
  {
    RadioSettings r;
    r.trim[3] = 500;  // throttle trim must be ignored
    const int t = RadioAxis(r, 3, mapped);
    const bool throttleOk = t == 300;
    const int big[4] = {5000, 0, 0, 0};
    RadioSettings r2;
    r2.inv[0] = 0;
    const bool clampOk = RadioAxis(r2, 0, big) == 1024 && RadioAxis(r2, 0, big) <= 1024;
    snprintf(buf, sizeof buf, "throttle %d (trim ignored %d), clamp %d", t, (int)throttleOk,
             RadioAxis(r2, 0, big));
    Check("R4 throttle is never trimmed and values clamp", throttleOk && clampOk, buf);
  }

  // R5: TRIM captures the current sticks.
  {
    RadioSettings r;
    r.inv[0] = r.inv[1] = 0;
    const int sticks[4] = {35, -60, 900, 12};
    RadioCaptureTrim(r, sticks);
    const int zeroed = RadioAxis(r, 0, sticks);
    const int zeroedEle = RadioAxis(r, 1, sticks);
    const bool ok = zeroed == 0 && zeroedEle == 0 && r.trim[3] == 0;
    snprintf(buf, sizeof buf, "ail %d ele %d after capture, throttle trim %d", zeroed, zeroedEle,
             (int)r.trim[3]);
    Check("R5 TRIM captures the sticks as centre", ok, buf);
  }

  // R6/R7: the page itself.
  {
    RadioPage page;
    page.Open();
    RadioSettings r;
    r.inv[0] = r.inv[1] = 0;
    bool changed = false;

    // Select the second row (ELE), then press CH+.
    const int rowY = 34 + 1 * 27 + 10;
    page.Touch(150, rowY, &r, mapped, &changed);
    const bool selected = page.Selected() == 1 && !changed;
    page.Touch(12 + 1 * 59 + 10, 190 + 10, &r, mapped, &changed);  // CH+
    const bool advanced = r.ch[1] == 2 && changed;

    // INV on the selected row.
    changed = false;
    page.Touch(12 + 2 * 59 + 10, 190 + 10, &r, mapped, &changed);
    const bool inverted = r.inv[1] == 1 && changed;

    // TRIM captures all three stick axes.
    changed = false;
    page.Touch(12 + 3 * 59 + 10, 190 + 10, &r, mapped, &changed);
    const bool trimmed = changed && r.trim[0] == mapped[r.ch[0]];

    // BACK closes it.
    page.Touch(12 + 4 * 59 + 10, 190 + 10, &r, mapped, &changed);
    const bool closed = !page.IsOpen();

    snprintf(buf, sizeof buf, "sel %d ch %d inv %d trim %d closed %d", (int)selected, (int)advanced,
             (int)inverted, (int)trimmed, (int)closed);
    Check("R6 rows and buttons respond where they are drawn",
          selected && advanced && inverted && trimmed && closed, buf);

    // A tap outside closes; a tap inside stays open.
    page.Open();
    page.Touch(2, 2, &r, mapped, &changed);
    const bool outsideCloses = !page.IsOpen();
    page.Open();
    page.Touch(150, 60, &r, mapped, &changed);
    const bool insideStays = page.IsOpen();
    Check("R7 outside closes, inside stays", outsideCloses && insideStays, "");

    // R8: the bind row (drawn at y 142..166): button x 12..78, protocol
    // x 82..214.  Tied to the layout the same way R6 is.
    {
      RadioPage bp;
      bp.Open();
      dsm_bind b;
      DsmBindReset(&b);
      bp.SetBind(&b);
      RadioSettings br;
      bool bchanged = false;
      int hit = -1;
      const bool zones =
          RadioPage::OnBind(12 + 10, 142 + 10, &hit) && hit == RadioPage::kBindStart &&
          RadioPage::OnBind(82 + 10, 142 + 10, &hit) && hit == RadioPage::kBindProtocol &&
          !RadioPage::OnBind(220, 142 + 10, &hit) && !RadioPage::OnBind(22, 130, &hit);

      bp.Touch(12 + 10, 142 + 10, &br, mapped, &bchanged);
      const bool requested = bp.TakeBindRequest() && !bp.TakeBindRequest() && !bchanged;
      const int p0 = bp.BindPulses();
      bp.Touch(82 + 10, 142 + 10, &br, mapped, &bchanged);
      const int p1 = bp.BindPulses();
      bp.Touch(82 + 10, 142 + 10, &br, mapped, &bchanged);
      const int p2 = bp.BindPulses();
      const bool cycled = p0 == 3 && p1 == 5 && p2 == 9;

      // A running bind turns the button into cancel and locks the protocol.
      DsmBindStart(&b, 3, 0);
      bp.Touch(12 + 10, 142 + 10, &br, mapped, &bchanged);
      const bool cancel = bp.TakeBindCancel() && !bp.TakeBindRequest();
      bp.Touch(82 + 10, 142 + 10, &br, mapped, &bchanged);
      const bool locked = bp.Protocol() == 2 && bp.BindPulses() == 9;

      snprintf(buf, sizeof buf, "zones %d request %d cycle %d/%d/%d cancel %d locked %d",
               (int)zones, (int)requested, p0, p1, p2, (int)cancel, (int)locked);
      Check("R8 bind row: zones, protocol cycle, start and stop",
            zones && requested && cycled && cancel && locked, buf);
    }

    // R9: a stray outside tap must not close a running bind; idle closes.
    {
      RadioPage bp;
      bp.Open();
      dsm_bind b;
      DsmBindReset(&b);
      bp.SetBind(&b);
      RadioSettings br;
      bool bchanged = false;
      DsmBindStart(&b, 5, 0);
      bp.Touch(2, 2, &br, mapped, &bchanged);
      const bool stays = bp.IsOpen();
      DsmBindCancel(&b, 100);
      bp.Touch(2, 2, &br, mapped, &bchanged);
      const bool closes = !bp.IsOpen();
      snprintf(buf, sizeof buf, "active stays %d, cancelled closes %d", (int)stays, (int)closes);
      Check("R9 outside tap is ignored while a bind runs", stays && closes, buf);
    }

    // R10: every status string fits Renderer::Text's 31-character overlay.
    {
      dsm_bind sb;
      DsmBindReset(&sb);
      char line[64] = "";
      const int states[] = {DSM_BIND_IDLE,     DSM_BIND_WAIT_UNPLUG, DSM_BIND_WAIT_REPLUG,
                            DSM_BIND_SETTLE,   DSM_BIND_LISTEN,    DSM_BIND_DONE,
                            DSM_BIND_FAILED,   DSM_BIND_CANCELLED};
      int worst = 0;
      bool allFit = true;
      for (int i = 0; i != 8; ++i) {
        sb.state = states[i];
        sb.pulses = 9;
        sb.frames_end = 4294967295u;
        RadioPage::BindStatus(line, sizeof line, i == 0 ? nullptr : &sb);
        const int len = (int)strlen(line);
        if (len == 0 || len > 31) allFit = false;
        if (len > worst) worst = len;
      }
      RadioPage::BindStatus(line, sizeof line, nullptr);
      const bool defOk = strncmp(line, "BIND", 4) == 0;
      snprintf(buf, sizeof buf, "longest %d of 31, default %d", worst, (int)defOk);
      Check("R10 every bind status fits the 31-char overlay", allFit && defOk, buf);
    }
  }

  printf(gFail == 0 ? "OK: radio setup checks passed\n" : "FAILED %d check(s)\n", gFail);
  return gFail == 0 ? 0 : 1;
}
