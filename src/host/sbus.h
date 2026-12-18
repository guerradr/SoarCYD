// FrSky S.Bus input on the CYD: UART2, GPIO 22, 100000 baud 8E2, inverted.
// Frame: 25 bytes, 0x0F then 22 data bytes (16 channels x 11 bits LSB first),
// a flags byte and 0x00. Channels run 172..1811 with 992 centre; flag bit 3 is
// failsafe, bit 2 frame lost.
#ifndef PICASIM_SBUS_H
#define PICASIM_SBUS_H

#include <stdint.h>

struct SbusState {
  bool valid = false;       // a frame arrived within the timeout
  bool failsafe = false;
  bool frameLost = false;
  uint16_t ch[16] = {0};     // raw channels, 172..1811
  int stick[4] = {0};        // ail, ele, thr, rud in -1024..1024
  uint32_t frames = 0, errors = 0;
  uint32_t lastMs = 0;
};

void SbusBegin();
// Stop the S.Bus UART and its RX interrupt. Called while the DSM satellite is
// streaming: an unused RX pin can float and burn interrupts for nothing.
void SbusEnd();
// Reads the UART; returns true when a new frame was parsed.
bool SbusPoll(SbusState* s);
// Raw channel 172..1811 -> -1024..1024 (centre 992).
int SbusMap(uint16_t ch);

#endif
