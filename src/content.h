// Selectable gliders. The baked Weasel table is the reference; the other two
// are derived from it at startup by scaling span and mass, so there is no
// second copy of the aerofoil data in flash.
#ifndef PICASIM_CONTENT_H
#define PICASIM_CONTENT_H

#include "sim/flight.h"

struct PlaneStyle {
  const char* name;
  float spanScale;  // wing span relative to the Weasel
  float massScale;  // mass relative to the Weasel
  float launchSpeed;
  uint16_t wing, fuselage;
};

int PlaneCount();
const PlaneStyle& PlaneInfo(int index);
// Valid for the lifetime of the program; built on first use.
const GliderDef& PlaneDef(int index);

#endif
