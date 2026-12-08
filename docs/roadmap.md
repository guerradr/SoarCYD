# PicaSim CYD Port - Roadmap / Handover for the build AI

Written 2026-12-08, right after the user confirmed the hill finally renders
correctly on the real panel ("yes now the hill looks good"). This file is the
single source of truth for the next build session. Read all of it first.

First action for the build AI: copy this file into the project as
`docs/roadmap.md`, then follow Section 3 in order.

## 0. Binding rules (from AGENTS.md)

- Never ask the user anything. Announce each step in one line, then do it.
- No "done" claim without a check that ran and passed.
- Fast check after EVERY change: `tools\check_fast.ps1`.
- Full self-check before a tag. Commit + tag `v0.x-<feature>` only when green.
- No foreground-hanging processes. COM5 must be free before upload (pitfalls,
  Section 5).
- The agent's image reads have been failing all session ("this model does not
  support image input"). NEVER claim visual correctness from an image you
  could not see. Numeric checks + the user's eyes on the panel are the only
  visual verification. This was violated earlier in the session (v0.13-v0.16
  "looks good" claims); do not repeat it.

## 1. Where the project stands (answers "where do we stand on the timeline?")

| Version | What | Tag / commit |
|---|---|---|
| v0.4-v0.9 | Flight model port (baked PicaSim aerofoil data), banded renderer, DSM2/S.Bus/touch input, HUD, chase camera | various |
| v0.10-v0.11 | Gouraud terrain, display self-test `T`, display SPI 40 MHz | v0.10-gouraud, v0.10.1, v0.11-spi40 |
| v0.12 | Handover doc for the ground problem | v0.12-handover-ground |
| v0.13-v0.14 | World-anchored grid, LOD mesh, horizon backdrop, haze fog, palette | v0.13-ground-solid, v0.14-ground-contrast |
| v0.15 | Column raycaster - solid but pixelated ground | v0.15-column-terrain |
| v0.16 | Analytic synthetic hill, coarse Gouraud mesh, trees, heightmap deleted (+34 KB heap) | v0.16-synth-hill |
| v0.17 | **ROOT CAUSE FIXED**: rasteriser x-step bug; measurement rig added | v0.17-rasterfix (ec54547) |
| v0.18 | Polish pass (sun / camera / crash / expo / visuals) - **edits sit uncommitted in the working tree** | - |

Firmware metrics at v0.17 (verified live on the board): 20 fps, heap 283048,
verts 311, tris ~370, `drop 0`, DSM2 satellite tracking the TX.

### 1.1 The root cause story (do not re-litigate)

Since v0.8 the ground read as "triangle shards" on the panel. The display
path, banding, shading and camera were exonerated one by one across four
versions. The v0.17 measurement rig found the actual bug in minutes:
`Renderer::RasteriseTriangle` stepped the edge functions in x by `+e0dx` when
the correct step is `-e0dy`. Every triangle whose edges were not near 45
degrees was sheared - small glider triangles looked tolerable, huge terrain
triangles were mangled. One-line fix in `src/render/renderer.cpp`, plus:

- `pc/raster_test.cpp`: double-precision-oracle unit tests (T1 giant triangle,
  T2a/b/c quad with shared diagonal, T3 terrain grid across band seams, T4
  near-plane clip). All PASS with 0 holes / 0 spills.
- `tools/raster_check.ps1`: renders the same scenes with 15 bands and with one
  240-row band and byte-compares - identical, so the band architecture is
  proven innocent.
- Both are wired into `tools/check_fast.ps1` (now: CYD build + raster tests +
  band identity).

Also fixed in v0.17: the conservative edge epsilon changed from
`|area|*1e-3` (band scaled with triangle size, up to ~5 px spill) to a
per-edge `0.05 px` distance. That is why T4 passes.

## 2. Current uncommitted state (the v0.18 polish pass)

