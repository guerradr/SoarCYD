# Handover: the ground rendering problem on the CYD

For the next planning stage. Everything below was measured or read from the
sources named; "user reports" are the owner's observations on the real panel,
which no tool on this machine could verify.

## 1. The problem

On the connected CYD the owner reports, in this order:

> "I still not see consistent ground slope. I can only see rhombus and triangle
> shapes in green color. They do not match together so display a solid ground
> slope. It's impossible to know where is up and down and when the plane is near
> or far away from the terrain with what the display renders."

> "still not fixed - the screen shows now more green artifacts but still no
> solid ground."

> "the ground looks still fragmented but is now a bit more distinguishable.
> The self test with T look the same for 80 or 40mhz."

So: the terrain reads as disconnected rhombi/triangles rather than a surface,
and there is no clear depth/up-down cue.

## 2. What the current build does

- Board: CYD2USB, ESP32-WROOM-32, no PSRAM, 4 MB flash. Display ST7789
  320x240 over SPI (80 MHz until v0.10, **40 MHz from v0.11**), touch XPT2046.
- The terrain is PicaSim's Mountains heightmap, 128x128 samples at 10 m,
  drawn as a square grid of 25x25 vertices (4 m mesh step, 1152 triangles)
  centred on the glider, radius 120 m, plus distance fog.
- The renderer draws into 15 horizontal bands of 16 rows with a 16-bit depth
  buffer, pushes each band with `TFT_eSPI::pushImage`. No full framebuffer.
- Shading went from flat-per-quad (v0.8) to Gouraud per-vertex colours (v0.10).
- Chase camera follows heading only with a fixed 15 degree down tilt (v0.9).

## 3. Verified facts (with how they were verified)

| Fact | Evidence |
| --- | --- |
| The firmware builds for both envs | `pio run -e cyd2usb` and `cyd2usb_release`, exit 0 |
| The board runs the committed build | `esptool verify_flash 0x10000 firmware.bin` -> "verify OK (digest matched)" |
| The flight model is stable | PC test: 20 s glide, 9-16 m/s, symmetric elevator response, no NaN |
| The board runs: ~20 fps, ~245 KB free heap | serial log `fps 20 ... heap 246652` |
| No triangles are dropped or lost now | serial log `tris ~780 cl 0 drop 0 verts 749` |
| The band buffers are continuous terrain | 10+ frames dumped from the board over serial and inspected (see `pc/device_series*.png`, `pc/ho_frame.png`); 1:1 4x zoom (`pc/ho_zoom.png`) also continuous |
| Enclosed sky-coloured "hole" pixels in a dumped frame | 39 (edge pixels; no large cracks) |
| DSM2 input works | channel values change with TX sticks in the serial log |
| Solid-colour self test (`T`, direct TFT_eSPI, no renderer) | user reports it looks the same at 40 and 80 MHz - ambiguous: not stated whether clean or garbled |

## 4. The core contradiction

The exact RGB565 buffers that are pushed to the panel look like a continuous
slope when dumped over serial and inspected. The owner still sees fragments on
the panel. Possible explanations, in order of how well they fit the evidence:

1. **Scale/perception gap in the check.** The dumps are inspected as 320x240
   images (often scaled down in the viewer); the panel is physically small and
   viewed closely. Defects of 1-2 px or low-contrast facet boundaries would be
   obvious to the owner but invisible in the dump review. The zoom check made
   this less likely for cracks, but not for motion/temporal effects.
2. **The terrain grid re-centres and pops.** The grid is centred on the glider
   and shifts by whole 10 m cells as it moves (~every 0.5 s at 20 m/s), while
   each cell is large on screen. This makes the surface visibly shuffle, which
   reads as "shapes that do not match together".
3. **The terrain edge sawtooth.** The 120 m grid ends in a jagged silhouette of
   large rhombi against the sky; fog is capped at 85% so the edge stays visible.
   That is literally "rhombus shapes in green that do not match together", and
   it destroys the horizon cue (up/down).
