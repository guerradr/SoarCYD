#include "dsm.h"

#include <Arduino.h>

namespace {
uint8_t buf[32];
int len = 0;
uint16_t rawCh[DSM_MAX_CHANNELS];  // channel-id order, kept across packets
int dsmPin = 27;

/* Spektrum servo positions at +/-100% travel are about 170..854 in 1024 mode
 * and 341..1707 in 2048 mode (the full 0..max range is +/-150%).  Map the
 * +/-100% range to the game's full S.Bus range so the sticks reach the corners. */
inline uint16_t ToSbus(uint16_t pos, bool hi) {
  int32_t v = hi ? (172 + ((int32_t)pos - 341) * 1639 / 1366)
                 : (172 + ((int32_t)pos - 170) * 1639 / 684);
  if (v < 172) v = 172;
  if (v > 1811) v = 1811;
  return (uint16_t)v;
}

/* A 16-byte packet carries seven channel words after its two header bytes.  The
 * channel id is 4 bits in 2048 mode and 6 bits in 1024 mode.  A valid packet has
 * at least four distinct ids; this also lets the parser resynchronise after a
 * dropped byte, and tells 1024 packets from 2048 packets. */
bool IdsOk(const uint8_t* p, bool hi) {
  bool seen[16] = {false};
  int valid = 0;
  for (int i = 0; i < 7; i++) {
    const uint16_t w = ((uint16_t)p[2 + i * 2] << 8) | p[3 + i * 2];
    const uint8_t id = hi ? (uint8_t)((w >> 11) & 0x0F) : (uint8_t)((w >> 10) & 0x3F);
    if (id >= DSM_MAX_CHANNELS) continue;
    if (seen[id]) return false;
    seen[id] = true;
    valid++;
  }
  return valid >= 4;
}

void Parse(dsm_state* s, const uint8_t* p, bool hi) {
  for (int i = 0; i < 7; i++) {
    const uint16_t w = ((uint16_t)p[2 + i * 2] << 8) | p[3 + i * 2];
    const uint8_t id = hi ? (uint8_t)((w >> 11) & 0x0F) : (uint8_t)((w >> 10) & 0x3F);
    const uint16_t pos = w & (hi ? 0x07FFu : 0x03FFu);
    if (id < DSM_MAX_CHANNELS) rawCh[id] = ToSbus(pos, hi);
  }

  /* Publish the satellite's physical channels 1..4 unchanged in ch[0..3].
   * A Spektrum satellite reports channel ids in the transmitter's own channel
   * order; pre-sorting them as TAER put an AETR transmitter's throttle onto
   * the elevator axis. RadioSettings::ch maps these raw channels to axes. */
  for (int i = 0; i < DSM_MAX_CHANNELS; i++) s->ch[i] = rawCh[i];

  /* The system byte is only present on internal remotes.  An external remote
   * (a satellite bound through a receiver) has two fades bytes instead, so
   * report the system only when the byte agrees with the detected resolution. */
  const uint8_t sys = p[1];
  if ((hi && (sys == 0x12 || sys == 0xA2 || sys == 0xB2)) || (!hi && sys == 0x01))
    s->system = sys;
  else
    s->system = 0;

  s->hi_res = hi;
  s->fades = hi ? (uint16_t)((p[0] << 8) | p[1]) : p[0];
  s->frames++;
  s->last_ms = millis();
  s->valid = true;
}
}  // namespace

void DsmBegin(int pin) {
  dsmPin = pin;
  Serial1.end();
  Serial1.setRxBufferSize(512);
  Serial1.begin(DSM_BAUD, SERIAL_8N1, dsmPin, -1);
  len = 0;
  for (int i = 0; i < DSM_MAX_CHANNELS; i++) rawCh[i] = 992;
  Serial.printf("[dsm] UART1 %u 8N1 on GPIO %d\n", (unsigned)DSM_BAUD, dsmPin);
}

