// Selectable gliders. The Weasel and the ASW15 are baked from PicaSim's own
// aeroplane definitions (tools/bake_picasim.py); Ridge and Micro are derived
// from the Weasel at startup by scaling span and mass, so there is no extra copy
// of the aerofoil data for them. Each plane also has a visual mesh baked from
// PicaSim's AC3D model (tools/bake_model.py).
#ifndef PICASIM_CONTENT_H
#define PICASIM_CONTENT_H

#include <stdint.h>

#include "sim/flight.h"

struct PlaneStyle {
  const char* name;
  float spanScale;  // wing span relative to the Weasel (1 for baked airframes)
  float massScale;  // mass relative to the Weasel (1 for baked airframes)
  float launchSpeed;
  // Elevator throw relative to the baked airframe (PicaSim has per-aeroplane
  // control throws too). 1 = as baked.
  float elevatorThrow;
  uint16_t wing, fuselage;
  float elevatorTrim;  // fixed stick-unit trim (Extra3D hands-off trim)
  // A fully baked airframe, or null for a Weasel variant scaled at startup.
  const GliderDef* bakedDef;
  uint8_t meshId;  // index into the baked visual meshes
};

// Baked visual meshes, one per airframe family.
enum PlaneMeshId {
  kMeshWeasel = 0,
  kMeshAsw,
  kMeshExtra3D,
  kMeshDiscus,
  kMeshPhase6,
  kMeshAhi,
  kMeshCount
};

// A baked AC3D mesh, in millimetres, body frame. Triangles carry their colour in
// column 3 and an upper/lower flag in column 4.
struct MeshView {
  const int16_t (*verts)[3];
  const uint16_t (*tris)[5];
  int vertCount;
  int triCount;
};

int PlaneCount();
const PlaneStyle& PlaneInfo(int index);
// Valid for the lifetime of the program; built on first use.
const GliderDef& PlaneDef(int index);
const MeshView& PlaneMesh(int index);
// True when a scenery may only be flown from the pilot's eye: a photofield is
// a photograph taken from one point, so the chase camera has nothing to show.
bool ViewLockedForScenery(int scenery);
// The selected plane's elevator throw, for Glider::SetElevatorScale.
float PlaneElevatorScale(int plane);
// True when the plane starts on the ground instead of being hand-launched:
// a powered model on a flat site has room to roll and take off. On glider
// slopes (and photo slopes) it still launches into the air.
bool GroundStartFor(int plane, int scenery);

#endif