4. **Cracks between triangles.** Floating-point edge tests can disagree between
   two triangles sharing an edge. Measured: 39 enclosed sky-coloured pixels in
   one frame; not enough to explain the owner's description on its own, but a
   top-left fill rule would remove them.
5. **The pushImage path differs from fillScreen.** The `T` self test uses
   `fillScreen` (one big contiguous write per colour); the game uses 15
   `pushImage` calls per frame with DMA. If the self test is clean, the panel
   itself is fine and a DMA/stride issue in the banded push would remain - but
   HUD text (also pushed in bands) is reported readable, which argues against
   it.
6. **Colour-space mismatch** (BGR/inversion): would change colours, not shapes;
   the owner says the sky looks right, so this is unlikely.

## 5. Photo evidence (added after the owner supplied photos)

The owner photographed the running panel: 10 photos in `fotos/` (JPEG). Two were examined in detail:

- `1796746101522.jpg`: bright upper half, large brown lower half - consistent with sky above and the terrain mass below.
- `1796746101561.jpg`: a dark band at the top, pale blue sky with the white glider silhouette clearly visible in the middle, brown terrain at the bottom, and small HUD marks.

What this shows:

- The panel IS rendering a coherent scene (sky, glider, ground), not garbage. So the fragmentation the owner reports is likely at the level of individual terrain facets and/or weak contrast, not a broken display path.
- The photos are heavily exposed and blurry, so a pixel-level comparison with the serial frame dumps was not possible. The panel also looks brighter/paler than the dumped RGB565 values, which may be camera exposure, a colour-order/inversion setting, or backlight.

Still open, and worth checking first in the next stage:

- Compare a fresh photo, taken straight-on and unzoomed, with `frame_dump.py` output at the same moment (the dump includes the HUD, so alignment is possible).
- Judge the facet contrast on the panel at 1:1: if the ground still reads as disconnected rhombi while the dump is smooth, the remaining suspects are the panel push path and the checker-like brightness spread of adjacent 10 m cells.

## 6. Suggested next tests (for the planning stage)

- Increase the dump fidelity: analyse at 1:1 with region statistics (done
  partly), or stream a *known synthetic image* (e.g., a gradient + grid) through
  both the renderer and `pushImage`, and compare the panel against a printed
  reference the owner can confirm.
- Photograph the panel (the owner has a phone) and compare the photo with the
  dumped frame - this directly closes the perception gap and is the single most
  informative next step.
- Temporally stable terrain: anchor the terrain grid in world space (don't
  re-centre per frame), or fade/re-centre with hysteresis, and see if the
  "fragmentation" changes.
- Hide the terrain edge: fog to 100% at the edge, or add a horizon skirt
  (a ring of flat geometry at the edge height), or raise the radius with LOD.
- Implement the top-left fill rule (watertight rasterisation) to eliminate
  seams by construction.
- Optional A/B helpers: a debug mode that draws the terrain wireframe, or
  per-triangle random colours, so the owner can tell "geometry is complete but
  shading is patchy" from "geometry has holes".

## 6. Tools and how to reproduce the evidence

All from the project root, with the CYD on COM5:

```powershell
tools\check_fast.ps1                     # CYD firmware build
pio run -e cyd2usb -t upload              # flash
powershell -File tools\serial_capture.ps1 -Seconds 10
python tools\frame_dump.py COM5 pc\frame.png 2      # one frame, 2 s after boot
python tools\frame_series.py COM5 6 1.5 pc\series.png  # contact sheet
python tools\bake_picasim.py Weasel      # regenerate src/data/*.h
```

`D` on the serial console dumps one rendered frame; `R` relaunches; `T` runs
the display self test.

## 7. Code map