bool DsmPoll(dsm_state* s) {
  bool got = false;
  s->polls++;

  for (;;) {
    // Read the UART buffer in chunks: per-byte HardwareSerial::read() goes
    // through the IDF UART driver once per byte and measured ~2.3 ms per
    // rendered frame, while a 16-byte chunk read is one driver call.
    while (len < (int)sizeof(buf)) {
      const int avail = Serial1.available();
      if (avail <= 0) break;
      int want = (int)sizeof(buf) - len;
      if (avail < want) want = avail;
      const int n = (int)Serial1.read(buf + len, (size_t)want);
      if (n <= 0) break;
      len += n;
      s->bytes += (uint32_t)n;
    }
    if (len < 16) break;

    /* Prefer a packet with a valid system byte at index 1.  This aligns the
     * 2048/11ms packets, which carry only four or five live channels each and
     * otherwise let a shifted window look valid. */
    int off = -1;
    bool hi = false;
    for (int k = 0; k + 16 <= len && k < 16; k++) {
      const uint8_t sys = buf[k + 1];
      if (sys == 0x12 || sys == 0xA2 || sys == 0xB2) {
        if (IdsOk(buf + k, true)) {
          off = k;
          hi = true;
          break;
        }
      } else if (sys == 0x01) {
        if (IdsOk(buf + k, false)) {
          off = k;
          hi = false;
          break;
        }
      }
    }
    if (off < 0) {
      /* No system byte: an external remote.  Use the channel IDs. */
      const bool ok1024 = IdsOk(buf, false);
      const bool ok2048 = IdsOk(buf, true);
      if (ok1024 || ok2048) {
        off = 0;
        if (ok2048 && !ok1024)
          hi = true;
        else if (ok1024 && !ok2048)
          hi = false;
        else
          hi = s->valid ? s->hi_res : false;
      }
    }
    if (off < 0) {
      memmove(buf, buf + 1, (size_t)(len - 1));
      len--;
      s->resync++;
      continue;
    }
    if (off) {
      memmove(buf, buf + off, (size_t)(len - off));
      len -= off;
    }

    Parse(s, buf, hi);
    memmove(buf, buf + 16, (size_t)(len - 16));
    len -= 16;
    got = true;
  }

  s->buflen = len;
  if (s->valid && (millis() - s->last_ms) >= 100) s->valid = false;
  return got;
}

void DsmDumpRaw(int ms) {
  if (ms < 1) ms = 100;
  uint8_t out[512];
  int n = 0;
  const uint32_t t0 = millis();
  while (millis() - t0 < (uint32_t)ms && n < (int)sizeof(out)) {
    while (Serial1.available() > 0 && n < (int)sizeof(out)) out[n++] = (uint8_t)Serial1.read();
  }
  Serial.printf("[dsm] raw %d bytes at %u baud:\n", n, (unsigned)DSM_BAUD);
  for (int i = 0; i < n; i++) {
    Serial.printf("%02X ", out[i]);
    if ((i & 15) == 15) Serial.println();
  }
  if (n & 15) Serial.println();
}

//------------------------------------------------------------------------------
void DsmBindBegin(dsm_bind* b, int pulses) {
  Serial1.end();
  pinMode(dsmPin, INPUT_PULLDOWN);
  DsmBindStart(b, pulses, millis());
  Serial.printf("[dsm] bind: %d pulses (%s)\n", b->pulses, DsmBindName(b->pulses));
  Serial.println("[dsm] unplug the satellite, then plug it back in");
}

bool DsmBindService(dsm_bind* b, dsm_state* s) {
  const int before = b->state;
  const bool high = digitalRead(dsmPin) == HIGH;
  const int action = DsmBindStep(b, millis(), high, s->frames);

  if (action == DSM_BIND_FIRE) {
    pinMode(dsmPin, OUTPUT);
    digitalWrite(dsmPin, HIGH);
    for (int i = 0; i < b->pulses; ++i) {
      digitalWrite(dsmPin, LOW);
      delayMicroseconds(120);
      digitalWrite(dsmPin, HIGH);
      delayMicroseconds(120);
    }
    pinMode(dsmPin, INPUT);
    b->uart_off = false;
    DsmBegin(dsmPin);
    Serial.printf("[dsm] power-up seen; %d pulses sent once; listening\n", b->pulses);
  } else if (b->state == DSM_BIND_FAILED && before != DSM_BIND_FAILED) {
    if (b->uart_off) {
      b->uart_off = false;
      DsmBegin(dsmPin);
      Serial.println("[dsm] bind timed out before the power cycle; UART listening again");
    } else {
      Serial.println("[dsm] bind: no frames in 30 s");
    }
  } else if (b->state == DSM_BIND_CANCELLED && b->uart_off) {
    b->uart_off = false;
    DsmBegin(dsmPin);
    Serial.println("[dsm] bind cancelled; UART listening again");
  } else if (b->state == DSM_BIND_DONE && before != DSM_BIND_DONE) {
    Serial.printf("[dsm] bind complete: %u frames, %s\n", (unsigned)b->frames_end,
                  DsmBindName(b->pulses));
  }
  return b->state != before;
}

void DsmBindAbort(dsm_bind* b) {
  DsmBindCancel(b, millis());
  if (b->uart_off) {
    b->uart_off = false;
    DsmBegin(dsmPin);
    Serial.println("[dsm] bind cancelled; UART listening again");
  }
}
