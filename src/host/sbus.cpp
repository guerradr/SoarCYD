#include "sbus.h"

#include <Arduino.h>

#include "../config.h"

namespace {
const uint32_t kTimeoutMs = 500;
uint8_t frame[25];
int fill = 0;
uint32_t lastFrameMs = 0;
}  // namespace

void SbusBegin() {
  Serial2.setRxBufferSize(512);
  Serial2.begin(100000, SERIAL_8E2, SBUS_RX_PIN, -1);
  Serial2.setRxInvert(true);  // S.Bus idles low
  fill = 0;
  lastFrameMs = 0;
}

void SbusEnd() {
  Serial2.end();
  fill = 0;
  lastFrameMs = 0;
}

int SbusMap(uint16_t ch) {
  int32_t v = ((int32_t)ch - 992) * 2048 / 1619;
  if (v > 1024) v = 1024;
  if (v < -1024) v = -1024;
  return (int)v;
}

bool SbusPoll(SbusState* s) {
  bool got = false;
  while (Serial2.available() > 0) {
    const uint8_t b = (uint8_t)Serial2.read();
    if (fill == 0 && b != 0x0F) continue;  // hunt for the start byte
    frame[fill++] = b;
    if (fill < 25) continue;
    fill = 0;
    if (frame[24] != 0x00) {
      s->errors++;
      continue;
    }
    s->frameLost = (frame[23] & 0x04) != 0;
    s->failsafe = (frame[23] & 0x08) != 0;
    for (int i = 0; i != 16; ++i) {
      const int byte = 1 + (i * 11) / 8;
      const int bits = (i * 11) % 8;
      const uint32_t w = (uint32_t)frame[byte] | ((uint32_t)frame[byte + 1] << 8) |
                         ((uint32_t)frame[byte + 2] << 16);
      s->ch[i] = (uint16_t)((w >> bits) & 0x07FF);
    }
    s->stick[0] = SbusMap(s->ch[0]);  // AETR
    s->stick[1] = SbusMap(s->ch[1]);
    s->stick[2] = SbusMap(s->ch[2]);
    s->stick[3] = SbusMap(s->ch[3]);
    s->frames++;
    lastFrameMs = millis();
    s->lastMs = lastFrameMs;
    got = true;
  }
  s->valid = lastFrameMs != 0 && (millis() - lastFrameMs) < kTimeoutMs;
  if (!s->valid) {
    s->failsafe = false;
    s->frameLost = false;
  }
  return got;
}