| File | Role |
| --- | --- |
| `src/render/renderer.{h,cpp}` | banded rasteriser (z-buffer, near clip, overlays) |
| `src/terrain.{h,cpp}` | heightmap sampling and grid mesh drawing |
| `src/render/glider_view.cpp` | glider + shadow drawing |
| `src/sim/flight.{h,cpp}` | PicaSim aerofoil model port + rigid body |
| `src/main.cpp` | CYD host: camera, HUD, input, serial commands |
| `src/data/glider_data.h`, `terrain_data.h` | generated from PicaSim data |
| `pc/native_main.cpp`, `pc/fly_test.cpp` | PC checks (Zig compiler) |

## 8. Constraints for any new plan

- ESP32-WROOM-32: 520 KB SRAM, no PSRAM. Static DRAM (`dram0_0_seg`) is nearly
  full - the last change overflowed it by 168 B and by 7 KB, so new static
  buffers need to replace others. ~245 KB of heap is free at runtime.
- ST7789 at 320x240 over SPI: a full frame is 150 KB, ~15 ms of SPI at 80 MHz,
  ~30 ms at 40 MHz. ~20 fps measured.
- Keep the proven TFT_eSPI pin/colour setup from the StickTime CYD port.

## 9. v0.13 / v0.14 outcome (after this handover)

The hypotheses ranked in section 4 were attacked in order:

- World-anchored terrain grid (snapped to the heightmap lattice) - stops the
  per-frame swimming (`v0.13`).
- Conservative (watertight) rasterisation with an epsilon edge test - no 1 px
  cracks by construction (`v0.13`).
- Smoother normals (+-2-cell stencil), contour bands every 10 m, stronger
  hillshade (`v0.13`).
- Two-level LOD mesh: 5 m cells to +-40 m, 20 m cells to +-180 m, same vertex
  and triangle budget as before (`v0.14`).
- Ground backdrop: everything below the horizon row is filled with ground haze
  instead of sky - looking down a valley previously showed sky under the
  horizon (`v0.14`).
- Flat horizon ring: the outer mesh ring is levelled to its average height, so
  the terrain silhouette is a horizontal line (`v0.14`).
- Fog now goes to a grey-green ground haze (not sky), capped at 0.55 (`v0.14`).
- Palette reworked to richer greens/browns for the small panel (`v0.14`).

Debug modes on the serial console: `W` = wireframe, `G` = per-cell checker.
Measured after `v0.14`: 20 fps, heap 246644, `drop 0`, 774 vertices.
Still open: whether the panel now reads as a solid slope - that needs the
owner's eyes on the real display.

## 10. v0.15: the mesh ground was replaced

The owner still saw "rhombus/triangle shapes" after v0.14. Zoomed dumps showed
the cause: a triangle mesh with per-vertex colours has a gradient discontinuity
at every edge, so every quad reads as two shards - inherent to the mesh, not a
bug. The ground is now a **column heightfield raycaster** (`v0.15`):

- For each of the 320 columns, march the ground ray near to far, sampling the
  heightmap bilinearly; when a sample projects above the highest row drawn so
  far, draw a vertical span. Solid by construction - no triangles, no seams,
  no LOD boundary, no contour aliasing. Hills occlude valleys via the span
  painter; span depth is written so the glider still composites correctly.
- Band rendering now runs bottom-to-top (the march needs it); the frame dump
  captures by count and the dump tools reassemble bands in reverse order.
- The mesh, its LOD grids and the vertex/index arrays are gone: 2 KB more heap
  (248700), terrain costs 0 triangles / 0 vertices; the glider's 182 triangles
  are all that remain. 20 fps measured, `drop 0`.
- Kept: horizon-row ground backdrop, haze palette, debug commands.

Remaining open item is still visual: how the panel reads at 1:1. The
raycaster's spans give a classic voxel-look terrain; if stripes are still too
strong, the next lever is sub-sample span-boundary refinement (bisect the
height crossing) - cost, not structure.

## 11. v0.16 / v0.17: the shard saga is CLOSED (root cause found)

The "rhombus/triangle shards" seen from v0.8 to v0.15 were never terrain,
banding, shading or the display path. They were a **rasteriser bug** in
`Renderer::RasteriseTriangle`: the per-pixel x step was `+e0dx` for all three
edge functions instead of `-e0dy`. Every triangle whose edges were not near 45
degrees was sheared. Small glider triangles looked tolerable; the huge terrain
triangles did not - which is why every mesh generation (and only the mesh)
looked like shards, while the column raycaster (no triangles) looked solid.

