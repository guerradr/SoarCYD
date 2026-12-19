#include <stdio.h>
#include <stdlib.h>
#include "../src/data/ds_panorama.h"
int main() {
  const int W = pica_ds_photo::kPanW, H = pica_ds_photo::kPanH;
  auto diff = [](uint8_t a, uint8_t b) {
    const uint16_t ca = pica_ds_photo::kPalette[a], cb = pica_ds_photo::kPalette[b];
    const int ar = (ca >> 11) & 31, ag = (ca >> 5) & 63, ab = ca & 31;
    const int br = (cb >> 11) & 31, bg = (cb >> 5) & 63, bb = cb & 31;
    return abs(ar - br) * 2 + abs(ag - bg) + abs(ab - bb) * 2;
  };
  int hist[10] = {0};
  for (int a = 0; a != W; ++a) {
    int d = diff(pica_ds_photo::kCells[0][a], pica_ds_photo::kCells[H - 1][a]);
    hist[d / 32 > 9 ? 9 : d / 32]++;
  }
  for (int i = 0; i != 10; ++i) printf("%3d..%3d: %d\n", i * 32, i * 32 + 31, hist[i]);
  for (int a = 0; a < W; a += 64) {
    const uint8_t t = pica_ds_photo::kCells[0][a], b = pica_ds_photo::kCells[H - 1][a];
    printf("az %3d: top %3d %04x  bottom %3d %04x  diff %d\n", a, t, pica_ds_photo::kPalette[t],
           b, pica_ds_photo::kPalette[b], diff(t, b));
  }
  return 0;
}
