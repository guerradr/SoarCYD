// Data types shared by the generated PicaSim glider tables and the flight model.
#ifndef PICASIM_GLIDER_TYPES_H
#define PICASIM_GLIDER_TYPES_H

#include <stdint.h>

#include "../math3d.h"

#define GRAPH_N 128
#define AERO_CHANNELS 7

// One aerofoil: parameters from the XML plus the sampled CL/flying/drag graph.
struct GAerofoilDef {
  float liftPosFwd, liftPosRev;
  float CDFlying, CDStalled, CM0, CMPerDeg, refRe, minReFrac, CDPower;
  float graph[GRAPH_N][3];  // CL, flying, turbulentDrag
};

// One aerodynamic panel (a section of a wing).
struct GPanelDef {
  Transform offset;  // panel transform relative to the body (CoM frame)
  float chord, span, area;
  float aspectRatio, spanEfficiency, controlHalfSpeed;
  uint8_t aerofoil;
  float groundEffectSpan;
  float CLPerDegree, CDPerDegree, CMPerDegree, degreesPerControl, flapFraction, trimControl,
      controlRate;
  float controlClamp;
  float ctrlPer[AERO_CHANNELS], ctrlAbs[AERO_CHANNELS], ctrlDiff[AERO_CHANNELS],
      ctrlExp[AERO_CHANNELS];
  Vec3 shadow;  // shadow direction in the panel frame
};

struct GFuselageDef {
  Transform tm;
  Vec3 extents;
  Vec3 CD;
  float mass;
};

// One powered propeller (PicaSim PropellerEngine). maxTorque == 0 disables it,
// leaving every glider's physics unchanged.
struct GEngineDef {
  float maxTorque, maxOmega, minOmega, frictionTorque;
  float radius, pitch, bladeChord, inertia;
  float cl0, clPerDegree, cd0, cdInduced, stallAngleDeg;
  float aeroTorqueScale, diskAreaScale;
  float controlRate, controlExp;
  Vec3 position;  // engine centre relative to the CoM, body frame
  uint8_t numBlades, controlChannel;
};

struct GliderDef {
  const char* name;
  float mass;
  uint8_t numPanels, numAerofoils;
  // Inertia tensor in body axes: xx, yy, zz, xy, xz, yz (kg m^2).
  float inertia[6];
  float invInertia[6];
  const GPanelDef* panels;
  const GAerofoilDef* aerofoils;
  const GFuselageDef* fuselages;
  uint8_t numFuselages;
  float launchSpeed, launchAngleUp, launchUp, launchForwards, launchLeft, dragScale;
  GEngineDef engine;
  // Fixed elevator trim in stick units, applied before the pilot's elevator
  // channel (the 3D aerobatic Extra needs a little nose-up trim hands-off).
  float elevatorTrim;
};

#endif
