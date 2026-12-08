# Port notes: what is faithful, what is approximate

Technical record of the PicaSim -> CYD port. Formulas are ported from
PicaSim 1.9.0 (`source/PicaSim/AerofoilDefinition.cpp`, `Wing.cpp`,
`Environment.cpp`, `Framework/Helpers.h`, `Heightfield/HeightfieldGenerator.cpp`).

## Faithful ports

| PicaSim | Here | Notes |
| --- | --- | --- |
| `Transform` (row-vector `v*M`, stored transposed) | `math3d.h` | same stored layout and `A*B` meaning (apply A, then B) |
| `SetAxisAngle`, `ApplyRollPitchYawToRotationDegrees` | `math3d.h`, `bake_picasim.py` | transposed Rodrigues; Euler ZYX composition exactly as Bullet's `setEulerZYX` |
| Aerofoil graph construction (`AddStallRegion`, `AddMidRange`, `GetAerodynamicData`) | `bake_picasim.py` | sampled to 128 points instead of 512 (about 0.6 KB per aerofoil instead of 6 KB) |
| `GetGraphData` (AR correction, AoA remap, interpolation) | `flight.cpp` | exact |
| `GetFlightData` (CL blend in stall, Re/CDPower, induced/stalled/control drag, CM) | `flight.cpp` | exact formulas |
| `ApplyForces` (airflow, shadow, AoA, force point, directions, pitching moment, ground effect) | `flight.cpp` | engine and wing-wash terms omitted |
| `Wing::UpdatePrePhysics` control mixing, servo rate/clamp, flap -> CL/CD/CM/camber/angle | `flight.cpp` | slop angle omitted (zero on the Weasel) |
| `GetAirDensity` | `flight.cpp` | exact |
| Heightmap loading (`z = minZ + (maxZ-minZ)*val/65535`) | `bake_picasim.py` | downsampled 513x513 @5 m to 128x128 @10 m |

## Approximations and omissions

- **Rigid body**: a compact 6-DOF integrator instead of Bullet (semi-implicit
  Euler, body-frame inertia, gyroscopic term, orthonormalised rotation).
- **Inertia**: summed box inertias + parallel-axis about the computed CoM,
  rather than Bullet's `calculatePrincipalAxisTransform` (same inputs, no
  principal-axis diagonalisation - the full tensor is kept).
- **Wind**: constant wind + slope lift from the terrain gradient + light
  turbulence, instead of PicaSim's computed wind field, thermals and turbulence.
- **Ground contact**: crash-or-rest, instead of Bullet's heightfield contacts,
  wheels and crash shapes.
- **Terrain mesh**: a 4 m grid around the camera on the baked 10 m heightmap
  (bilinear), not PicaSim's LOD heightfield with geomorphing.
- **Rendering**: flat-shaded, z-buffered bands at 320x240 instead of OpenGL;
  no textures, shadows, particles or skybox.
- **Data**: Weasel only; the aeroplane is constructed from baked structs instead
  of tinyxml at runtime.

## Numbers

- Weasel: 0.324 kg, CoM (-0.014, 0, 0.017) m, inertia diag 0.0137 / 0.0043 /
  0.0177 kg m^2, 14 aerodynamic panels, 4 aerofoil definitions.
- Firmware: ~373 KB flash, ~123 KB static RAM (of 327 KB) on the CYD build.
- PC flight test: 11.6 s slope flight before terrain contact, 9-16 m/s,
  symmetric elevator response.
