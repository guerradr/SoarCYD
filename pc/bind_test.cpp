// DSM satellite bind wizard checks:
//   B1 start begins at WAIT_UNPLUG, active and watching, with no group fired
//   B2 nothing fires while the line stays high or the settle has not elapsed
//   B3 low then high fires exactly one group, 50 ms after the high edge
//   B4 no second group is fired while listening, and frames complete the bind
//   B5 listening times out to FAILED when no frames arrive
//   B6 waiting for the unplug times out to FAILED without firing
//   B7 cancel stops the wizard and it never fires afterwards
//   B8 the protocol set is 3 / 5 / 9 pulses and rejects anything else
#include <stdio.h>
#include <string.h>

#include "../src/host/dsm_bind.h"

static int gFail = 0;

static void Check(const char* name, bool ok, const char* detail) {
  printf("%-54s %s  %s\n", name, ok ? "PASS" : "FAIL", detail);
  if (!ok) ++gFail;
}

int main() {
  char buf[160];

  // B1: start state.
  {
    dsm_bind b;
    DsmBindReset(&b);
    const bool idle = b.state == DSM_BIND_IDLE && !DsmBindActive(&b) && !DsmBindWatchingLine(&b);
    DsmBindStart(&b, 3, 1000);
    const bool started = b.state == DSM_BIND_WAIT_UNPLUG && DsmBindActive(&b) &&
                         DsmBindWatchingLine(&b) && b.pulses == 3 && b.groups == 0 &&
                         b.uart_off;
    Check("B1 start enters WAIT_UNPLUG, active and watching, no group", idle && started,
          "idle -> WAIT_UNPLUG");
  }

  // B2/B3: the pulse group and its timing.
  {
    dsm_bind b;
    DsmBindReset(&b);
    DsmBindStart(&b, 3, 1000);
    bool busyHigh = false;
    for (uint32_t t = 1000; t < 1500; ++t) {
      if (DsmBindStep(&b, t, true, 0) == DSM_BIND_FIRE) busyHigh = true;
      if (b.state != DSM_BIND_WAIT_UNPLUG) busyHigh = true;
    }
    // Unplugged at 2000, replugged at 2500.
    const int a = DsmBindStep(&b, 2000, false, 0);
    const bool unplugged = a == DSM_BIND_NOTHING && b.state == DSM_BIND_WAIT_REPLUG &&
                           DsmBindWatchingLine(&b);
    const int re = DsmBindStep(&b, 2500, true, 0);
    const bool settled = re == DSM_BIND_NOTHING && b.state == DSM_BIND_SETTLE;
    const int early = DsmBindStep(&b, 2549, true, 0);
    const bool notEarly = early == DSM_BIND_NOTHING && b.state == DSM_BIND_SETTLE;
    const int fire = DsmBindStep(&b, 2550, true, 0);
    const bool fired = fire == DSM_BIND_FIRE && b.state == DSM_BIND_LISTEN && b.groups == 1 &&
                       !DsmBindWatchingLine(&b);
    snprintf(buf, sizeof buf, "high-idle %d, unplug %d, settle %d, early %d, fire %d (g %d)",
             (int)busyHigh, (int)unplugged, (int)settled, (int)notEarly, (int)fired, b.groups);
    Check("B2/B3 one group 50 ms after the replug, never while idle", !busyHigh && unplugged &&
          settled && notEarly && fired, buf);
  }

  // B4: no second group while listening; a new frame completes it.
  {
    dsm_bind b;
    DsmBindReset(&b);
    DsmBindStart(&b, 5, 0);
    DsmBindStep(&b, 10, false, 0);
    DsmBindStep(&b, 20, true, 0);
    const int fire = DsmBindStep(&b, 70, true, 0);
    bool extra = false;
    for (uint32_t t = 71; t < 4000; ++t)
      if (DsmBindStep(&b, t, true, 0) == DSM_BIND_FIRE) extra = true;
    const bool stillListening = b.state == DSM_BIND_LISTEN && b.groups == 1 && b.frames0 == 0;
    const int done = DsmBindStep(&b, 4001, true, 12);
    const bool completed = done == DSM_BIND_NOTHING && b.state == DSM_BIND_DONE &&
                           b.frames_end == 12 && !DsmBindActive(&b);
    snprintf(buf, sizeof buf, "fire %d extra %d g %d done %d frames %u", fire == DSM_BIND_FIRE,
             (int)extra, b.groups, (int)completed, (unsigned)b.frames_end);
    Check("B4 no second group; frames complete the bind", fire == DSM_BIND_FIRE && !extra &&
          stillListening && completed, buf);
  }

  // B5: listening times out with no frames.
  {
    dsm_bind b;
    DsmBindReset(&b);
    DsmBindStart(&b, 9, 0);
    DsmBindStep(&b, 10, false, 0);
    DsmBindStep(&b, 20, true, 0);
    DsmBindStep(&b, 70, true, 40);  // 40 frames already there = baseline
    const bool listening = b.state == DSM_BIND_LISTEN && b.frames0 == 40;
    const int late = DsmBindStep(&b, 70 + DSM_BIND_LISTEN_MS - 1, true, 40);
    const bool notYet = late == DSM_BIND_NOTHING && b.state == DSM_BIND_LISTEN;
    const int out = DsmBindStep(&b, 70 + DSM_BIND_LISTEN_MS, true, 40);
    const bool timedOut = out == DSM_BIND_NOTHING && b.state == DSM_BIND_FAILED && b.groups == 1;
    snprintf(buf, sizeof buf, "listening %d, before %d, failed %d, groups %d", (int)listening,
             (int)notYet, (int)timedOut, b.groups);
    Check("B5 listening times out after 30 s with no frames", listening && notYet && timedOut, buf);
  }

  // B6: never unplugged: phase timeout with no group fired.
  {
    dsm_bind b;
    DsmBindReset(&b);
    DsmBindStart(&b, 3, 100);
    const int before = DsmBindStep(&b, 100 + DSM_BIND_PHASE_MS - 1, true, 0);
    const bool waiting = before == DSM_BIND_NOTHING && b.state == DSM_BIND_WAIT_UNPLUG;
    const int out = DsmBindStep(&b, 100 + DSM_BIND_PHASE_MS, true, 0);
    const bool failed = out == DSM_BIND_NOTHING && b.state == DSM_BIND_FAILED && b.groups == 0;
    snprintf(buf, sizeof buf, "waiting %d, failed %d, groups %d", (int)waiting, (int)failed,
             b.groups);
    Check("B6 waiting for the unplug times out and fires nothing", waiting && failed, buf);
  }

  // B7: cancel before and after the pulse group.
  {
    dsm_bind b;
    DsmBindReset(&b);
    DsmBindStart(&b, 3, 0);
    DsmBindCancel(&b, 500);
    const bool cancelled = b.state == DSM_BIND_CANCELLED && !DsmBindActive(&b) &&
                           !DsmBindWatchingLine(&b);
    bool fired = false;
    for (uint32_t t = 501; t < 5000; ++t)
      if (DsmBindStep(&b, t, t & 1, 0) == DSM_BIND_FIRE) fired = true;

    dsm_bind c;
    DsmBindReset(&c);
    DsmBindStart(&c, 3, 0);
    DsmBindStep(&c, 10, false, 0);
    DsmBindStep(&c, 20, true, 0);
    DsmBindStep(&c, 70, true, 0);
    DsmBindCancel(&c, 200);
    const bool afterFire = c.state == DSM_BIND_CANCELLED && c.groups == 1;
    bool firedAgain = false;
    for (uint32_t t = 201; t < 1000; ++t)
      if (DsmBindStep(&c, t, true, t) == DSM_BIND_FIRE) firedAgain = true;
    snprintf(buf, sizeof buf, "cancelled %d, fired after cancel %d, after-fire %d, regroups %d",
             (int)cancelled, (int)fired, (int)afterFire, c.groups);
    Check("B7 cancel stops the wizard and it never fires", cancelled && !fired && afterFire &&
          !firedAgain, buf);
  }

  // B8: protocols and names.
  {
    dsm_bind b;
    DsmBindReset(&b);
    DsmBindStart(&b, 3, 0);
    const bool p3 = b.pulses == 3;
    DsmBindStart(&b, 5, 0);
    const bool p5 = b.pulses == 5;
    DsmBindStart(&b, 9, 0);
    const bool p9 = b.pulses == 9;
    DsmBindStart(&b, 7, 0);
    const bool clamped = b.pulses == 3;
    const bool names = strncmp(DsmBindName(3), "DSM2 1024", 9) == 0 &&
                       strncmp(DsmBindName(5), "DSM2 2048", 9) == 0 &&
                       strncmp(DsmBindName(9), "DSMX 2048", 9) == 0;
    snprintf(buf, sizeof buf, "3 %d 5 %d 9 %d other->3 %d names %d", (int)p3, (int)p5, (int)p9,
             (int)clamped, (int)names);
    Check("B8 protocols are 3/5/9 pulses and reject others", p3 && p5 && p9 && clamped && names,
          buf);
  }

  printf(gFail == 0 ? "OK: DSM bind wizard checks passed\n" : "FAILED %d check(s)\n", gFail);
  return gFail == 0 ? 0 : 1;
}
