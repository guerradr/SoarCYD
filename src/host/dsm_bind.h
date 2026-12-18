/* DSM satellite bind wizard: the timing logic only, with no hardware calls, so
 * the PC test can drive every transition.
 *
 * A Spektrum satellite enters bind when its data line sees one group of 3, 5 or
 * 9 short low pulses just after power-up (Betaflight's spektrum_sat_bind):
 *   3 = DSM2 1024 / 22 ms, 5 = DSM2 2048 / 11 ms, 9 = DSMX 2048 / 11 ms.
 * The line idles high while the satellite is powered and reads low when it is
 * not (the pin is pulled down), so a power cycle is visible as low then high.
 * The wizard waits for that, settles 50 ms - the timing proven in the owner's
 * StickTime CYD port - fires exactly one group, then listens for packets.
 *
 * Every step returns immediately.  While the line is being watched the display
 * can freeze its last frame: nothing in this phase animates, and a 1 ms poll is
 * what makes the 50 ms settle accurate.  The long blocking terminal routine in
 * StickTime (up to 8 s) must not be copied into the game loop.
 */
#ifndef PICASIM_DSM_BIND_H
#define PICASIM_DSM_BIND_H

#include <stdbool.h>
#include <stdint.h>

enum {
  DSM_BIND_IDLE = 0,
  DSM_BIND_WAIT_UNPLUG, /* waiting for the line to go low: satellite unplugged */
  DSM_BIND_WAIT_REPLUG, /* low seen; waiting for the satellite to power up */
  DSM_BIND_SETTLE,      /* high seen; 50 ms until the pulse group */
  DSM_BIND_LISTEN,      /* pulses sent; UART back on, waiting for packets */
  DSM_BIND_DONE,
  DSM_BIND_FAILED,
  DSM_BIND_CANCELLED,
};

enum {
  DSM_BIND_NOTHING = 0,
  DSM_BIND_FIRE, /* send one pulse group now, then restore the UART */
};

#define DSM_BIND_SETTLE_MS 50
#define DSM_BIND_PHASE_MS 60000
#define DSM_BIND_LISTEN_MS 30000

typedef struct {
  int state;
  int pulses;     /* 3, 5 or 9 */
  uint32_t t_state;
  uint32_t frames0;   /* frame counter when listening began */
  uint32_t frames_end; /* frame counter when the bind completed */
  int groups;         /* pulse groups fired; must stay 1 per start */
  bool uart_off;      /* the UART is detached and must be restored */
} dsm_bind;

static inline void DsmBindReset(dsm_bind* b) {
  b->state = DSM_BIND_IDLE;
  b->pulses = 3;
  b->t_state = 0;
  b->frames0 = 0;
  b->frames_end = 0;
  b->groups = 0;
  b->uart_off = false;
}

static inline const char* DsmBindName(int pulses) {
  return pulses == 5 ? "DSM2 2048 11ms" : pulses == 9 ? "DSMX 2048 11ms" : "DSM2 1024 22ms";
}

static inline bool DsmBindActive(const dsm_bind* b) {
  return b->state == DSM_BIND_WAIT_UNPLUG || b->state == DSM_BIND_WAIT_REPLUG ||
         b->state == DSM_BIND_SETTLE || b->state == DSM_BIND_LISTEN;
}

/* True while the line must be watched every millisecond.  The caller may keep
 * the last frame on screen during these states; a render would cost 40 ms and
 * push the pulse group out of the satellite's power-up window. */
static inline bool DsmBindWatchingLine(const dsm_bind* b) {
  return b->state == DSM_BIND_WAIT_UNPLUG || b->state == DSM_BIND_WAIT_REPLUG ||
         b->state == DSM_BIND_SETTLE;
}

static inline void DsmBindStart(dsm_bind* b, int pulses, uint32_t now) {
  if (pulses != 3 && pulses != 5 && pulses != 9) pulses = 3;
  b->pulses = pulses;
  b->state = DSM_BIND_WAIT_UNPLUG;
  b->t_state = now;
  b->frames0 = 0;
  b->frames_end = 0;
  b->groups = 0;
  b->uart_off = true;
}

static inline void DsmBindCancel(dsm_bind* b, uint32_t now) {
  if (!DsmBindActive(b)) return;
  b->state = DSM_BIND_CANCELLED;
  b->t_state = now;
}

/* One poll.  `line_high` is the satellite data line, `frames` the DSM frame
 * counter.  Returns DSM_BIND_FIRE once, when the pulse group is due. */
static inline int DsmBindStep(dsm_bind* b, uint32_t now, bool line_high, uint32_t frames) {
  switch (b->state) {
    case DSM_BIND_WAIT_UNPLUG:
      if (!line_high) {
        b->state = DSM_BIND_WAIT_REPLUG;
        b->t_state = now;
      } else if (now - b->t_state >= DSM_BIND_PHASE_MS) {
        b->state = DSM_BIND_FAILED;
        b->t_state = now;
      }
      break;
    case DSM_BIND_WAIT_REPLUG:
      if (line_high) {
        b->state = DSM_BIND_SETTLE;
        b->t_state = now;
      } else if (now - b->t_state >= DSM_BIND_PHASE_MS) {
        b->state = DSM_BIND_FAILED;
        b->t_state = now;
      }
      break;
    case DSM_BIND_SETTLE:
      if (now - b->t_state >= DSM_BIND_SETTLE_MS) {
        b->state = DSM_BIND_LISTEN;
        b->t_state = now;
        b->frames0 = frames;
        b->groups++;
        return DSM_BIND_FIRE;
      }
      break;
    case DSM_BIND_LISTEN:
      if (frames != b->frames0) {
        b->state = DSM_BIND_DONE;
        b->t_state = now;
        b->frames_end = frames;
      } else if (now - b->t_state >= DSM_BIND_LISTEN_MS) {
        b->state = DSM_BIND_FAILED;
        b->t_state = now;
      }
      break;
    default:
      break;
  }
  return DSM_BIND_NOTHING;
}

#endif