Fixed in v0.17 (`v0.17-rasterfix`), together with the edge epsilon: it was
`|area| * 1e-3`, i.e. proportional to triangle size and worth multi-pixel
spills on huge triangles with short edges; it is now a per-edge 0.05 px
distance, `eps_i = 0.05 / l_i`.

Measurement rig added so this class of bug cannot survive again:

- `pc/raster_test.cpp` - double-precision oracle tests: T1 giant triangle,
  T2a/b/c quad with a shared diagonal, T3 terrain grid across band seams, T4
  near-plane clip. Asserts 0 holes and 0 spills.
- `tools/raster_check.ps1` - renders the same scenes with 15 bands and with one
  240-row band and byte-compares them: identical, so the band architecture is
  proven innocent.
- `tools/check_fast.ps1` now runs: CYD build + raster tests + band identity +
  the sun/ground checks + the chase-camera/expo checks.

v0.16 had already replaced the heightmap with an analytic Gaussian ridge
(`src/terrain.cpp`), so physics and rendering sample the same `Height()`.
13x13 mesh at 30 m, Gouraud with a two-green palette, 6 tree billboards.
20 fps, heap 283 KB, `drop 0` on the panel.

## 12. v0.18 polish (sun, ground tone, camera, crash, sticks)

- Sun: real 3D geometry 420 m along `kSunDir`, drawn as three concentric
  annuli (halo 30 m, mid 18 m, core 9 m) so it is depth-tested and terrain can
  hide it. Annuli, not stacked discs: the depth buffer only resolves ~11 m at
  420 m, so coplanar discs z-fight and the core disappears. The sun sits at
  only 7 degrees elevation because the chase camera looks 15 degrees down
  through a 51 degree lens - the top of the screen is ~11 degrees above the
  horizon, so a physically high sun would never be visible. Shading still uses
  the original `kLight`.
- Ground backdrop below the horizon: lerp from haze at the horizon row to
  `ScaleColour(ground_, 0.65)` at the bottom (was a flat grey band).
- Chase camera extracted to `src/chase_cam.h`: yaw follows the direction of
  travel (velocity; nose below 2 m/s), exponential smoothing 2.5/s, shortest
  arc, position smoothing 6/s, fixed 0.26 rad down tilt. Cannot roll.
- Crash: ground contact now tests the wing tips (+/-0.8 m along the span) as
  well as the CG; clearance < 0.2 m crashes above 3.5 m/s.
- Sticks: 35 percent expo in `src/sticks.h` (`x * (0.65 + 0.35 x^2)`).
- Wings drawn thicker (min 0.02 m, 16 percent of chord) for readability.

Numeric evidence (all in `check_fast.ps1`, no eyeballing):
- `pc/sun_test.cpp` S1..S3 + G1: sun core at screen (207, 19) with horizon row
  53; glow counts halo 262 > mid 118 > core 50; a cover quad in front removes
  every sun pixel; backdrop luminance 90 -> 76 -> 58 down the screen.
- `pc/cam_test.cpp` C1..C5 + E1: sharpest yaw step 2.75 deg/frame, no roll
  (r0.z = 0), +/-180 wrap takes the short way, roll/pitch swings move the yaw
  0.0000 deg, 30 and 120 fps land on the same yaw, expo quarter stick = 67
  percent.
- `pc/fly_test.cpp` dive at the slope: crash at 3.25 s with the deepest point
  0.19 m ABOVE the surface and 0.00 m penetration at any time.
- Device `pc/device_v018_final.png`: core row 19.7, glow 285/74/46, luminance
  profile 122 -> 89 -> 68 -> 84 -> 57 -> 55, 20 fps, `drop 0`, heap 283016.

## 13. v0.19: content, menu, wind, frame rate, and the frozen-game report

