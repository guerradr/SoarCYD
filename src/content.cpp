#include "content.h"

#include "data/asw_data.h"
#include "data/asw_model.h"
#include "data/extra3d_data.h"
#include "data/extra3d_model.h"
#include "data/glider_data.h"
#include "data/weasel_model.h"
#include "render/renderer.h"
#include "terrain.h"

namespace {
using glider_data_ns::kWeasel;
using asw_data_ns::kAsw;
using extra3d_data_ns::kExtra3D;

const PlaneStyle kPlanes[] = {
    {"Weasel", 1.00f, 1.00f, 10.0f, 1.0f, RGB565(235, 235, 230), RGB565(150, 150, 155),
     0.0f},
    // The heavy, long-span Ridge porpoises after a soft throw and needs 12 m/s
    // or more on every site (measured sweep, 20 s, 6 m/s wind). 13 leaves margin.
    {"Ridge", 1.60f, 1.90f, 13.0f, 1.0f, RGB565(250, 215, 70), RGB565(85, 85, 95), 0.0f},
    {"Micro", 0.62f, 0.55f, 9.0f, 1.0f, RGB565(120, 210, 255), RGB565(70, 80, 90), 0.0f},
    // Scale sailplane, baked from PicaSim's ASW15: 5 m span, 9.3 kg. Measured
    // (pc/asw_probe.cpp) it trims at 24-26 m/s and a throw below 13 m/s cannot
    // fly it, so 16 gives it a real hand launch with margin. Its full-stick
    // pitch rate was measured at 65 deg/s against 140-220 for the slope soarers
    // (pc/ele_probe3.cpp), so the elevator throw is raised to put the 9 kg
    // sailplane back in the pack.
    {"ASW15", 1.00f, 1.00f, 16.0f, 1.8f, RGB565(245, 245, 250), RGB565(200, 60, 60), 0.0f},
    // PicaSim's Extra3DLarge: the first powered model (Extra3D.ac graphics,
    // NACA0015 wing and tail, 2.09 kg, 1.5 m span). The 0.35 N m / 18000 rpm
    // PropellerEngine data is baked into its GliderDef; 12 m/s is a firm hand
    // launch and leaves the prop to accelerate it.
    {"Extra3D", 1.00f, 1.00f, 12.0f, 1.0f, RGB565(240, 130, 40),
     RGB565(210, 210, 215), -0.07f},
};
const int kPlaneCount = (int)(sizeof(kPlanes) / sizeof(kPlanes[0]));
const int kAswIndex = 3;
const int kExtraIndex = 4;

// Only the scaled Weasel variants need built panel storage. The ASW15 and
// Extra3DLarge use their own baked definitions in flash.
GPanelDef sPanels[kPlaneCount][14];  // the Weasel has 14; variants keep them
GliderDef sDefs[kPlaneCount];
bool sBuilt = false;

// One mesh per plane: Weasel variants share the baked Weasel mesh, while the
// ASW15 and Extra3D use their own baked meshes.
MeshView sMeshes[kPlaneCount];

// Inverse of a symmetric 3x3 given as xx, yy, zz, xy, xz, yz.
void InvertInertia(const float in[6], float out[6]) {
  const float a = in[0], d = in[1], f = in[2];
  const float b = in[3], c = in[4], e = in[5];
  const float det = a * (d * f - e * e) - b * (b * f - e * c) + c * (b * e - d * c);
  if (fabsf(det) < 1e-9f) {
    for (int i = 0; i != 6; ++i) out[i] = in[i];
    return;
  }
  const float inv = 1.0f / det;
  out[0] = (d * f - e * e) * inv;  // xx
  out[1] = (a * f - c * c) * inv;  // yy
  out[2] = (a * d - b * b) * inv;  // zz
  out[3] = (c * e - b * f) * inv;  // xy
  out[4] = (b * e - c * d) * inv;  // xz
  out[5] = (b * c - a * e) * inv;  // yz
}

void Build() {
  if (sBuilt) return;
  sBuilt = true;

  const MeshView weaselMesh{kWeaselModelVerts, kWeaselModelTris, kWeaselModelVertCount,
                            kWeaselModelTriCount};
  const MeshView aswMesh{kAswModelVerts, kAswModelTris, kAswModelVertCount, kAswModelTriCount};
  const MeshView extraMesh{kExtra3DModelVerts, kExtra3DModelTris, kExtra3DModelVertCount,
                           kExtra3DModelTriCount};
  for (int i = 0; i != kPlaneCount; ++i)
    sMeshes[i] = i == kAswIndex ? aswMesh : (i == kExtraIndex ? extraMesh : weaselMesh);

  for (int i = 0; i != kPlaneCount; ++i) {
    const PlaneStyle& ps = kPlanes[i];
    if (i == kAswIndex) {
      // A real baked airframe, not a Weasel variant.
      sDefs[i] = kAsw;
      sDefs[i].name = ps.name;
      sDefs[i].launchSpeed = ps.launchSpeed;
      sDefs[i].elevatorTrim = ps.elevatorTrim;
      continue;
    }
    if (i == kExtraIndex) {
      // Powered Extra3DLarge, baked with its PropellerEngine definition.
      sDefs[i] = kExtra3D;
      sDefs[i].name = ps.name;
      sDefs[i].launchSpeed = ps.launchSpeed;
      sDefs[i].elevatorTrim = ps.elevatorTrim;
      continue;
    }
    sDefs[i] = kWeasel;
    sDefs[i].name = ps.name;
    sDefs[i].elevatorTrim = ps.elevatorTrim;
    if (i == 0) continue;  // reference glider: use the baked tables unchanged

    const int n = kWeasel.numPanels;
    for (int j = 0; j != n; ++j) {
      sPanels[i][j] = kWeasel.panels[j];
      GPanelDef& p = sPanels[i][j];
      p.offset.t.y *= ps.spanScale;  // panels are laid out along the span
      p.span *= ps.spanScale;
      p.area *= ps.spanScale;        // chord unchanged, so area follows span
      p.aspectRatio *= ps.spanScale;
    }
    sDefs[i].panels = sPanels[i];
    sDefs[i].launchSpeed = ps.launchSpeed;
    sDefs[i].mass = kWeasel.mass * ps.massScale;
    // Inertia grows with mass and with the square of the span; recompute the
    // inverse rather than scaling it (Init reads invInertia directly).
    float inertia[6];
    for (int k = 0; k != 6; ++k)
      inertia[k] = kWeasel.inertia[k] * ps.massScale * ps.spanScale * ps.spanScale;
    for (int k = 0; k != 6; ++k) sDefs[i].inertia[k] = inertia[k];
    InvertInertia(inertia, sDefs[i].invInertia);
  }
}
}  // namespace

int PlaneCount() { return kPlaneCount; }

// The selected plane's elevator throw, for Glider::SetElevatorScale.
float PlaneElevatorScale(int plane) { return PlaneInfo(plane).elevatorThrow; }

bool ViewLockedForScenery(int scenery) {
  if (scenery < 0 || scenery >= Terrain::kStyleCount) return false;
  return Terrain::StyleAt(scenery).pilotOnly;
}

const PlaneStyle& PlaneInfo(int index) {
  Build();
  return kPlanes[ClampToRange(index, 0, kPlaneCount - 1)];
}

const GliderDef& PlaneDef(int index) {
  Build();
  return sDefs[ClampToRange(index, 0, kPlaneCount - 1)];
}

const MeshView& PlaneMesh(int index) {
  Build();
  return sMeshes[ClampToRange(index, 0, kPlaneCount - 1)];
}
