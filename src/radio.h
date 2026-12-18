// Radio setup: which RC channel feeds which axis, whether an axis is inverted,
// and the centre trim. Ported from the owner's StickTime CYD port
// (StickTime/src/main.cpp: axisCh / axisInv / axisTrim), where the same three
// things are only reachable over the serial console.
//
// Axis order matches the model's channel array:
//   0 = aileron, 1 = elevator, 2 = rudder, 3 = throttle
// Radio channels are physical transmitter channels 1..4 (zero-based 0..3) as
// received from the satellite or S.Bus. The channel-order preset maps them to
// the axes:
//   AETR: AIL <- 1, ELE <- 2, RUD <- 4, THR <- 3   (0, 1, 3, 2)
//   TAER: AIL <- 2, ELE <- 3, RUD <- 4, THR <- 1   (1, 2, 3, 0)
//   RETA: AIL <- 4, ELE <- 2, RUD <- 1, THR <- 3   (3, 1, 0, 2)
//   CUSTOM: any individual channel mapping
// The default is TAER: that is what the old satellite pre-sort + default map
// effectively gave a TAER transmitter, and legacy NVS settings are migrated so
// their effective behaviour does not change.
#ifndef PICASIM_RADIO_H
#define PICASIM_RADIO_H

#include <stdint.h>

enum RadioOrder : uint8_t {
  kRadioOrderAETR = 0,
  kRadioOrderTAER = 1,
  kRadioOrderRETA = 2,
  kRadioOrderCustom = 3,
  kRadioOrderCount = 4,
};

struct RadioSettings {
  uint8_t ch[4] = {1, 2, 3, 0};
  uint8_t order = kRadioOrderTAER;
  // Elevator inverted by default: this transmitter's elevator channel reads the
  // other way round, which is why the fixed mapping felt inverted.
  uint8_t inv[4] = {0, 1, 0, 0};
  int16_t trim[4] = {0, 0, 0, 0};
};

// The preset channel table, or null for CUSTOM (which keeps its own ch[]).
inline const uint8_t* RadioPresetChannels(uint8_t order) {
  static const uint8_t kPreset[3][4] = {
      {0, 1, 3, 2},  // AETR
      {1, 2, 3, 0},  // TAER
      {3, 1, 0, 2},  // RETA
  };
  return order < 3 ? kPreset[order] : nullptr;
}

inline const char* RadioOrderName(uint8_t order) {
  static const char* const kNames[4] = {"AETR", "TAER", "RETA", "CUSTOM"};
  return kNames[order < kRadioOrderCount ? order : kRadioOrderCustom];
}

// Select a preset. Choosing a named preset replaces ch[] with its table;
// choosing CUSTOM keeps the current channels for individual editing.
inline void RadioSetOrder(RadioSettings& r, uint8_t order) {
  if (order >= kRadioOrderCount) order = kRadioOrderCustom;
  r.order = order;
  const uint8_t* p = RadioPresetChannels(order);
  if (p) {
    for (int i = 0; i != 4; ++i) r.ch[i] = p[i];
  }
}

// Returns the named preset matching ch[], or CUSTOM.
inline uint8_t RadioChannelsPreset(const uint8_t ch[4]) {
  for (uint8_t p = 0; p < 3; ++p) {
    const uint8_t* t = RadioPresetChannels(p);
    bool same = true;
    for (int i = 0; i != 4; ++i)
      if ((ch[i] & 3) != t[i]) same = false;
    if (same) return p;
  }
  return kRadioOrderCustom;
}

// Editing one axis channel switches the mapping to CUSTOM.
inline void RadioEditChannel(RadioSettings& r, int axis, uint8_t channel) {
  if (axis < 0 || axis > 3) return;
  r.ch[axis] = (uint8_t)(channel & 3);
  r.order = kRadioOrderCustom;
}

// Legacy (pre-v0.38) storage held ch[] as indices into the old satellite
// decoder's pre-sorted array: dsm.ch = {raw1, raw2, raw0, raw3}. The effective
// physical channel was therefore kLegacyToRaw[legacyCh[axis]], with
// kLegacyToRaw = {1, 2, 0, 3}. Migrating legacy m0..m3 through this table
// preserves their effective behaviour (legacy default {0,1,3,2} -> TAER).
inline void RadioMigrateLegacyChannels(const uint8_t legacy[4], uint8_t* orderOut,
                                       uint8_t rawOut[4]) {
  static const uint8_t kLegacyToRaw[4] = {1, 2, 0, 3};
  for (int i = 0; i != 4; ++i) rawOut[i] = kLegacyToRaw[legacy[i] & 3];
  if (orderOut) *orderOut = RadioChannelsPreset(rawOut);
}

// One axis in -1024..1024, from channels already mapped to -1024..1024
// (the S.Bus mapping does that). Invert, then remove the centre trim, then
// clamp. Throttle is never trimmed, exactly as in StickTime.
inline int RadioAxis(const RadioSettings& r, int axis, const int mapped[4]) {
  if (axis < 0 || axis > 3) return 0;
  const uint8_t c = r.ch[axis] & 3;
  int v = mapped[c];
  if (r.inv[axis]) v = -v;
  if (axis != 3) v -= r.trim[axis];
  if (v < -1024) v = -1024;
  if (v > 1024) v = 1024;
  return v;
}

// Captures the current stick positions as centres. Only the three stick axes:
// a throttle is never centred.
inline void RadioCaptureTrim(RadioSettings& r, const int mapped[4]) {
  for (int i = 0; i != 3; ++i) {
    int v = mapped[r.ch[i] & 3];
    if (r.inv[i]) v = -v;
    r.trim[i] = (int16_t)v;
  }
}

#endif