The owner reported five things and then "the game now crashes". Details are in
`docs/roadmap.md` section 7; the short version:

- **Wind**: the model was right; the launch was wrong. 6 m/s throw stalled and
  crashed at 3.9 s. Now a per-glider 10-13 m/s throw plus a bounded yaw-damper
  rate controller (the baked Weasel is elevon-only), so the rudder stick has
  +-33 deg of authority and a crosswind really carries the glider sideways
  (218.6 m in 20 s, test W2).
- **Content**: three gliders (Weasel / Ridge / Micro) and three sites (Meadow /
  Alpine / Coast), selectable in a touch menu. The variants are derived from the
  baked Weasel at startup by scaling span and mass and recomputing the inertia
  inverse, so there is still only one copy of the aerofoil tables in flash.
- **Frame rate**: 90 ms a frame became 22-30 ms near the hill. The flush was
  dominated by TFT_eSPI byte-swapping every pixel one SPI word at a time; bands
  are now swapped once in RAM, pushed by DMA, and the transfer overlaps the next
  band's rasterisation. The rasteriser also resolves an exact span per scanline
  instead of testing the whole bounding box, and steps its interpolants.
- **"Crashes"**: not a reset. 150 s and 180 s soaks of that exact build showed no
  reboot, panic or watchdog. The reproducible fault was a *freeze*: the SETUP
  button sat inside the touch stick's circle, so pushing the stick down-left
  opened the menu, and the menu pauses the flight. The button moved to the
  bottom-right, the menu now auto-closes after 10 s idle, and the new C7 test
  sweeps the whole stick disc to prove the button is unreachable from it.
- **Two bugs found while verifying** (both would have looked like corruption):
  masking instead of clamping a colour channel wrapped saturated snow to magenta
  (new tests T5/T5b), and `tools/frame_dump.py` read the firmware's log lines as
  pixel data after a pre-command, shifting every pixel by half a word.
- **New diagnostics**: `[boot] last reset <n> (<name>), stack free <n> B` and a
  `stack` field on the runtime line, so a panic/watchdog is distinguishable from
  a bad landing without a debugger.
- **Device evidence**: `tools/device_check.ps1` dumps one frame per site and
  verifies sun row/glow/ground gradient (`frame_verify.py`) plus the wind vane
  dial and needle (`vane_verify.py`), all three sites pass.


## v0.32 note - panoramic backdrop

`Terrain::Skyline()` is the cheap half (per-column silhouette, no per-pixel
work); `Photofield` is the photo half (one palette lookup per pixel). Both are
measured: 16.0 ms raster with the panorama, 16.7 ms without, on the Field site.
A flat site draws no terrain mesh on purpose - on level ground the mesh only
showed faceting; the backdrop gradient replaces it. Serial `F` toggles the
panorama off for future measurements.

## v0.33 note - the photo panorama

`tools/bake_panorama.py` turns PicaSim's Mountains heightfield into a 512x120
palette panorama (`src/data/mountains_panorama.h`, 61 KB), copied to RAM once
when site 4 is selected. Measured: no frame-rate cost (A/B from identical
launches via `tools/photo_ab.ps1`). Two traps: the attitude window clears the
renderer's panorama (select the backdrop after that pass), and a 16-bit texture
read per pixel from flash cost 10-29 ms - use palette indices and a RAM copy.

## v0.34 note - real photofield

The DS photofield is PicaSim's cubemap, baked by tools/bake_cubemap.py into
src/data/ds_panorama.h (1024x512 palette-index equirect, 512 KB flash, full
sphere). It is sampled from flash (3.9 ms a frame) because the ESP32 heap's
largest block is 110 KB. Photofield sites are pilot-only: the photograph was
taken from one point. The sun is not drawn over a photographic backdrop.

## v0.35 note - rim seam

The terrain rim now fades to `Renderer::BackdropColourAtElevation(el)` instead
of a fixed haze, so it always matches the backdrop behind it. If a site's rim
ever shows again, that function is the single place both colours come from.
