// Radio setup checks:
//   R1 default order is TAER, the old effective satellite behaviour
//   R2 AETR / TAER / RETA presets map every raw channel to the right axis
//   R2b editing one channel switches to CUSTOM; selecting a preset restores it
//   R2c legacy storage migrates to the same effective axis values
//   R3 invert flips the sign and trim removes the centre, after preset mapping
//   R4 the throttle is never trimmed and values clamp
//   R5 TRIM captures the current sticks as centre
//   R6 rows, ORDER segment and buttons respond where they are drawn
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

// What the pre-v0.38 firmware did: the satellite decoder pre-sorted raw
// channels as dsm = {raw1, raw2, raw0, raw3}, then RadioAxis indexed that array
// with legacy ch[]. This oracle lets the migration test demand identical
// effective values for every axis.
static int OldAxis(const RadioSettings& oldR, int axis, const int mappedRaw[4]) {
  static const uint8_t kP[4] = {1, 2, 0, 3};
  const int raw = kP[oldR.ch[axis] & 3];
  int v = mappedRaw[raw];
  if (oldR.inv[axis]) v = -v;
  if (axis != 3) v -= oldR.trim[axis];
  if (v < -1024) v = -1024;
  if (v > 1024) v = 1024;
  return v;
}

int main() {
  char buf[240];

  // R1: defaults. Axis order AIL, ELE, RUD, THR; physical channels TAER.
  RadioSettings d;
  Check("R1 default channel order is TAER",
        d.order == kRadioOrderTAER && d.ch[0] == 1 && d.ch[1] == 2 && d.ch[2] == 3 &&
            d.ch[3] == 0 && strcmp(RadioOrderName(d.order), "TAER") == 0,
        "AIL 2, ELE 3, RUD 4, THR 1");

  // Raw transmitter channels 1..4, all distinct so any swap is visible.
  const int mapped[4] = {100, 200, 300, 400};

  // R2: every named preset maps all four axes. RETA = CH1 R, CH2 E, CH3 T,
  // CH4 A: AIL <- raw4 (400), ELE <- raw2 (200), RUD <- raw1 (100), THR <- raw3 (300).
  {
    struct Expect {
      uint8_t order;
      const char* name;
      int ail, ele, rud, thr;
    };
    const Expect kCases[3] = {
        {kRadioOrderAETR, "AETR", 100, 200, 400, 300},
        {kRadioOrderTAER, "TAER", 200, 300, 400, 100},
        {kRadioOrderRETA, "RETA", 400, 200, 100, 300},
    };
    bool ok = true;
    char detail[200] = "";
    for (int k = 0; k != 3; ++k) {
      RadioSettings r;
      RadioSetOrder(r, kCases[k].order);
      for (int i = 0; i != 4; ++i) r.inv[i] = 0, r.trim[i] = 0;
      const int a = RadioAxis(r, 0, mapped), e = RadioAxis(r, 1, mapped);
      const int ru = RadioAxis(r, 2, mapped), t = RadioAxis(r, 3, mapped);
      const bool pass = r.order == kCases[k].order && strcmp(RadioOrderName(r.order), kCases[k].name) == 0 &&
                        a == kCases[k].ail && e == kCases[k].ele && ru == kCases[k].rud &&
                        t == kCases[k].thr && RadioChannelsPreset(r.ch) == kCases[k].order;
      if (!pass) ok = false;
      snprintf(detail + strlen(detail), sizeof(detail) - strlen(detail),
               "%s A%d E%d R%d T%d; ", kCases[k].name, a, e, ru, t);
    }
    Check("R2 AETR/TAER/RETA presets map the axes", ok, detail);
  }

  // R2b: individual editing switches to CUSTOM and keeps the other axes;
  // choosing a named preset replaces the table again.
  {
    RadioSettings r;
    RadioSetOrder(r, kRadioOrderAETR);
    for (int i = 0; i != 4; ++i) r.inv[i] = 0, r.trim[i] = 0;
    RadioEditChannel(r, 1, (uint8_t)3);  // ELE -> physical CH4
    const bool custom = r.order == kRadioOrderCustom && r.ch[0] == 0 && r.ch[1] == 3 &&
                        r.ch[2] == 3 && r.ch[3] == 2 &&
                        strcmp(RadioOrderName(r.order), "CUSTOM") == 0 &&
                        RadioChannelsPreset(r.ch) == kRadioOrderCustom;
    RadioSetOrder(r, kRadioOrderCustom);  // keeps the custom table
    const bool kept = r.ch[1] == 3 && r.order == kRadioOrderCustom;
    RadioSetOrder(r, kRadioOrderTAER);    // named preset replaces it
    const bool restored = r.order == kRadioOrderTAER && r.ch[0] == 1 && r.ch[1] == 2 &&
                          r.ch[2] == 3 && r.ch[3] == 0;
    snprintf(buf, sizeof buf, "custom %d kept %d restored %d", (int)custom, (int)kept,
             (int)restored);
    Check("R2b editing a channel switches to CUSTOM, presets restore", custom && kept && restored,
          buf);
  }

  // R2c: legacy pre-v0.38 m0..m3 migrate to physical channels without changing
  // any axis's effective value (including invert and trim).
  {
    // Legacy default {0,1,3,2} -> TAER raw {1,2,3,0}.
    uint8_t legacy[4] = {0, 1, 3, 2};
    uint8_t raw[4] = {9, 9, 9, 9}, ord = 9;
    RadioMigrateLegacyChannels(legacy, &ord, raw);
    const bool defOk = ord == kRadioOrderTAER && raw[0] == 1 && raw[1] == 2 && raw[2] == 3 &&
                       raw[3] == 0;

    // A legacy custom mapping with invert and trim: compare every axis with
    // the old effective oracle.
    RadioSettings oldR;
    oldR.ch[0] = 2;
    oldR.ch[1] = 3;
    oldR.ch[2] = 1;
    oldR.ch[3] = 0;
    oldR.inv[0] = 1;
    oldR.inv[1] = 0;
    oldR.inv[2] = 1;
    oldR.inv[3] = 0;
    oldR.trim[0] = 13;
    oldR.trim[1] = -7;
    oldR.trim[2] = 21;
    oldR.trim[3] = 999;  // ignored for throttle
    uint8_t oldCh[4] = {oldR.ch[0], oldR.ch[1], oldR.ch[2], oldR.ch[3]};
    uint8_t migRaw[4], migOrd = 9;
    RadioMigrateLegacyChannels(oldCh, &migOrd, migRaw);
    RadioSettings newR = oldR;
    for (int i = 0; i != 4; ++i) newR.ch[i] = migRaw[i];
    newR.order = migOrd;
    bool same = true;
    for (int axis = 0; axis != 4; ++axis)
      if (RadioAxis(newR, axis, mapped) != OldAxis(oldR, axis, mapped)) same = false;
    const bool custom = migOrd == kRadioOrderCustom && migRaw[0] == 0 && migRaw[1] == 3 &&
                        migRaw[2] == 2 && migRaw[3] == 1;
    snprintf(buf, sizeof buf, "legacy default -> TAER %d; custom %d, axes equal %d, order %s",
             (int)defOk, (int)custom, (int)same, RadioOrderName(migOrd));
    Check("R2c legacy storage migrates to the same effective values", defOk && custom && same,
          buf);
  }

  // R3: invert and trim operate on the axis AFTER the preset mapping.
  {
    RadioSettings r;
    RadioSetOrder(r, kRadioOrderAETR);  // AIL <- raw0 = 100
    for (int i = 0; i != 4; ++i) r.inv[i] = 0, r.trim[i] = 0;
    r.inv[0] = 1;   // aileron inverted
    r.trim[0] = 20; // 20 counts off centre
    const bool invOk = RadioAxis(r, 0, mapped) == -120;
    r.inv[0] = 0;
    const bool trimOk = RadioAxis(r, 0, mapped) == 80;
    snprintf(buf, sizeof buf, "inverted %d, trimmed %d", -120, RadioAxis(r, 0, mapped));
    Check("R3 invert flips the sign and trim removes the centre", invOk && trimOk, buf);
  }

  // R4: clamping, and the throttle is never trimmed.
  {
    RadioSettings r;
    RadioSetOrder(r, kRadioOrderTAER);  // THR <- raw0 = 100
    for (int i = 0; i != 4; ++i) r.inv[i] = 0, r.trim[i] = 0;
    r.trim[3] = 500;  // throttle trim must be ignored
    const int t = RadioAxis(r, 3, mapped);
    const bool throttleOk = t == 100;
    const int big[4] = {5000, 0, 0, 0};
    RadioSettings r2;
    RadioSetOrder(r2, kRadioOrderAETR);  // AIL <- raw0
    for (int i = 0; i != 4; ++i) r2.inv[i] = 0, r2.trim[i] = 0;
    const bool clampOk = RadioAxis(r2, 0, big) == 1024 && RadioAxis(r2, 0, big) <= 1024;
    snprintf(buf, sizeof buf, "throttle %d (trim ignored %d), clamp %d", t, (int)throttleOk,
             RadioAxis(r2, 0, big));
    Check("R4 throttle is never trimmed and values clamp", throttleOk && clampOk, buf);
  }

  // R5: TRIM captures the current sticks.
  {
    RadioSettings r;
    RadioSetOrder(r, kRadioOrderAETR);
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

  // R6/R7: the page itself. Layout: rows at y=46 + row*24 (height 21), ORDER
  // segment x=86..308 y=25..44, buttons y=190..224.
  {
    RadioPage page;
    page.Open();
    RadioSettings r;
    RadioSetOrder(r, kRadioOrderTAER);
    for (int i = 0; i != 4; ++i) r.inv[i] = 0, r.trim[i] = 0;
    bool changed = false;

    // Select the second row (ELE), then press CH+.
    const int rowY = 46 + 1 * 24 + 10;
    page.Touch(150, rowY, &r, mapped, &changed);
    const bool selected = page.Selected() == 1 && !changed;
    page.Touch(12 + 1 * 59 + 10, 190 + 10, &r, mapped, &changed);  // CH+
    const bool advanced = r.ch[1] == 3 && changed && r.order == kRadioOrderCustom;

    // INV on the selected row.
    changed = false;
    page.Touch(12 + 2 * 59 + 10, 190 + 10, &r, mapped, &changed);
    const bool inverted = r.inv[1] == 1 && changed;

    // TRIM captures all three stick axes.
    changed = false;
    page.Touch(12 + 3 * 59 + 10, 190 + 10, &r, mapped, &changed);
    const bool trimmed = changed && r.trim[0] == mapped[r.ch[0]] &&
                         r.trim[1] == -mapped[r.ch[1]] && r.trim[3] == 0;

    // BACK closes it.
    page.Touch(12 + 4 * 59 + 10, 190 + 10, &r, mapped, &changed);
    const bool closed = !page.IsOpen();

    snprintf(buf, sizeof buf, "sel %d ch %d inv %d trim %d closed %d", (int)selected,
             (int)advanced, (int)inverted, (int)trimmed, (int)closed);
    Check("R6 rows and buttons respond where they are drawn",
          selected && advanced && inverted && trimmed && closed, buf);

    // ORDER segment cycles TAER -> RETA -> CUSTOM -> AETR -> TAER.
    RadioPage op;
    op.Open();
    RadioSettings orr;
    RadioSetOrder(orr, kRadioOrderTAER);
    bool och = false;
    const bool zones = RadioPage::OnOrder(150, 30) && RadioPage::OnOrder(300, 40) &&
                       !RadioPage::OnOrder(20, 30) && !RadioPage::OnOrder(150, 50);
    op.Touch(150, 30, &orr, mapped, &och);  // RETA
    const bool toReta = och && orr.order == kRadioOrderRETA && orr.ch[0] == 3 && orr.ch[1] == 1 &&
                        orr.ch[2] == 0 && orr.ch[3] == 2;
    op.Touch(150, 30, &orr, mapped, &och);  // CUSTOM, keeps RETA channels
    const bool toCustom = och && orr.order == kRadioOrderCustom && orr.ch[0] == 3;
    op.Touch(150, 30, &orr, mapped, &och);  // AETR
    const bool toAetr = och && orr.order == kRadioOrderAETR && orr.ch[0] == 0 && orr.ch[1] == 1 &&
                        orr.ch[2] == 3 && orr.ch[3] == 2;
    op.Touch(150, 30, &orr, mapped, &och);  // TAER
    const bool toTaer = och && orr.order == kRadioOrderTAER && orr.ch[0] == 1 && orr.ch[1] == 2;
    snprintf(buf, sizeof buf, "zones %d reta %d custom %d aetr %d taer %d", (int)zones,
             (int)toReta, (int)toCustom, (int)toAetr, (int)toTaer);
    Check("R6b ORDER segment cycles AETR/TAER/RETA/CUSTOM", zones && toReta && toCustom &&
          toAetr && toTaer, buf);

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