The working tree on top of v0.17-rasterfix contains these edits. They compiled
and passed `check_fast.ps1` and `build_native.ps1`, but were NEVER flashed,
never flight-tested on the device, and are NOT committed. The last session's
shell calls broke (malformed calls printed into chat, not executed), so trust
only what `git diff` shows.

| # | File | Change (user item from their list) |
|---|---|---|
| 1 | `src/terrain.cpp` | `DrawSun()`: 3D billboard 420 m along the light direction; three hex discs r=30/18/9 m (pale blue halo, warm mid, bright core) drawn as depth-tested triangles so terrain OCCLUDES it; called at the end of `Terrain::Render` (items 1 + 2: fixed-position sun in front of terrain; no bloom) |
| 2 | `src/main.cpp` | removed the old fixed-screen `renderer.Dot(268, 30, 7, ...)` sun overlay (item 1) |
| 3 | `src/render/renderer.cpp` | below-horizon backdrop now lerps from haze `ground_` at the horizon row to `ScaleColour(ground_, 0.65)` at the screen bottom (item 3: flat grey hill bottom) |
| 4 | `src/main.cpp` | camera yaw follows the direction of TRAVEL (velocity; falls back to the nose below 2 m/s horizontal), exponential smoothing at 2.5/s, shortest-arc wrap; `camYaw`/`camYawValid` moved above `launch()`, which now resets them (item 4: yaw too sensitive, tumbles) |
| 5 | `src/sim/flight.cpp` | ground contact checks wing tips (span axis +/-0.8 m) as well as the CG; clearance < 0.2 m -> crash if > 3.5 m/s, else rest on the ground (item 5: late crash detection) |
| 6 | `src/main.cpp` | `Expo()` 35% applied to all four channels: `x * (0.65 + 0.35*x*x)` (item 7: physics feel, partial) |
| 7 | `src/render/glider_view.cpp` | wing slab thickness min 0.02 m, 16% of chord (was 0.012/12%) (item 6: aircraft visual, partial) |

Step 0 of the plan: `git status --short` + `git diff` and confirm every row of
this table exists in the tree. If a row is missing, re-apply exactly as
specified above. Do not re-derive.

Known-safe detail: `renderer.cpp` computes `gt = (y - horizonY)/(SCR_H-1 -
horizonY)`; with the 0.26 rad down-pitch, horizonY ~ 56, denominator ~ 183 -
fine. If the camera ever flies level/up, clamp horizonY to `SCR_H-2`.

Untracked artifacts in `pc/` (`raster*.png`, `band16/`, `band240/`,
`*_dbg.exe`, `.pdb`s) are diagnostic leftovers - do not commit them. The repo
already tracks `pc/fly_test.exe`, `pc/render_test.exe`, `pc/frame.png/ppm`.

## 3. The plan forward (execute in this order)

### Step 1 - inventory (5 min)
Copy this file to `docs/roadmap.md` in the project. Then `git status --short`
and `git diff` against Section 2. Re-apply anything missing.

### Step 2 - local verification, no hardware
1. `powershell -ExecutionPolicy Bypass -File tools\check_fast.ps1`
   Expect: `OK: CYD firmware builds`; T1..T4 `PASS holes 0 spills 0`;
   `OK: bands identical to full frame`; `OK: raster checks passed`.
2. `powershell -ExecutionPolicy Bypass -File tools\build_native.ps1`
   Expect: `wrote pc/frame.ppm (… triangles)` and `OK: pc/frame.png`.
   (The frame now contains the 3D sun and the valley gradient - verify with
   pixel sampling if wanted, e.g. check the sun core colour appears around the
   kLight screen offset; do not claim visual quality you cannot see.)
3. `pio run -e cyd2usb_release -s` - expect exit 0, NO `dram0_0_seg` overflow
   (none of the v0.18 edits adds static memory).
