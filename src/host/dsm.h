/* Spektrum DSM2/DSMX satellite (remote receiver) input on the CYD.
 *
 * A satellite is a 3-wire device: orange = 3.3 V (20 mA max), black = GND,
 * grey = data.  The data line is a 16-byte packet at 115200 8N1 every 11 or
 * 22 ms.  It shares GPIO 27 with the PPM input; only one source is connected
 * at a time.
 *
 * Ported from the owner's StickTime CYD port (same board, same pin).
 */
#ifndef PICASIM_DSM_H
#define PICASIM_DSM_H

#include <stdbool.h>
#include <stdint.h>

#include "dsm_bind.h"

#define DSM_MAX_CHANNELS 12 /* Spektrum channel IDs 0..11; 12..15 are unused */
#define DSM_BAUD 115200

typedef struct {
  bool valid;                    /* a packet arrived within the timeout */
  bool hi_res;                   /* true = 2048, false = 1024 */
  uint8_t system;                /* 0x01/0x12/0xA2/0xB2 internal remote, 0 external */
  uint16_t ch[DSM_MAX_CHANNELS];  /* S.Bus units, physical transmitter channels 1.. */
  uint32_t frames;
  uint32_t errors;
  uint32_t resync; /* bytes shifted to find the packet boundary */
  uint32_t polls;
  uint32_t bytes;
  int buflen;
  uint16_t fades;
  uint32_t last_ms;
} dsm_state;

/* Start UART1 at 115200 8N1 on `pin`, receive-only. */
void DsmBegin(int pin);
/* Drain the UART, parse complete packets, update the state. */
bool DsmPoll(dsm_state* s);
/* Dump raw UART bytes as hex for diagnosing an unrecognised stream. */
void DsmDumpRaw(int ms);

/* Bind wizard, hardware side.  DsmBindBegin detaches the UART and pulls the
 * data line down; DsmBindService must then be called often (about every 1 ms
 * while the line is watched) and never blocks for more than the pulse group
 * itself, about 2 ms.  DsmBindAbort cancels and always restores the UART. */
void DsmBindBegin(dsm_bind* b, int pulses);
bool DsmBindService(dsm_bind* b, dsm_state* s);
void DsmBindAbort(dsm_bind* b);

#endif
