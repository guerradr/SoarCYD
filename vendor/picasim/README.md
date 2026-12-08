# Vendored PicaSim data

Copied from [Rowlhouse/PicaSim](https://github.com/Rowlhouse/PicaSim) at commit
`c4ceaa0` (v1.9.0, 2026-12-05), licence PolyForm Noncommercial 1.0.0 - see
`LICENSE.txt`.

Only what the CYD port needs:

- `data/SystemData/Aeroplanes/Weasel/Aeroplane.xml` (+ `Weasel.ac`, not used yet)
- `data/SystemData/Aerofoils/{Reflex/HS130,Symmetric/NACA0015,NACA0009,NACA0006}.xml`
- `data/SystemData/Panoramas/Meadow/Meadow.raw` + `Panorama.xml`

The source tree is not vendored: the port re-implements the flight model in
`src/sim/flight.cpp`, following those PicaSim sources. A local clone for study
lives outside this repository.