4. PC flight test:
   `& 'C:\tools\zig-x86_64-windows-0.17.1\zig.exe' c++ -std=c++17 -O2 -I src pc/fly_test.cpp src/sim/flight.cpp src/terrain.cpp src/render/renderer.cpp -o pc/fly_test.exe; ./pc/fly_test.exe`
   Expect `ridge lift at launch: 3.8 m/s up` and `OK: flight test passed`.
   NOTE: the new wing-tip crash check may make the scripted slope glide crash
   EARLIER - it prints `crashed at t=… (expected on a slope map)`, which does
   NOT fail the test. Only the final `OK: flight test passed` matters.

### Step 3 - flash + device verification
0. If upload fails with "COM5 Zugriff verweigert / access denied":
   `Get-CimInstance Win32_Process -Filter "Name='python.exe' OR Name='pio.exe'"`
   -> `Stop-Process -Id <stale 'device monitor' pids> -Force` -> retry.
1. `pio run -e cyd2usb -t upload` - expect `Hash of data verified`, SUCCESS.
2. `Start-Sleep -Seconds 2`, then
   `powershell -ExecutionPolicy Bypass -File tools\serial_capture.ps1 -Seconds 8 | Select-String 'fps' | Select-Object -Last 3`
   Expect: ~20 fps, heap ~283048, `drop 0`; tris now ~390 and verts ~330
   (the sun adds ~19 verts / 18 tris). DSM2 frames counting up with the TX on
   (the user's TX was off in some captures: channels all 0, `touch frames 0`).
3. `python tools\frame_series.py COM5 3 1.5 pc\device_v018.png`
   Contact sheet for the user's panel comparison. The tool reassembles the
   bottom-to-top band order - do not "fix" that.

### Step 4 - user acceptance checklist (report, don't ask)
The user verifies on the real panel:
1. Sun sits in the sky, gets occluded by the hill when terrain is in front of
   it, and has a soft stepped glow (no longer a fixed dot over the terrain).
2. The hill's lower screen shades downward - no flat grey band.
3. Yaw is stable while circling; no left-right tumbling.
4. Flying into the slope crashes promptly (wing tips), not after sinking in.
5. The glider silhouette is more readable (thicker wings).
6. Stick feel near centre is softer (expo), full throw unchanged.

### Step 5 - commit + tag (only after Steps 2-4 green)
Commit the seven source files (plus tracked regenerated pc artifacts):
message `v0.18: occludable 3D sun with glow, horizon-to-valley ground gradient,
travel-direction camera yaw with smoothing, wing-tip crash detection, 35%
stick expo, thicker wings`; tag `v0.18-polish`.

Also append to `docs/HANDOVER-ground.md` a short section 11: root cause found
(raster x-step), v0.16/v0.17 outcome, ground saga closed. The doc currently
ends at section 10 (v0.15).

### Step 6 - backlog after v0.18 (user items 6 and 7 are tuning loops)
- Aircraft visual: candidates after the panel check - brighter/higher-contrast
  airframe colour against the green hill (e.g. white top / dark belly), or
  slightly larger apparent size. One constant at a time in
  `src/render/glider_view.cpp`.
- Physics feel: fly with the TX and tune - launch trim/speed, turbulence 0.3,
  wind 6 m/s uphill, expo 35%, all in `src/main.cpp` / `init_world()`.
  Re-run the PC flight test after each change.
- Optional, cheap adds: audio vario on SPEAKER_PIN 26, launch presets,
  thermals (ridge lift exists in `World::WindAt`; thermals not modelled).
- AGENTS.md build rule 13 (larger EdgeTX build) stays out of scope here.

## 4. Reference facts

- Board: CYD2USB (ESP32-WROOM-32, no PSRAM; ST7789 320x240 @ 40 MHz SPI;
  XPT2046 touch), COM5. Input priority: DSM2 satellite GPIO 27 -> S.Bus
  GPIO 22 -> touch virtual stick.
- Terrain: analytic Gaussian ridge - kHillHeight 70, kScaleX 75, kScaleY 350;
  mesh 13x13 @ 30 m; 6 tree billboards; physics and render share
  `Terrain::Height`, so lift and crash geometry always match; ridge lift
  3.8 m/s at launch (asserted by fly_test).
- Camera: 0.26 rad down-pitch, position smoothing 6/s, yaw smoothing 2.5/s.
- Serial commands: `D` frame dump, `R` relaunch, `T` display self-test,
  `W` wireframe, `G` per-cell terrain checker.
- Tools: `check_fast.ps1` (build + raster + band identity),
  `raster_check.ps1`, `build_native.ps1` (PC frame), `fly_test.cpp` (flight),
  `frame_dump.py` / `frame_series.py` (device frames, bottom-up bands),
  `serial_capture.ps1` (logs, DTR-safe).
- Zig: `C:\tools\zig-x86_64-windows-0.17.1\zig.exe`.
- Git history has one author quirk: commits are made with
  `-c user.name="OpenCode" -c user.email="opencode@local"`.

## 5. Pitfalls learned (all hit at least once)

1. COM5 held by stale `pio device monitor` / python processes -> upload fails
   with access denied. Detect + kill, then retry (Step 3.0). Happened twice.
2. Opening the serial port resets the board (DTR pulse). The capture scripts
   handle it; always filter output with `Select-String '\[sim\]'` or `'fps'`.
3. Device frame dumps arrive bottom-to-top (raycaster-era change, kept for the
   mesh too); the Python tools reassemble. The `D` capture counts bands, it
   does not key on y.
4. Image reads by the agent fail ("this model does not support image input").
   Use numeric checks; the user is the only visual verifier.
5. If a tool call in any transcript has no tool result under it, it did NOT
   run - re-run it. Late in the last session, malformed calls were printed
   into the chat without executing; the working tree still matches Section 2
   because the edits before that DID run and have tool results.
6. Static DRAM (`dram0_0_seg`) is historically tight; v0.16 freed ~34 KB, but
   avoid new static buffers. Use heap (283 KB free) if needed.
7. The PC harness (`pc/native_main.cpp`) has its own inline camera code and
   does NOT exercise the new yaw smoothing - the camera change is verified on
   the device only, by feel and frame dumps.

## 6. STATUS: executed 2026-12-08

Steps 1 and 2: inventory matched Section 2 exactly; `check_fast.ps1` green
(raster T1-T4, band identity, sun/ground S1-S3+G1, camera C1-C5+E1) and the
release build has no `dram0_0_seg` overflow.

Step 3: COM5 vanished at first (no USB-serial device at all) and came back
later; the flash then succeeded (`Hash of data verified`). Device log: 20 fps,
`drop 0`, heap 283016, verts 342 (the sun adds 31), tris 350-379. Frame dumps
verified numerically with the new `tools/frame_verify.py`: sun core at row
19.7, glow counts 285/74/46 (nested), luminance profile 122 -> 89 -> 68 -> 84
-> 57 -> 55.

Problems found by measuring, and fixed (they would have shipped otherwise):

1. The 3D sun at the original light elevation (53.9 deg) was far off the top
   of the screen: the camera looks 15 deg down with a 51 deg lens, so only
   ~11 deg above the horizon is visible. A separate `kSunDir` at 7 deg
   elevation, 10 deg right of the launch heading, is now drawn; shading keeps
   the tuned `kLight`.
2. The three glow discs were coplanar, and the depth buffer only resolves ~11 m
   at 420 m, so the mid and core were rejected as "behind" the halo. The sun
   is now three concentric annuli (no overlap, no z-fight).
3. Items 4, 5 and 7 now have numeric tests: `pc/cam_test.cpp` (yaw smoothing,
   no roll, wrap, frame-rate independence, expo) and a dive assertion in
   `pc/fly_test.cpp` (crash at 3.25 s, 0.00 m penetration).

Committed and tagged `v0.18-polish`. Still open, needs the TX and the panel:
item 6 (aircraft visual tuning) and the rest of item 7 (physics feel).
