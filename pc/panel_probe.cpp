#include <stdio.h>
#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/sim/glider_types.h"
int main() {
  for (int pp = 0; pp != PlaneCount(); ++pp) {
    const GliderDef& d = PlaneDef(pp);
    printf("--- %s ---\n", PlaneInfo(pp).name);
    for (int i = 0; i != d.numPanels; ++i) {
      const GPanelDef& p = d.panels[i];
      if (p.ctrlPer[1] == 0.0f && p.ctrlAbs[1] == 0.0f) continue;
      printf("  panel %2d area %7.4f ctrlPer[ELE] %+.2f rate %6.2f clamp %.2f deg/C %5.2f CM/d %+.4f\n",
             i, p.area, p.ctrlPer[1], p.controlRate, p.controlClamp, p.degreesPerControl, p.CMPerDegree);
    }
  }
  return 0;
}
