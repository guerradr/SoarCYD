#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/sim/flight.h"
int main() {
  const GliderDef& d = PlaneDef(0);
  float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f, minZ = 1e9f, maxZ = -1e9f;
  for (int i = 0; i != d.numPanels; ++i) {
    const GPanelDef& p = d.panels[i];
    const float half = p.span * 0.5f;
    minX = fminf(minX, p.offset.t.x - p.chord * 0.5f);
    maxX = fmaxf(maxX, p.offset.t.x + p.chord * 0.5f);
    minY = fminf(minY, p.offset.t.y - half);
    maxY = fmaxf(maxY, p.offset.t.y + half);
    minZ = fminf(minZ, p.offset.t.z - 0.02f);
    maxZ = fmaxf(maxZ, p.offset.t.z + 0.02f);
  }
  for (int i = 0; i != d.numFuselages; ++i) {
    const GFuselageDef& f = d.fuselages[i];
    minX = fminf(minX, f.tm.t.x - f.extents.x * 0.5f);
    maxX = fmaxf(maxX, f.tm.t.x + f.extents.x * 0.5f);
    maxZ = fmaxf(maxZ, f.tm.t.z + f.extents.z * 0.5f);
  }
  printf("physics: x %.3f..%.3f (len %.3f) y %.3f..%.3f (span %.3f) z %.3f..%.3f (h %.3f)\n",
         minX, maxX, maxX - minX, minY, maxY, maxY - minY, minZ, maxZ, maxZ - minZ);
  printf("panels %d, fuselages %d, mass %.3f\n", d.numPanels, d.numFuselages, d.mass);
  return 0;
}
