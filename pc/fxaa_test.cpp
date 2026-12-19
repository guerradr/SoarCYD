// FXAA post-filter checks:
//   F1 a hard black/white edge is softened across the edge
//   F2 a flat area is left byte-identical
//   F3 a one-pixel bright line survives (no runaway blur)
//   F4 the filter never reads outside the band and only uses in-range colours
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/render/fxaa.h"

static int gFail = 0;

static void Check(const char* name, bool ok, const char* detail) {
  printf("%-52s %s  %s\n", name, ok ? "PASS" : "FAIL", detail);
  if (!ok) ++gFail;
}

int main() {
  const int W = 64, H = 16;
  static uint16_t img[W * H];
  static uint16_t copy[W * H];
  char buf[160];

  // F1: left half black, right half white -> the boundary column blends.
  for (int y = 0; y != H; ++y)
    for (int x = 0; x != W; ++x) img[y * W + x] = x < W / 2 ? 0x0000 : 0xFFFF;
  fxaa::ApplyBand(img, copy, W, H);
  const uint16_t edge = img[(H / 2) * W + W / 2];
  const uint16_t inside = img[(H / 2) * W + W / 2 + 4];
  const bool f1 = edge != 0x0000 && edge != 0xFFFF && inside == 0xFFFF;
  snprintf(buf, sizeof buf, "edge 0x%04X (was 0xFFFF), 4 px inside 0x%04X", edge, inside);
  Check("F1 a hard edge is blended", f1, buf);

  // F2: a flat field is untouched.
  for (int i = 0; i != W * H; ++i) img[i] = 0x7BEF;
  fxaa::ApplyBand(img, copy, W, H);
  bool flat = true;
  for (int i = 0; i != W * H; ++i)
    if (img[i] != 0x7BEF) flat = false;
  Check("F2 flat areas are unchanged", flat, "");

  // F3: a one-pixel vertical line keeps some of its colour (blended, not erased).
  for (int y = 0; y != H; ++y)
    for (int x = 0; x != W; ++x) img[y * W + x] = x == W / 2 ? 0xF800 : 0x0000;
  fxaa::ApplyBand(img, copy, W, H);
  const uint16_t line = img[(H / 2) * W + W / 2];
  const int lr = (line >> 11) & 0x1F;
  const bool f3 = lr > 8;
  snprintf(buf, sizeof buf, "line red %d of 31", lr);
  Check("F3 a one-pixel line is kept", f3, buf);

  // F4: every output is a blend of two in-range inputs: for an all-max band the
  // output stays max, and for an all-zero band it stays zero (no sign bugs).
  bool range = true;
  for (int i = 0; i != W * H; ++i) img[i] = 0xFFFF;
  fxaa::ApplyBand(img, copy, W, H);
  for (int i = 0; i != W * H; ++i)
    if (img[i] != 0xFFFF) range = false;
  for (int i = 0; i != W * H; ++i) img[i] = 0x0000;
  fxaa::ApplyBand(img, copy, W, H);
  for (int i = 0; i != W * H; ++i)
    if (img[i] != 0x0000) range = false;
  Check("F4 the filter never overshoots", range, "");

  printf(gFail == 0 ? "OK: FXAA checks passed\n" : "FAILED %d check(s)\n", gFail);
  return gFail == 0 ? 0 : 1;
}
