# SoarCYD - Roadmap / Handover for the build AI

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
| v0.18 | Polish pass (sun / camera / crash / expo / visuals) | v0.18-polish (f280af4) |
| v0.19 | Wind/rudder + launch fix, three gliders, three sites, touch settings menu, ~3x frame rate, "frozen game" fix, wind vane | v0.19-menu |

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

## 7. v0.19: content, menu, wind fix, frame rate - and the "freeze"

The owner's five items are done, plus work found by measuring along the way.

### 7.1 What the owner asked for

| Item | Result |
|---|---|
| Wind only seemed to lift, never push sideways | Physics was already right (measured: 6 m/s crosswind carries the glider 218.6 m in 20 s, W2). The gap was launch speed (a 6 m/s throw stalls and crashes at 3.9 s) and no rudder/yaw authority on an elevon-only glider. Fixed with a bounded yaw-damper rate controller and a 10 m/s launch: rudder now gives +-33 deg (W5). |
| Menus for scenery and plane | `src/ui/menu.{h,cpp}`: seven rows (plane, scenery, wind, turbulence, expo, reset, resume), drawn as renderer overlays so it composites with the 3D bands and never flickers. Settings persist in NVS (`Preferences`, namespace "picasim"). |
| Menu settings | Same panel: wind 0/3/6/9/12 m/s, turbulence off/low/high, expo 0/35/60 %. Changing anything reapplies the wind and relaunches safely. |
| FPS and scenery looks | Frame rate roughly tripled (see 7.2). Three `TerrainStyle` sites instead of one hill: Meadow, Alpine (snow peak, steeper, deeper blue sky), Coast (low, wide, more trees). |
| Another plane to judge the visual | Three gliders derived from the baked Weasel by scaling span/mass and recomputing the inertia inverse, each with its own colour and launch speed: Weasel (white), Ridge (yellow, 1.6x span/1.9x mass, 13 m/s throw), Micro (light blue, small, 9 m/s). |

### 7.2 Frame rate: the flush was the bottleneck

Measured on the panel, per frame:

| Build | build | flush | of which raster | of which push |
|---|---|---|---|---|
| v0.18 | 3.5 ms | 87 ms | - | - |
| byte-swap once + block push | 3.6 ms | 72-84 ms | - | 37 ms |
| + 3 rotating band buffers, DMA push overlapping the next raster | 3.6 ms | 21-47 ms | 16-43 ms | 2.6-4.3 ms (blocking) |
| + exact per-row spans instead of a bounding-box test | 3.5 ms | 21-30 ms | 16-25 ms | 4.3 ms |

The old path made TFT_eSPI byte-swap every pixel one 16-bit SPI register write at
a time (6 ms a band). Now the band is swapped once in RAM, pushed as one DMA
transfer, and the transfer of band N overlaps the rasterising of band N+1, which
is why `push` measures ~4 ms instead of ~37. The rasteriser also solves each
edge test for x per row (one span per scanline) instead of testing the whole
bounding box, and steps the depth/colour interpolants incrementally.

Net: 90 ms a frame became 22-30 ms near the hill, i.e. about 33-45 fps, and the
`fps` meter itself was fixed (it clamped dt at 50 ms, so it could never report
more than 20).

### 7.3 The "the game now crashes" report

Not reproducible as a reset: 150 s and 180 s soaks of the reported build (menu,
plane, scenery, wind switching, frame dumps) produced no reboot, no panic and no
watchdog line. What *was* reproducible is a frozen game:

- The SETUP/MENU button used to be at the bottom-left, **inside the touch
  stick's own circle**. A thumb pushing the stick down-left hit it, and the menu
  pauses the flight by design - so the picture stopped updating and the game
  looked crashed. Checked numerically: the old button sat 60 px from the stick
  centre, well inside the 64 px stick throw (new test C7 sweeps the whole disc).
- The button now sits bottom-right, clear of the stick and of the fps readout.
- The menu also closes itself after 10 s without input, so it can never look
  permanently frozen.

Two more things were fixed because they would have looked like crashes:

- My first fast-raster version masked the colour channels instead of clamping
  them, so a channel one step past its maximum wrapped to zero: Alpine's
  saturated snow rendered magenta. Now clamped and rounded (`T5`, `T5b`).
- The board was booting with whatever plane/scene my own test probes had left in
  NVS (it came up as Micro on Coast). Reset from the menu restores the defaults.

Diagnostics added so the next report is actionable: the boot banner now prints
`[boot] last reset <n> (<name>), stack free <n> B` (so a panic or watchdog is
distinguishable from a bad landing) and the runtime line prints `stack`.

### 7.4 Device evidence (all numeric, no eyeballing)

`tools/device_check.ps1` (new) dumps one frame per site and verifies it:

- Meadow / Alpine / Coast: sun core at row 19.8 in the sky, nested glow, ground
  luminance decaying down the screen - `OK: device frame checks passed`.
- Wind vane present on all three: 60 ring pixels on the r=15 circle, needle
  span 23 px, `OK: wind vane present and sized as designed`.
- Alpine contains 3035 near-white snow pixels (3.9 % of the panel).
- Vane *direction* is proven on the host instead (`cam_test` E3: headwind points
  down the dial, tailwind up, crosswind right, calm draws no needle), because a
  frame dump cannot know the camera heading.
- `tools/frame_dump.py` had a tool bug that made scenic dumps look catastrophically
  colour-corrupted: after a pre-command it read the firmware's log lines as pixel
  data, shifting every pixel by half a word. It now drains the buffer first.

### 7.5 Touch stick

The aileron axis was inverted on the panel (owner report). `TouchStickAxes()`
in `src/sticks.h` now maps right = +aileron and up = +elevator, clamped to the
stick radius; `cam_test` E2 pins all four directions. `S x y` / `X` on the
serial console drive the same code path as a real finger, which is how the
synthetic touch soak (menu taps, stick hold and drag) was run.

## 8. v0.19.1 / v0.19.2: the panel regression and the bus rate

- v0.19.1 (`b68f5ba`): the DMA + RAM byte-swap push was reverted. It verified
  perfectly in dumps and garbled the panel (uniform blue left half, noise on the
  right, unchanged by reset and power cycle) because a dump can only prove the
  buffer, never the push. Back to the v0.18 path - one buffer, TFT_eSPI's own
  byte swap, synchronous `pushImage` - which the owner then confirmed on the
  panel. The fast rasteriser was kept: 90 ms a frame in v0.18 became 48 ms.
- New `Y` serial command pushes eight colour bars and a left-edge marker through
  the same `BandDisplay::PushBand` the game uses, so the push path can be
  checked by eye and separated from anything upstream. `T` (fillScreen) cannot
  catch this class of fault.
- v0.19.2 (`af9a1a5`): display SPI 40 -> 80 MHz. The push was already at the
  wire limit (150 KB a frame cannot cross 40 MHz in less than 31 ms), so the bus
  rate was the only lever left: push 35.8 -> 20.6 ms, flush 47.8 -> 33.9 ms,
  fps 16-17 -> 22-23, same code, heap unchanged.
- Frame dumps now start with a `DE AD BE EF` marker and both dump tools scan
  for it. One `[sim]` log line slipping in ahead of a dump used to shift the
  whole image by half a word, which looks like colour corruption - the sun check
  still passed while the wind vane had moved 33 px, which is how it was caught.

## 9. What is next (in order)

1. **Thermals and sink.** `World::WindAt` only has slope lift, so away from the
   ridge every glider just descends. A few drifting thermal columns (position,
   radius, strength, drift with the wind) would make the Ridge and Micro worth
   flying and give the sky a purpose. Testable on the PC: climb rate inside vs
   outside a thermal, and a 20 s glide that gains height in one.
2. **A task and a score.** Time aloft and best time, saved in NVS next to the
   settings, plus a small HUD line. Cheap, and it turns the sandbox into a game.
3. **Audio vario** on `SPEAKER_PIN` (26), still unused: tone pitch follows
   vertical speed, mute while on the ground, on/off in the menu. Only worth
   shipping if the board actually has a speaker - a short test tone settles it.
4. **Tuning pass with the TX**: per-plane launch speed and expo defaults, wind
   default, turbulence. Needs a few real flights, not numbers.
5. **Menu polish**: sound on/off, axis inversion, units, and a "best time" row.
6. **Optional, and only behind the `Y` bar gate**: re-try overlapping the SPI
   transfer with the next band's raster for ~10 fps. The previous attempt is
   what broke the panel, so the bars must be clean on the panel *before* the
   game uses any new push path.
7. **EdgeTX Lua track** (AGENTS.md rule 13) is a separate deliverable and does
   not block any of the above.

## 10. v0.20: the two RC views and the attitude window

Owner asked for a real RC-simulator camera setup. Implemented:

- **Renderer can now target any size.** `BeginOffscreen(camera, w, h)` +
  `FlushTo(out)` rasterise into a caller's buffer with width/height/stride per
  frame (a screen band is `SCR_W * BAND_HEIGHT`, the attitude window is one
  80x48 band). The screen path is unchanged and the raster oracles (T1-T5b, band
  identity) still pass, which is what makes the refactor safe.
- **Pilot view** (`src/cameras.h`, `Settings::view`): a fixed eye on the ground
  at the launch point, 1.7 m above the terrain, tracking the model. The lens
  zooms by distance (`fov = span/(fraction * distance)`), and the aim is clamped
  so the horizon row always stays inside the frame. When the model is thrown
  high, the lens widens just enough to keep it in frame and the model rides
  high rather than the view pointing into empty sky.
  - The honest trade-off: with the ground as a hard requirement, a model 20-25
    degrees above the horizon cannot be shown with a telephoto lens - the lens
    must be at least twice that angle. So the pilot view is wide whenever the
    model is high, exactly like standing on a hill. `AimPilotCamera`'s `fraction`
    and `maxFov` are the two constants to turn if it feels too wide.
- **Attitude window (PIP)**, top right, chase mode only: rendered from the same
  pilot eye, aimed at the model, with a flat background and *no* ground or
  horizon - just the model against the frame, so the frame edges are the level
  reference. It reuses the frame's renderer (a second `Renderer` instance is
  ~34 KB of DRAM, which overflowed the build) and is blitted as a new
  `OV_IMAGE` overlay. Measured cost: 2.4 ms a frame.
- **Menu**: new VIEW row (Chase / Pilot), persisted in NVS as `view`. Row
  geometry moved to `MenuLayout` in `menu.h` so the tests and the drawing cannot
  drift apart; rows are 24 px apart now, eight of them.
- **Serial**: `V` cycles the view.

Verification (all numeric):
- `pc/cam_test.cpp` E4: over a 61-point sweep (8-248 m, -40 to +44 degrees) the
  horizon row stays between rows 11 and 229 of 240 with a 10 px margin, the
  model stays inside the vertical half-angle, and it is dead centre whenever the
  ground clamp did not engage; E5: at 80 degrees elevation the aim stops at the
  horizon limit (pitch 0.65 rad) with a 1.40 rad lens, and a centred aim would
  have needed 2.84 rad; E6: the attitude window keeps the model inside 80x48 and
  at least 12 px wide from 8 m to 248 m.
- `pc/pip_test.cpp` P1-P3: the model is drawn (25 px) on a provably flat
  background (1 distinct background colour), a 40 degree bank rotates the
  silhouette 40.1 degrees, and it is still drawn at 250 m.
- `tools/pip_verify.py` on a device dump: border 264 px, flat background 3782
  px, model 58 px.
- Pilot view dump: horizon in frame at row 205 with ground filling the bottom of
  the panel.
- Device: chase + attitude window 21-22 fps (raster 13.7, push 20.2, pip 2.4);
  pilot view 18 fps (the wider lens covers more terrain, so the raster costs
  more and the window is off).

## 11. v0.21: thermals, sink, and a score

The sky used to be dead air away from the ridge, so leaving the slope was
strictly a mistake. Now:

- **Thermals** (`src/thermals.h`): four columns per site from a fixed table (so
  the field is deterministic and testable), each a Gaussian core of 3 - 4.5 m/s
  with a **ring of sink** around it at 2.2 radii (0.75 m/s), because the air
  that feeds a core has to come down somewhere. The vertical profile is measured
  above ground: nothing at the surface, full strength above 15 m AGL, tapering
  out over the top 35 % of the column (tops 205 - 320 m). Columns drift with the
  wind at 55 % of its speed and wrap inside a 420 m box, so there is always air
  to find downwind.
- Positions are downwind of each ridge (x 95 - 265 m), spread along it, so
  leaving the slope is a real choice rather than a mistake.
- `World` gained `const ThermalField* thermals`; `WindAt` adds `Lift(pos, agl)`.
  AGL is now computed even when there is no terrain pointer, which is also a
  latent bug fix (thermals measured nothing on flat ground before).
- **HUD**: `CORE` in green when the air under the model is rising faster than
  1.2 m/s, `SINK` in orange below -0.8 m/s - the vario alone does not tell you
  whether *the air* is rising or the model is just trading height for speed.
- **Score** (`src/score.h`): the clock starts with the throw and stops on
  impact; best time is stored in NVS and shown in the HUD line (`T 1:23 best
  2:05`), in the settings panel title, and in the crash message (`CRASHED 1:23
  BEST 2:05`, green for a record).

Verification:
- `pc/soar_test.cpp` S1: core +4.13 m/s, ring -0.72, dead air outside (exactly
  0.000 at 5 radii); S2: dead at the surface, 1.38 m/s at 5 m AGL, dead above
  the top; S3: drift 3.30 m/s = 55 % of a 6 m/s wind, wraps inside 420 m;
  S4: with the slope's lift disabled, a thermal under the flight path turns a
  pure descent into +10.5 m over 25 s; S5: clock runs only while flying, keeps
  the best, formats 125 s as 2:05.
- Device: `[thermal]` lines for four columns; a 48 s flight logged `[score]
  flight 48 s, best 48 s NEW BEST`; after a reset the boot line read `[score]
  best 48 s loaded from NVS`; a dump shows the new HUD timer line (175 white
  pixels in its box); flying through a core logged `air +3.2`.
- Cost: no measurable frame rate change (four expf calls a frame).

## 12. v0.22: thermals re-tuned by measurement, and a flight-quality gate

The first thermal tuning was too strong, and a parameter sweep showed why.

- `pc/thermal_sweep.cpp` flies a hands-off model into columns of varying core
  and radius. Result: **any core above about 2.5 m/s stalls and crashes the
  model in under 2.5 s**, and a *wider* column is worse, not better, because the
  model is inside the lift from the instant of the throw. That is realistic -
  a real glider left alone in strong lift balloons and stalls - but it made the
  air un-flyable for a player with a touch stick.
- Retuned to wide and soft: radii 36 - 56 m, cores 2.0 - 2.8 m/s. A hands-off
  pass through the real site column now survives and gains: measured **+1.00 m/s
  mean against -0.14 m/s in dead air**.
- **VIEW is now three states**: Chase+PIP, Chase, Pilot. The attitude window is
  optional without giving up the pilot eye. Persisted as 0/1/2; `V` cycles.
- New gate `pc/quality_test.cpp`, run by `check_fast.ps1`:
  - Q1 all planes trim out on all sites: 14.1 - 19.6 m/s, mean bank <= 33 deg,
    no crash in 20 s.
  - Q2 a coordinated held turn: peak roll 130 - 262 deg/s, 66 deg/s turn rate,
    speed stays above 11.7 m/s, no crash.
  - Q3 elevator is symmetric and effective: settled pitch +48.7 / -0.4 / -62.7
    degrees for up / centre / down.
  - Q4 a hands-off pass through a real thermal is survivable and lifts (above).
  - Q5 every plane survives its own throw.
- Two measurement traps worth remembering: averaging attitude over a window in
  which the model rolls several times says nothing (it reported a "107 degree
  bank" that was just multiple rolls), and a hand-rolled autopilot with too much
  proportional gain oscillates a 200 deg/s roll rate into an inverted dive.
  Both were fixed by measuring rates and settled states instead of means.

## 13. v0.23: the elevator was inverted

Found by the new quality gate, and it matters more than anything else in this
session.

`pc/ele_probe.cpp` steps the elevator from trim and traces the attitude:

| channel | after 0.2 s | after 1.0 s |
| --- | --- | --- |
| +0.3 | -27 deg (nose down) | -83 deg |
| -0.3 | -12 deg, then up | +80 deg |

The baked wing model takes a **positive** elevator channel as nose-down. The
game mapped "stick up" straight to a positive channel, so pulling back or
dragging the finger up commanded a dive. The aileron had the same problem and
was fixed in v0.19 after the owner reported it; the elevator was never checked.

- `StickElevator(up)` in `src/sticks.h` negates, so up on any stick climbs. It
  is applied to both the touch stick and the DSM2/S.Bus path.
- Throw is reduced to 0.65 of full: at full stick the model rotated 35 degrees
  in half a second, far too twitchy for a touch panel or a thumb. With 35 % expo
  the game now gives about 17 degrees in half a second at 30 % stick.
- Serial `E` reverses the RC elevator channel at runtime, for a transmitter
  whose elevator channel is already reversed (their TX may have been
  compensating for the inversion all along - one keypress settles it).
- `cam_test E7` pins the mapping; `quality_test Q3/Q3b` pin the response:
  1 s at half stick gives +83.7 / -55.0 degrees, 0.5 s at 30 % gives +25.7 /
  -14.9 (ratio 1.5-1.7, which is the cambered section, not a fault).
- Device: with the synthetic finger held up, altitude rose 67.6 -> 76.8 m and
  then stalled as the input was held - the behaviour a pilot expects.

## 14. v0.24: PicaSim's own camera model, and a readable aeroplane

The owner reported three things: the attitude window vanished in pilot mode
(leaving a black stripe), the aeroplane was hard to read (up vs down), and the
pilot-view zoom felt unnatural. The last one asked for a real investigation of
PicaSim, so the source was fetched from GitHub (branch `main`) and read:

| PicaSim file | What it gave us |
| --- | --- |
| `source/PicaSim/Observer.cpp` | the ground camera is an Observer: eye 1.65 m above the terrain, heading tied to the wind bearing, aimed with explicit look channels |
| `source/PicaSim/PicaSim.cpp` | each view sets its own FOV; the ground view uses `mGroundViewFollow`, `mGroundViewFieldOfView` and `SetAutoZoom`; the zoom viewport is enabled by its own toggle |
| `source/Framework/Camera.cpp` | the auto zoom itself: `autoZoomFOV = 2*atan(radius/dist)`, blended `FOV = FOV*(1-a) + autoZoomFOV*a` |
| `source/PicaSim/Aeroplane.cpp` | the horizon trick: `target.z -= (target.z - eye.z) * horizonAmount * (1 - autoZoom)` |
| `source/PicaSim/GameSettings.cpp` | defaults: FOV 70 deg, autoZoom 0.65, autoZoomScale 0.4, horizonAmount 0.6, lag 0.1 s, zoom view size 0.2 |
| `source/PicaSim/AeroplaneGraphics.cpp` | an aeroplane part is a box with four colours: top, bottom, sides, front |

So there is no distance-driven zoom in PicaSim at all. The lens is a *blend*
toward the lens that just covers the model, and the ground stays in frame
because the **aim is lowered toward the horizon**, not because the lens widens
or the pitch is clamped. Our v0.20-v0.23 code did the opposite (hard clamps and
a widening lens), which is exactly the "unnatural" behaviour reported.

Changes:

- `src/cameras.h` rewritten as a faithful port: `GroundView` (FOV 70 deg,
  autoZoom 0.55, scale 0.4, horizonAmount 0.6, lag 0.1), `AutoZoomFov`,
  `GroundAimPoint`, `AimPilotCamera`, and `ZoomViewFov` for the window.
  autoZoom is eased from PicaSim's 0.65 to 0.55: on a 2.4 inch panel 0.65
  leaves a 25 degree lens at long range, which loses the ground as soon as the
  model is 15 degrees off the eye. 0.55 gives a 32-47 degree lens.
- The pilot camera smooths its aim with PicaSim's 0.1 s lag, eye height is now
  exactly 1.65 m, and all the old clamps are gone.
- The attitude window is **independent of the camera**: its own menu row
  (ATTITUDE) and its own key (`Z`, as in PicaSim). It renders in both views.
- The black stripe was a HUD bug of mine: the input-name backing box was a fixed
  60x9 black rectangle while the text had moved left for the window. It is now
  sized to the text.
- Aeroplane: every face of every part now has its own four vertices and its own
  colour (top bright, bottom at 28 %, sides 55 %, leading edge 40 %), plus a
  vertical fin in orange, a dark canopy, and red/green wing tips. The shared
  vertices were the reason the old per-face idea would have failed: Gouraud
  interpolation between a bright top and a dark bottom turned the whole model
  into mud. `MAX_VERTS` raised 800 -> 1100 for the extra vertices.

Verification:
- `cam_test` E4: over 8-248 m and -34..+61 degrees the lens stays in 32-47 deg
  and never jumps; E5: the aim is lowered 7.5 deg for a model 32 deg up, keeping
  0.73 of the offset (PicaSim's 1 - 0.6*(1-0.55)); E6: the window keeps the
  model framed with a span of at least 12 px at every distance.
- `pip_test` P1-P4: model drawn on a flat background, 40 degree bank rotates the
  silhouette 40.1 degrees, framed from 8 m to 250 m, and **mean model luminance
  414 seen from above vs 155 from below** - top and bottom now read differently.
- `content_test` C5/C5b: nine rows including ATTITUDE, all reachable.
- Device: the window renders in pilot view (3.5 ms, 141 px of model, flat
  background 3699 px, border 264 px); with it off the top-right corner has 218
  near-black pixels (text glyphs) instead of the old 540 px black box; sun,
  ground gradient and wind vane checks still pass; verts 678 of 1100, `drop 0`,
  18 fps.








## v0.32 - distant skyline and a test photofield

# The question was what a PicaSim-style panorama would cost per frame, then
# whether a *photo* panorama (a flat photofield with thermals) is feasible.

What a panorama is, in PicaSim's own data
(`vendor/picasim/data/SystemData/Panoramas/Meadow/Panorama.xml`): a 513x513
heightfield at 5 m covering 2.5 km, from a fixed standing position. It is a
skyline, not a texture, which is why it is cheap.

Cost, measured on the device (Field site, same camera, 12 frames each):
- photofield on:  raster 16.0 ms
- photofield off: raster 16.7 ms
So one palette lookup per pixel is inside the noise (+0 / -0.7 ms). The
backdrop fill was already one 16-bit store per pixel; a table index costs
practically nothing on this fill-bound renderer.

What was built
- `Terrain::Skyline()`: per-azimuth elevation table (512 entries, 0.001 rad,
  built once per site from the analytic hill plus three distant ranges), used
  by the backdrop to fill sky above the silhouette and haze below it. The ridge
  sites no longer end at a flat gradient.
- `Photofield` (`src/photofield.h`): the photographic version - a 256 x 128
  palette-index table on the heap, sampled per pixel. Three ranges stacked far
  to near, each a clear step darker, with a lit crest and per-column slope
  shading so the silhouette reads as hills.
- Fourth site, "Field": flat (height 0), panorama backdrop, no terrain mesh
  (on flat ground the mesh only showed 40 m fog facets; the backdrop gradient
  paints the same surface smoothly), trees for height reference, four thermals
  close to the launch point.
- `LaunchSite` handles the flat case (no gradient: launch from the middle,
  heading +x); `ThermalField::Build` takes a fourth scene.
- Debug `F` toggles the panorama off, which is how the cost above was measured.
- Renderer: `SetSkyline` / `SetPhotofield`, and `BeginOffscreen` clears both so
  the attitude window keeps its plain background.

Bugs found on the way
- `kTreeSets` had three entries for four styles: the flat site read garbage as
  a tree list and generated 91k dropped triangles at 90 ms build.
- Flat height 0 divided by zero in the mesh shading (NaN colours).
- The first skyline layout put the ranges *below* the horizon, which is
  impossible for anything above eye level; they belong above it.
- Clamping the middle range to the far one collapsed it to 2 px. The ranges are
  now built so the wave can only lower each one, which keeps them apart on
  every bearing without clamps.

Verification
- `content_test` C8: a glider in a 3.2 m/s core on the flat site climbs 3.7 m
  in 20 s hands-off (the air gives +2.4 m/s; the model porpoises, which is a
  separate trim job). C9: reading every column top to bottom, the table runs
  sky -> far -> middle -> near -> field with no band out of order, 256 columns,
  ridges 37..112 of 128.
- C1 now treats a flat site as a thermal site (it lands in 10-18 s, which is
  correct there); Q1/Q1b skip it, since hands-off glide on a flat site ends in
  a landing by design.
- Device: 16-19 fps on the Field (raster 15-17 ms, flush 35-38 ms), 80 MHz SPI
  and the v0.18 push path unchanged. Screenshots `pc/fieldG.png` (panorama) and
  `pc/meadow_v32.png` (ridge site with the new skyline).

## v0.33 - the Mountains photo field (PicaSim's dynamic-soaring scenery)

The panorama is baked, not photographed: PicaSim ships a 513x513 heightfield
(SystemData/Panoramas/Mountains: 5 m spacing, -25..141.75 m) and its own camera
position (920, 2100, 122.73). `tools/bake_panorama.py` raycasts that heightfield
from that camera into a 512 x 120 panorama (0.7 deg per column, 0.36 deg per
row), shades it (height ramp, surface normal lit, distance haze) and writes it as
a 256-colour index table in `src/data/mountains_panorama.h`.

Site "Mountains" (index 4): 150 m ridge, 45 deg launch release, PicaSim's
panorama as the backdrop, no thermals, a shear layer at the crest (35 % of wind
speed 40 m below it, 100 % at it) and sink in the lee.

What the photo costs, measured on the panel
- Colour depth matters more than resolution. Sampled as RGB565 straight from
  flash, raster was 25.7 ms; the same coverage from a palette index table was
  15.4 ms. The panorama is 61 KB, so it is also copied out of flash into RAM when
  the site is selected (a per-pixel flash read measured 29 ms a frame).
- With the RAM copy, an A/B from an identical launch (same camera, same slope,
  `tools/photo_ab.ps1`): 13.5-14.8 ms with the panorama, 13.0-19.5 ms without.
  The panorama fill itself, timed directly, is 0.1-4.2 ms depending on how much
  of the screen it covers. It does not move the frame rate.
- Earlier numbers that showed a 10 ms difference were flight-state artefacts: the
  raster depends on how much mountain is on screen, and the two phases were at
  different points of the flight.

Bugs found
- The attitude window renders first on the *same* renderer and clears the
  panorama for its flat offscreen target, so the main frame lost its backdrop.
  The backdrop is now selected after that pass, just before Flush.
- The `F` debug toggle outlived its measurement: opening the port with DTR low
  does not reset the board, so a toggle left on looked like a renderer bug for
  several builds. It now resets on every site change.
- The ASW15 needed 45 m of release height on a 60 deg face, not 25 m (it hit the
  slope at 3.9 s). Launch height is now per site (`TerrainStyle::launchAgl`).

Verification
- C10: the DS air is what it claims - wind 3.6 m/s 40 m below the crest vs 8.0
  at it, lee -1.8 m/s, windward slope +1.8 m/s.
- C1: every plane flies every site (ASW15 survives 20 s on the Mountains).
- Q1/Q1b skip the DS site, like the flat one: it is flown, not trimmed, and a
  model left alone spirals into the hillside.
- Device: Mountains 11-16 fps (raster 14-33 ms as the slope fills the screen),
  Field unchanged at 17-19 fps, ridge sites unchanged.

Honest limit: the shear is real and measurable (the ASW15 reached 46 m/s on a
fixed dive-climb input with shear vs 31 m/s without), but the site is not tuned
as a DS trainer and no lap circuit is demonstrated.

## v0.34 - the MountainsDynamicSoaring photofield

Requested: PicaSim's "scenery mountains dynamic soaring site (panoramic)". In
PicaSim that scenery is a pair - MountainsDynamicSoaring3D and
MountainsDynamicSoaringPanoramic - and the panoramic one is a cubemap: six
JPEG faces per detail level, drawn around the camera
(Skybox::RenderUpdate), with the observer pinned to the panorama camera
(Terrain.cpp reads cameraPos from Panorama.xml and Observer.cpp skips the
1.65 m eye offset for TYPE_PANORAMA). The v0.33 "photo field" was a heightfield
raycast, not a photofield; this version is the real thing.

What was built
- `tools/bake_cubemap.py`: PicaSim's six cube faces -> one equirectangular
  palette-index table (1024 x 512, 0.35 degrees per texel, full sphere,
  zenith to nadir). The face mapping is taken exactly from Skybox.cpp's vertex
  and UV arrays plus its per-face rotations (right 270 about Z, back 180,
  left 90, up 270 about Y, down 90 about Y) - front is +X with u toward -Y and
  v toward -Z, "x is forward".
- Sixth scenery, "MtnPhoto": flat ground, the photograph as the whole
  backdrop, no thermals of its own ridge (it has a thermal field like Field),
  and pilot-view only.
- View lock: `ViewLockedForScenery()` in content.cpp. Selecting a photofield
  forces pilot view, the VIEW row shows "Pilot (lock)" and cannot change it,
  and the view you had comes back when you leave the site.

Measured on the panel
- The table is 512 KB and lives in flash: the largest block the ESP32 heap can
  give is 110 KB (measured with ESP.getMaxAllocHeap()), so a 1024 x 512 table
  cannot be held in RAM at all. Sampling from flash costs 3.9 ms of raster a
  frame (13.5 ms against 9.6 ms with the backdrop off, identical relaunches) -
  about a tenth of the frame. Flash is not the limit: 2.4 MB of the 3 MB app
  partition is free.
- At 512 x 192 in RAM (96 KB) the cost was 1.5 ms but a texel covered 3.4
  screen pixels; at 1024 x 512 it covers 1.7. The heap now keeps its 96 KB.
- Colour depth matters: 16-bit RGB565 texels cost 10 ms more than 8-bit
  palette indices (25.7 vs 15.4 ms raster in the v0.33 experiments).

Bugs found
- The face basis was wrong: right/left were swapped and both caps had v along
  the wrong axis. A seam score cannot tell a mirror from the truth (both are
  seamless), which is why it took the actual source arrays to settle it.
- The shared panorama allocation ran for the flash-resident photo too and
  failed at 512 KB, silently leaving no backdrop.
- v0.33 shipped a duplicated `photoOff` (a local shadowing the global) and two
  `F` handlers that cancelled - the debug toggle did nothing.

Verification
- C11: every column has ground below and terrain across the middle, and 0.0 %
  of rows across the four cube-face boundaries differ by more than 120/255 -
  the six faces join.
- C12: photofield sceneries are pilot-locked, ridge sceneries are not.
- Device: A/B frames from identical relaunches differ over the whole screen
  with the photograph on vs off; heap 223 KB with no panorama buffer.

## v0.35 - Alpine rim seam, launch heading, ASW15 elevator

- Terrain rim: the outer ring of the hill mesh faded to a fixed haze colour,
  but the backdrop behind it is a gradient (sky above the horizon, haze to the
  valley below), so on the steep sites the rim showed as a seam - alpine looked
  worst. The backdrop colour is now a shared function of elevation
  (`Renderer::BackdropColourAtRow/AtElevation`) used both by Flush and by the
  mesh's fog, so the rim lands on exactly the colour behind it.
- Launch heading: on flat ground (Field, MtnPhoto) the glider is thrown into
  the wind, 90 degrees from the contour launch the sloping sites keep. Measured
  on the device: with the wind blowing +x, x goes 53 -> -7 -> -12 after launch.
- ASW15 elevator: measured at full stick (pc/ele_speed.cpp) - initial pitch
  rate -41 deg/s at 16 m/s and -95 at 28 m/s, against -280..-320 for the Weasel:
  low speed only explains part of it (it settles at 18.5 m/s from a 16 m/s
  throw, below its 24-26 m/s trim). The elevator throw is now a per-plane value
  (`PlaneStyle::elevatorThrow`, applied inside the glider because the stick is
  clamped to +-1), 1.8 for the ASW15, others 1.
- Crash detection, investigated against PicaSim: PicaSim is a Bullet rigid
  body; after each step it compares the centre-of-mass velocity and angular
  velocity before and after, and sets a crash flag when the change exceeds
  per-aeroplane thresholds scaled by model size (AeroplanePhysics.cpp), plus an
  undercarriage flag from wheel suspension force. It is an impact test, not a
  proximity test. Our port is geometric (CG and wing tips within 0.2 m of the
  ground and speed over 3.5 m/s). Adopting the impact idea (crash on sink rate
  at contact, not on mere proximity) is the next step; it is not in this build.

## v0.36 - photo frame and DSM satellite bind in Radio Setup

Photofield (MtnPhoto) follow-up to v0.34-v0.35:

- The photofield ground is PicaSim's MountainsDynamicSoaring panorama
  heightfield (129 x 129 at 20 m, `src/data/ds_heightmap.h`): the glider
  collides with the photographed valley (C13/C14/C15) instead of a flat plane.
  Slope lift uses a 15 m stencil on the heightfield (`LiftStencil`), the lift
  sign is `+w . grad h` (air climbs the face the wind runs into), and the fuel
  is ridge lift plus the dynamic-soaring shear - no thermals on the photofield.
- `Terrain::WindDirection()` carries the scene's own wind bearing (PicaSim
  Panorama.xml `windBearing -45` -> air toward azimuth 135); the launch is
  `-WindDirection`, i.e. azimuth -45 out over the valley. Analytic sites keep
  deriving the wind from the fall line.
- The photo backdrop is sampled with the exact `atan` projection angle and
  the scene's azimuth rotation (`photoAzOffset`, -90 degrees, measured against
  the heightfield silhouette by `tools/photo_align.py`); the old linear
  field-of-view fraction was several degrees out at the edge of the pilot lens.
- The pilot eye is pinned to the panorama camera point (PicaSim skips the eye
  offset for TYPE_PANORAMA) and the ground view keeps the authored lens
  (`kChaseFov`) on photofield sites instead of auto-zooming. MtnPhoto's
  `launchAgl` is 0: releasing the glider 8 m above the pilot eye made the fixed
  eye stare up at the sky (aim pitch +38.7 deg at 1 s; now +6.7 deg).

DSM satellite bind in the Radio Setup menu (the terminal-only reference is
the owner's StickTime CYD port):

- `src/host/dsm_bind.h`: the wizard as pure state - wait for unplug (line low),
  wait for replug (line high), settle 50 ms, fire one pulse group (3 / 5 / 9
  for DSM2 1024/22 ms, DSM2 2048/11 ms, DSMX 2048/11 ms), listen for frames.
  No repeating-pulse fallback and no 8 s blocking routine.
- `src/host/dsm.cpp`: detaches UART1, watches GPIO 27 with a pull-down, sends
  exactly one 120 us low/high pulse group, then restores the receiver UART on
  success, failure or cancel. `src/main.cpp` polls every 1 ms while the line is
  watched and freezes the static panel frame (a render costs ~40 ms and would
  miss the satellite's bind window); serial `B` starts and `C` cancels.
- `src/ui/radio_page.*`: BIND/STOP button, protocol segment (3/5/9) and a
  status line; a stray outside tap does not close a running bind, status text is
  kept inside the 31-character overlay limit.
- Checks: `pc/bind_test.cpp` B1-B8 (state transitions, one group at 50 ms,
  no second group, frames complete, both timeouts, cancel, protocol set) and
  `pc/radio_test.cpp` R8-R10 (hit zones, cycle, start/stop, outside tap, text
  length). Verified on the device: Radio Setup page renders the BIND row,
  `B` enters the waiting state, `C` restores the UART and flight frames.

## v0.37-v0.43 - correctness, frame budget, HUD and scenery programme

Written 2026-12-18 after the v0.36 inspection and the owner's follow-up
requirements. This is the working plan for the next sessions: finish one
version at a time, run `tools\check_fast.ps1` green, verify the device checks,
commit and tag before moving on. Do not start a visual feature before the
correctness gate it depends on is green.

### Inspection findings that drive the plan

1. **The photo field pans the wrong way.** The 3D projection puts increasing
   world azimuth to the left of screen (`Camera::Update`: right = forward x up;
   `ProjectPoint`: +x is screen right). The panorama lookup in
   `Renderer::Flush` adds the column angle to the heading (`th = azBase +
   atan(...)`), so panning right slides the photo right instead of left. The
   old analytic skyline lookup has the same sign error. PicaSim's
   `Skybox.cpp` and both bakes use the same convention as our 3D engine, so
   the fix is world azimuth of a pixel = heading - atan((x - centre)/focal),
   and the table lookup uses that minus `photoAzOffset`.
2. **The photo is mapped as a flat cylinder.** `el = pitch + atan((cy-y)/focal)`
   is exact only on the centre column. At the pilot lens edges it is ~3 deg
   out at 20 deg elevation (about 15 px), so the image warps as the camera
   pans/pitches. The lookup must use the actual camera ray direction per
   pixel (or an approximation whose error is proven below 0.25 deg).
3. **Nothing occludes the glider behind the photo's hills.** MtnPhoto draws
   no ground geometry (`side = 0`) and has no depth pre-pass. The glider
   collides with the heightfield but is drawn over the photo even when the
   terrain is between the fixed photo camera and the glider. A depth-only
   heightfield pass (or an equivalent exact camera-fixed depth lookup) is
   needed.
4. **The alignment tool cannot tell the correct orientation from a mirror.**
   `tools/photo_align.py` searches rotation only, and its median error is
   3.91 deg for the current orientation vs 4.04 deg for a mirror. It must
   score both orientations using only well-covered rays and report a clear
   winner; the declared -90 deg must stay selected.
5. **RC channel order is wrong for AETR transmitters and RESET undoes it.**
   `src/host/dsm.cpp` pre-sorts satellite channels as TAER. With a TX that
   sends AETR and throttle low, CH2 (elevator) is pinned. The Radio Setup
   page also shows post-sorted axis numbers, and the menu RESET restores the
   radio defaults. Presets must map raw transmitter channels to axes,
   RESET must leave radio setup alone, and saved old settings must migrate
   without changing TAER behaviour.
6. **Frame budget is dominated by the software pipeline and physics.**
   v0.36 device baseline (`[sim]` log while flying, dev build):

   | Site | fps | build | raster | push | attitude window | outside render |
   | --- | --- | --- | --- | --- | --- | --- |
   | Meadow | 15 | 13.2 ms | 14.1 ms | 20.3 ms | 6.8 ms | ~18 ms |
   | Coast | 15 | 13.3 ms | 16.7 ms | 20.5 ms | 6.8 ms | ~16 ms |
   | Field | 17 | 10.0 ms | 11.7 ms | 20.3 ms | 6.8 ms | ~16 ms |
   | MtnPhoto | 15 | 8.8 ms | 16.2 ms | 20.6 ms | 6.3 ms | ~21 ms |

   The outside-render gap is the physics/input/serial work (~3-4 ms per
   physics step at 200 Hz substeps). At 15 fps the frame cap is 50 ms, so
   flight runs at ~75% real time. Rasterisation and push each cost about
   15-21 ms; the attitude window is rendered every frame even at 80x48.
7. **Small leaks and stale diagnostics.** Switching from the RAM panorama
   (`Mountains`) to the flash photo (`MtnPhoto`) does not free the 60 KB
   panorama buffer. The boot banner still says version 0.9.

### Cross-cutting rules for this programme

- Every version gets PC gates first, then a device check with numeric logs
  and a frame dump for any visible change. No "working" claim without a
  command output.
- Keep `tools\check_fast.ps1` as the fast gate; add a full self-check script
  only if device-independent tests grow beyond the fast set.
- Never reduce render resolution, never replace the proven TFT_eSPI band
  push path (v0.18/v0.19.1), and keep the 80 MHz SPI setting.
- Analytic sites must keep their current flight feel; amplitude/lift checks
  in `pc/wind_test.cpp`, `pc/soar_test.cpp`, `pc/quality_test.cpp` are the
  regression oracle.
- No blocking waits in the game loop; no foreground processes; preserve
  unrelated untracked `pc/` probe artifacts.

### v0.37 - photo projection, alignment and occlusion

**Scope**
- Fix the panorama azimuth sign: pixel ray uses heading minus the exact
  `atan((x+0.5 - centre)/focal)` angle; apply `photoAzOffset` after that;
  use the same convention for the analytic skyline lookup.
- Replace the flat-cylinder elevation formula with true spherical sampling.
  Preferred implementation for the CYD: precompute per-frame/per-column ray
  parameters from the camera basis and use a small baked or polynomial
  approximation, with measured worst-case direction error <= 0.25 deg over
  the full pitch range; if that cannot hit the budget, sample each pixel
  from the camera ray using the existing `cam_.view` rows. Verify the
  mapping against the 3D `ProjectPoint` projection, not just by eye.
- Add a depth-only terrain pass for `photoHeightfield` sites: build only the
  heightfield triangles needed by the current view (or a precomputed
  frustum-visible mesh), draw them into the depth buffer with no colour
  write, before the glider/shadow. It must never paint over the photo and
  must not affect non-photo sites. Respect `MAX_VERTS`/`MAX_TRIS` by culling
  to the visible heightfield subset.
- Rewrite `tools/photo_align.py` to evaluate rotation and both mirror
  orientations, using only columns whose heightfield rays stay in the table
  for a meaningful distance; print top candidates for each orientation and
  fail/report if the declared rotation is not the best clear winner.
- Free the RAM panorama buffer when switching to a flash photo or another
  non-RAM photo; keep heap flat across repeated Mountains -> MtnPhoto
  switches.
- Update boot version banner to the current build version.

**Implementation notes**
- `src/render/renderer.cpp`: `photoAz[x]` becomes a function of screen x
  with negative angle; `photo_el` becomes per-pixel or a table computed from
  the true ray; `skyRow` uses the same negative angle. Check that the
  `vel`/`az` index is wrapped into [-pi, pi) before binning.
- `src/terrain.cpp`: for `photoHeightfield`, add a depth-only heightfield
  mesh (a coarse grid is acceptable only if its silhouette error is
  measured; otherwise cull a finer grid to the view frustum). Reuse
  `HeightfieldHeight`; never write colour.
- `src/render/renderer.h/.cpp`: add `AddDepthTriangle` and a depth-only flag
  on stored/clipped triangles; rasteriser updates only the depth buffer.
- `tools/bake_*` and `src/data/ds_panorama.h` stay in their current table
  convention (column azimuth increases with world azimuth; offset -90 deg).

**Tests / acceptance**
- New PC test `pc/photo_test.cpp` (add to `check_fast.ps1`):
  1. synthetic panorama of bright dots at known world directions; render
     the pilot camera at several yaws (-90, -45, 0, 45, 90, 135) and pitches
     (-20, 0, +20 deg); each dot centroid must be within 1.5 px of
     `ProjectPoint` for the same direction (true spherical mapping).
  2. pan right by +10 deg and assert every photo dot moves left by the
     corresponding pixel offset (no mirror).
  3. flat-cylinder regression: at a 20 deg elevation dot near the screen
     edge, prove the old formula would fail the same tolerance.
  4. occlusion: place a highly visible marker behind the heightfield hill
     and one in front; behind marker absent, front marker present; photo
     pixels outside marker unchanged (depth-only writes no colour).
  5. alignment: run `tools/photo_align.py` and assert declared -90 deg is
     the clear best unmirrored rotation (margin over mirror and next-best
     rotation to be printed and enforced).
  6. heap/flat switch test on PC where possible; device log confirms heap
     returns after Mountains -> MtnPhoto -> Mountains.
- Device: dump frames at 0, 1, 2, 5 s after launch on MtnPhoto and compare
  against a PC reference render; check the photo moves opposite to a yaw
  change; check a turn toward the hill hides the glider at the silhouette.
- Re-run all existing content/wind/quality gates; no regression.

### v0.38 - radio presets, channel order and RESET isolation

**Scope**
- Add a channel-order preset selection in Radio Setup (and a serial test
  hook): `AETR` (default for the owner's TX? keep TAER default to preserve
  existing behaviour; owner can select AETR once), `TAER`, `RETA`, and
  `CUSTOM`. Presets map raw transmitter channels 1-4 to axes AIL/ELE/RUD/THR.
- Channel numbers on the page mean physical transmitter channels 1-4.
  Remove the satellite pre-sort assumption from `src/host/dsm.cpp`; parse
  raw channels and apply the selected preset in `src/radio.h/.cpp`.
- `CUSTOM` is selected automatically when an individual channel mapping is
  edited; individual editing remains available for compatibility.
- RESET in the main menu restores flight settings only (plane, view,
  attitude window, HUD, scenery, wind, turbulence, expo). It must never
  touch channel order, invert, trim or bind protocol. Radio setup has its
  own per-axis defaults/trim reset (TRIM with sticks centred resets trim).
- Migration: existing NVS radio settings load with the old effective
  behaviour (compute one-time mapping from legacy TAER storage); new
  preset stored under a new NVS key, old key ignored after migration.
- Clarify invert semantics per axis after preset mapping and cover with
  tests.

**Tests / acceptance**
- `pc/radio_test.cpp`: preset table assigns every raw channel to the right
  axis for AETR, TAER, RETA; custom transition; invert and trim still apply
  after mapping; legacy storage migrates to the same effective values;
  requesting RESET from content/menu tests leaves all radio fields intact
  while resetting flight fields.
- `pc/content_test.cpp` C5 updated: RESET restores flight defaults but not
  radio channel order/invert/trim; a re-open/reboot-equivalent save/load
  keeps the selected preset.
- Device: set AETR, centre sticks with throttle low -> all axis bars centre
  and throttle reports low, no pinned elevator; move each stick and verify
  only its own bar moves; press RESET and confirm channel order remains.

### v0.39 - frame budget, real-time simulation and raster fast paths

**Scope**
- Instrument physics/step time in `[sim]` (build vs physics vs render vs
  push); record baseline for all six sites.
- Optimise the hot path of `Glider::Update`/`ApplyPanelForces` (avoid
  repeated trig/pow/divisions, precompute per-panel constants where safe,
  reduce per-step aerofoil work) while preserving trajectories. Target
  >= 2x physics throughput and keep positions within 0.05 m / speed within
  0.01 m/s over a 20 s reference trajectory.
- Make the simulation advance in real time at low fps: step budget based
  on elapsed wall time, cap only to avoid spiral-of-death, never silently
  run flight at 75% speed at 15 fps. Test with simulated 15 fps loop.
- Render the attitude window (PIP) at half rate or only when its camera/
  pose changes enough; it currently costs ~6.3-6.8 ms every frame. Any
  reduction must keep the PIP test and visual update acceptable.
- Raster fast paths: early reject fully occluded/behind patches, skip
  needless clipping/setup, optimise photo backdrop lookup and luma/palette
  reads, and cull non-visible heightfield triangles. Do not reduce
  resolution or change the proven band push path.
- Optional experiment (only if clean): overlap display push with next
  band raster using DMA; ship only if `Y` band self-test and 200 frames are
  identical to the baseline, otherwise revert and record.

**Tests / acceptance**
- Existing raster/band tests unchanged and green.
- New `pc/physics_test.cpp` reference trajectory gate: fixed inputs over
  20 s across planes/sites; assert position/speed tolerances before vs
  after optimisation.
- New simulated-frame-rate test: 10 s wall time at 15 fps yields 10.0 s
  flight time within 1%; no runaway substeps.
- Device `[sim]` table: physics cost and fps for all six sites; target
  >= 20 fps on every site without dropping triangles, at the same visual
  quality. Record before/after numbers in this roadmap.

### v0.40 - menu scrolling, HUD toggle and in-flight setup access

**Scope (owner's four requirements from v0.36 review)**
- Add `HUD` setting row (`On`/`Off`, persisted in NVS, default `On`).
  Off hides: speed/height/climb card, flight timer/best, CORE/SINK line,
  wind vane, input name, and developer fps readout. Still visible: the
  attitude window (its own row controls it), stick ring while touching,
  and crash message. Toggle must work in flight and at the start screen.
- Make the main menu scrollable so more rows fit: fixed footer with
  RESET and RESUME always visible; scrollable list above for PLANE, VIEW,
  ATTITUDE, HUD, SCENERY, WIND, TURB, EXPO, RADIO (and any future rows).
  A thin scrollbar shows position. Swipes/drag scroll by whole rows; a row
  changes only on a tap that was not a drag. Two serial keys (`[`/`]` or
  documented equivalents) scroll for test tools.
- RESET in v0.38 semantics: flight settings only, never radio setup.
- Make SETUP accessible in flight without a permanently drawn button: a
  single tap outside the touch-stick circle opens the menu (or the
  alternative two-tap reveal; choose one and test it). Taps inside the
  stick circle only move sticks and never open SETUP. A drag never opens
  SETUP. Close with RESUME, a tap outside the panel, or 30 s inactivity.
  Make sure accidental thumb hits near the stick cannot open it; show a
  brief visual hint on boot/start instead of a persistent overlay button.
- Start screen in the same style (can be split into v0.41 if layout work
  is long): title, version, selected plane/site, buttons FLY / SETUP /
  RADIO, paused simulation, redrawn only on input.

**Tests / acceptance**
- New `pc/menu_test.cpp` or expanded `content_test.cpp`:
  all rows reachable at both scroll ends; footer always hit-testable;
  HUD toggle state persists and hides/shows exactly the listed elements;
  drag does not activate a row; reset does not touch radio; setup tap
  inside stick circle does not open, outside opens, drag does not; timeout
  closes; RESET/RESUME work at scroll extremes.
- Device: frame dumps of menu top/bottom, HUD On/Off, setup closed/open;
  touch each footer button and scroll gesture; verify no accidental menu
  open from stick area.

### v0.41 - HUD redesign and start screen visuals

**Scope**
- Replace the black banner HUD with a legible overlay matching the menu
  palette: navy translucent/toned panels, slate rows, green title/lift,
  orange sink, white labels, yellow values. No opaque black rectangles on
  the flight view.
- Layout proposal: top-left compact card (speed, AGL, climb + bar),
  top-centre flight timer/best with wind vane, top-right attitude window
  with small input label; fps only in dev builds. Keep all text within
  the 31-character overlay limit; any text directly over sky gets a thin
  navy outline/shadow. Must not overlap the PIP, setup tap region, or
  stick ring.
- Start screen with PICASIM title, version, plane/site summary, FLY /
  SETUP / RADIO buttons; optional simple sky/terrain preview behind it.
- Ensure HUD remains readable on bright sky/photo scenes and with HUD
  layer off (only allowed items hidden).

**Tests / acceptance**
- `pc/hud_test.cpp`: assert no opaque black overlay rectangles in flight
  HUD; text lengths <=31; bounding boxes avoid PIP/stick/start buttons;
  HUD On/Off element visibility list matches exactly; overlay budget
  headroom reported.
- Device frame dumps of start screen, Meadow flight, MtnPhoto flight; HUD
  render cost increase <= 1 ms raster over v0.39 baseline. Owner reviews
  frames before tag.

### v0.42 - scenery detail (measured, incremental)

**Scope**
- Add visual richness only where the measured frame budget allows:
  varied ground colour per mesh vertex/shading in gullies, smoother sky
  gradient, a few distant clouds/ridge layers, denser near-camera terrain
  or improved heightfield near mesh, better wing/glider shading if cheap.
- Each item ships independently with its own before/after raster/fps
  numbers and frame dump; drop or defer any item that costs > 1.5 ms raster
  or reduces any site below the v0.39 floor.
- Never increase `.bss`/heap beyond safe limits (`heap` free target
  >= 140 KB while flying on all sites; no `.flash.rodata` static data).

**Tests / acceptance**
- Per-item cost table and visual dump; all existing content/quality gates
  green; all six sites measured after each item; no crash or heap
  regression.

### v0.43 (optional) - display push overlap

- Only if v0.39-v0.42 leave the panel push as the bottleneck, implement
  DMA/overlap of band push with rendering behind a compile/runtime flag;
  verify `Y` band self-test, 200 consecutive identical frames, no garbling
  when logs interleave, and measure fps. Revert immediately if any pixel
  or timing regression appears.

### Version order and commit rule

| Version | Theme | Primary gate |
| --- | --- | --- |
| v0.37 | photo projection + occlusion + alignment | `pc/photo_test.cpp`, `photo_align.py`, device frames |
| v0.38 | radio presets + reset isolation | radio/content tests + TX stick check |
| v0.39 | frame budget + real-time physics | physics trajectory + device fps table |
| v0.40 | menu scroll + HUD toggle + setup access | menu/content touch tests |
| v0.41 | HUD/start screen visuals | hud test + device frames |
| v0.42 | scenery detail | per-item cost + regression gates |
| v0.43 | optional push overlap | self-test + 200-frame identity |

For every version: edit only intended files (do not `git add -A`; preserve
untracked probes), run `tools\check_fast.ps1` green, perform the listed
device verification with COM5 free, then commit with
`-c user.name="OpenCode" -c user.email="opencode@local"` and tag
`v0.xx-<feature>`.

### v0.37 implementation record (2026-12-18)

Implemented and verified; tag `v0.37-photo-projection`.

**Changes**
- `src/render/renderer.*`:
  - Photo lookup uses true spherical rays: azimuth uses `yaw + azOffset -
    atan((x-centre)/focal)` (minus sign; the old plus sign mirrored the pan),
    and elevation/azimuth are sampled from the real view ray rather than a
    flat cylinder.
  - Fast path: exact spherical bin coordinates at 16-pixel screen knots,
    bilinearly interpolated in fixed-point Q8 integer units; pixel pairs share
    one index/palette lookup and one 32-bit store (the v0.18 path). Cells whose
    corner azimuth spread exceeds 22 degrees (only around the zenith/nadir in
    steep views) use exact per-pixel rays with a fast hardware-float atan
    approximation (max error 0.014 deg). Measured direction error of the grid
    is <= 0.23 deg up to a 70 degree lens; pole cells cover the rest.
  - Analytic skyline lookup uses the same negative sign convention.
  - Added depth-only triangles (`AddDepthTriangle`) and a depth-only raster
    path that writes depth without colour; it runs before the colour pass and
    is clipped to the colour geometry's screen bounding box. Sorting is now a
    shell sort (n log n) instead of O(n^2) insertion sort.
- `src/terrain.cpp`: `AddPhotoOccluder` builds a frustum-culled depth-only
  heightfield mesh within 500 m of the eye for `photoHeightfield` sites.
- `src/main.cpp`: `configure_photo` frees the RAM panorama when switching to
  the flash photo (heap flat across Mountains <-> MtnPhoto); palette copied to
  a 512-byte RAM array; boot banner reports 0.37.
- `tools/photo_align.py`: improved terrain classifier (ten consecutive terrain
  rows, dark non-blue rule), meaningful-coverage mask (peak at least 100 m
  inside the table, ray inside > 650 m), scores both orientations, verifies
  the declared -90 deg rotation and fails on a non-clear winner.
- `pc/photo_test.cpp` (added to `tools/check_fast.ps1`): P1/P1b spherical dots
  vs `ProjectPoint` at six yaws, three pitches plus steep pitches; P2 pan
  direction both ways; P3 flat-cylinder regression sensitivity; P4a synthetic
  depth-only/occlusion; P4b real MtnPhoto heightfield occlusion.
- `pc/content_test.cpp` C14 now uses the raw 513x513 heightfield and mirror
  scoring like the Python tool, so a mirrored or mis-rotated bake fails.

**Verification (all run, all green)**
- `tools\\check_fast.ps1`: exit 0. Raster band tests, sun/ground, camera, all
  wind/content/radio/bind/attitude/soar/quality gates pass.
- `pc/photo_test.exe`: P1 54 dots worst 0.87 px; P1b steep pitches -85/-70/
  +70/+85 worst 0.54 px; P2 turn right dx -44.0 (projected -43.8), turn left
  +44.0 (+43.8); P3 old flat-cylinder error 2.21 deg at 18.1 deg elevation,
  new centroid error 0.86 px; P4a behind marker 0 red / 76800 background,
  front 2401 red / 74399 background / 0 other; P4b MtnPhoto ridge hit at
  162 m (az 27 deg): behind 0 red / 76800 background, front 81 red / 76719
  background.
- `python tools\\photo_align.py`: usable coverage 741/1024 columns (72%);
  normal best -90.0 deg (0.553 deg median error), next -91.0 (0.605), -89.0
  (0.710); mirrored best +9.0 (0.899); declared -90 normal 0.553 vs mirrored
  5.711; OK.
- C14: usable 741/1024; normal best -90 (0.553), declared -90.0 (0.553),
  mirror best +9 (0.899), mirror at declared 5.711 deg -> PASS.
- Device (`cyd2usb`, COM5): boot banner `=== PicaSim CYD 0.37 ===`; MtnPhoto
  frames dumped to `pc\\device_v037_mtn_launch.png`, `_2s.png`, `_5s.png`
  show the pilot-view photo valley/hills, glider, HUD and attitude window.
  `[sim]` on MtnPhoto: drop 0, verts 730 at launch, heap 215576; heap flat
  across Mountains -> MtnPhoto -> Mountains -> MtnPhoto: 154068 -> 215524 ->
  154068 -> 215524 (RAM panorama freed and reallocated at the same block);
  launch raster ~39 ms, later ~24 ms, fps 11-12 (v0.36 baseline was 15 fps/
  16.2 ms raster). The MtnPhoto launch depth occluder and the per-pair
  spherical photo fill are the remaining costs; v0.39 owns the frame budget.
  Field/Mountains overhead views stay at 11-14 fps (no 360 ms slow-path
  spike).

**Known follow-ups for v0.39**
- MtnPhoto fps regressed from 15 to 11-12; photo backdrop fill measures about
  17 ms (old flat cylinder was ~10-12 ms) and the launch occluder pass adds
  about 10-16 ms while the glider bounding box is large. Meadow/Alpine/Coast
  remain 16 fps / ~13 ms raster.
- Field/Mountains overhead views sometimes add ~10-15 ms for flagged pole
  cells; FastAtan2f could be shortened or pole cells pair-sampled if needed.

### v0.38 implementation record (2026-12-18)

Implemented and verified; tag `v0.38-radio-presets`.

**Changes**
- `src/radio.h`: `RadioOrder` presets `AETR`, `TAER` (default), `RETA`,
  `CUSTOM`, `RadioSetOrder`, `RadioChannelsPreset`, `RadioEditChannel`
  (editing one channel switches to CUSTOM) and `RadioMigrateLegacyChannels`.
  `ch[0..3]` now always mean physical transmitter channels 1..4.
- `src/host/dsm.cpp`: removed the hard-coded TAER pre-sort; the satellite
  decoder publishes raw channel ids unchanged in `dsm.ch[0..11]`, matching
  S.Bus and the Radio Setup CH1..CH4 labels.
- `src/ui/radio_page.*`: added the ORDER segment row (`< AETR >` etc.) at
  y=25..44; axis rows moved to y=46 + row*24; bind/buttons unchanged. Tapping
  ORDER cycles AETR -> TAER -> RETA -> CUSTOM; CH-/CH+ set CUSTOM.
- `src/main.cpp`: new NVS key `rord` plus `m0..m3` physical channels. Legacy
  `m0..m3` (old pre-sorted indices) migrate once through the old decoder map
  to physical channels and the matching preset/CUSTOM, then save `rord`.
  Default is TAER with the existing aileron/elevator invert defaults. Main
  menu RESET no longer touches radio settings. Serial `O` cycles the preset;
  `Q` prints order/channels/invert/trim. Boot banner is 0.38.
- `pc/radio_test.cpp`: R1 default TAER; R2 AETR/TAER/RETA tables; R2b CUSTOM
  transition; R2c legacy migration equals the old effective axis oracle;
  R3-R5 after-mapping invert/trim/throttle; R6/R6b page rows and ORDER
  segment; R7-R10 unchanged bind checks.
- `pc/content_test.cpp` C5c: menu RESET resets flight fields only and leaves a
  radio preset/invert/trim intact; a named preset reloads its table.

**Verification**
- `tools\\check_fast.ps1`: exit 0, all gates green.
- `pc/radio_test.exe`: all R1-R10 pass, including R2c legacy migration and
  R6b ORDER cycle; R1 reports `AIL 2, ELE 3, RUD 4, THR 1`.
- `pc/content_test.exe`: C5c PASS `flight reset 1, radio intact 1, preset
  reload 1 (order AETR)`.
- Device (`cyd2usb`, COM5): boot banner `=== PicaSim CYD 0.38 ===`.
  Serial `Q`: `order AETR, ch 1 2 4 3, inv 0 1 0 0, trim 0 0 0`.
  Serial `O` cycles `TAER -> RETA -> CUSTOM -> AETR` with the matching
  channel tables. Radio Setup page taps: selecting AIL and CH+ logged
  `order CUSTOM, AIL: ch 2`; tapping ORDER returned `AETR` and cycled
  `TAER`, `RETA`, `CUSTOM`, `AETR`. Menu RESET tap logged flight defaults and
  `Q` afterwards still read `order AETR, ch 1 2 4 3, inv 0 1 0 0,
  trim 0 0 0` (radio untouched).
  Frame dump `pc\\device_v038_radio_aetr.png` shows `ORDER < AETR >`,
  `AIL CH1 -8`, `ELE CH2 INV -5`, `RUD CH4 -8`, `THR CH3 -1024`: sticks
  centred, throttle low, no pinned elevator (the pre-v0.38 bug put low
  throttle on ELE).

### v0.39 implementation record (2026-12-18)

Implemented and verified; tag `v0.39-frame-budget`.

**Changes**
- `src/sim/fast_math.h` (new): hardware-float `Atan2` (degree-5 minimax,
  4.9e-6 rad), `Sin`/`Cos` (degree-13 odd polynomial + Cody-Waite 2*pi split),
  `Log2`/`Exp2`/`Pow` polynomials. ESP32 benchmark (`K`, removed): sqrt
  434 ns, libm powf 2770 ns, expf 1090 ns, sinf 1020 ns, atan2f 1209 ns;
  fast pow 608 ns, fast sin 359 ns, fast atan2 564 ns.
- `src/sim/flight.cpp/.h`: skipped the stall-drag expf when the aerofoil graph
  reports attached flow (turbulentDrag = 0); reused the airflow unit vector
  for drag, one cos/sin pair for both aspect ratios (sideslip sin/cos straight
  from airflow components, no atan2), cached per-panel flap aero extras while
  flapAngle is unchanged, reused the sin/cos of angle of attack when no flap
  delta is added, and replaced per-panel libm powf/atan2f/sinf with fast math.
  Wind is still sampled at every panel's own position: sampling once at the
  body changed turbulence phase enough to diverge >0.18 m over 20 s, so that
  attempt was reverted.
- `src/terrain.cpp/.h`: `Terrain::HeightAndGradient` computes the analytic
  ridge height with one fast exp2 and the old 2 m finite-difference gradient
  analytically via the exp(-e^2/s^2)*sinh(u)/u series (no extra expf);
  heightfield sites keep the exact 15 m finite-difference stencil.
- `src/sim/step_policy.h` (new) + `src/main.cpp`: `PhysicsStepper` accumulates
  the full frame wall time (capped at 0.25 s only as a spiral guard) and runs
  100 Hz fixed steps from it, so flight advances in real time instead of the
  old 0.05 s dt clamp (75% speed at 15 fps). Flight clock and thermals advance
  by the actual simulated time; camera smoothing uses frame time.
- Attitude PIP renders every other frame and immediately when switched on,
  reusing its buffer between renders.
- Renderer: bands reject text/image/line overlays that cannot touch them
  (most bands); photo fill uses vertical 2-row reuse when a table elevation
  texel is >= 1.55 screen rows tall (samples at the pair midpoint; MtnPhoto
  and 0.9-lens photo sites), nearly halving photo fill; heightfield occluder
  grid scan restricted to a conservative view-wedge bounding box (plus a 40 m
  square around the eye and 0.40 rad angular margin) instead of the full
  2500-cell 500 m square.
- `src/host/dsm.cpp`: non-blocking chunk reads via `Serial1.read(buf, n)`
  instead of per-byte `read()` (IDF UART driver call per byte cost ~2.3 ms a
  frame). `src/host/sbus.cpp`: `SbusEnd`; main shuts the unused S.Bus UART
  down while DSM frames are live and re-enables it on DSM timeout.
- `pc/physics_test.cpp` (added to `tools/check_fast.ps1`): P1 reference
  trajectories over 20 s for Weasel Meadow/Alpine, Ridge Coast, Micro
  Mountains, ASW15 Meadow, Weasel Meadow input and Weasel MtnPhoto against the
  pre-optimisation baseline; P2 15 fps stepping test; P3 long-stall cap.
- Boot banner 0.39.

**Verification**
- `tools\\check_fast.ps1`: exit 0 (all existing gates plus physics_test).
- `pc/physics_test.exe`: P1 PASS worst pos 0.0303 m (Weasel Alpine), worst
  speed 0.0027 m/s (limits 0.05 / 0.01); P2 PASS 10.000 s flight in 10.0 s
  wall at 15 fps, 6..7 steps/frame, dropped 0; P3 PASS 5 s stall -> 24 steps
  (cap 30), total 6.25 s.
- `pc/photo_test.exe`: all P1-P4b still pass with row pairing (worst dot
  0.84/1.04 px, P4b occlusion unchanged); C14/photo_align unchanged pass.
- Device physics: standalone `Glider::Update` microbench 443-451 us/step after
  optimisation (vs 0.78-0.94 ms/step in-frame baseline before). In-frame
  `[sim] phys` after is 0.61-0.81 ms/step on the analytic sites and 1.05 ms on
  MtnPhoto (I-cache pressure across the render frame accounts for the
  difference from the tight-loop benchmark).
- Device steady `[sim]` table (COM5, current build; fps/build/raster/push/pip/
  phys/in/loop ms):

  | Site | v0.36 fps / raster | v0.39 fps | build | raster | push | pip | phys/step | in | loop |
  | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
  | Meadow | 15 / 14.1 | 23 | 9.1 | 8.2 | 20.3 | 2.0 | 0.77 | 0.4 | 44.1 |
  | Alpine | n/a | 24 | 9.1 | 8.3 | 20.3 | 2.1 | 0.72 | 0.4 | 43.4 |
  | Coast | 15 / 16.7 | 23 | 9.4 | 8.2 | 20.3 | 2.0 | 0.77 | 0.4 | 44.4 |
  | Field | 17 / 10.0 | 24 | 5.7 | 9.5 | 20.3 | 2.2 | 0.81 | 0.4 | 41.6 |
  | Mountains | n/a | 22 | 9.2 | 11.9 | 20.3 | 1.9 | 0.61 | 0.4 | 47.4 |
  | MtnPhoto | 15 / 16.2 | 20 | 7.5 | 15.3 | 20.7 | 1.9 | 1.05 | 0.5 | 52.4 |

  MtnPhoto sits right on the 20 fps target (loop average includes launch
  frames); panel push (~20.3 ms) is now the single largest fixed cost and is
  the reason v0.43's optional push overlap stays on the roadmap. MtnPhoto
  frame dump `pc\\device_v039_mtn.png` verified after vertical row pairing.
  Radio/RC on device: DSM frames continue at ~91/s, resync 0; input dropped
  from 2.5 ms to 0.4 ms/frame with chunk reads and S.Bus gating.

### v0.40 implementation record (2026-12-18)

Implemented and verified; tag `v0.40-menu-hud-setup`.

**Changes**
- `src/ui/menu.h/.cpp`: scrollable 9-row list (PLANE, VIEW, ATTITUDE, HUD,
  SCENERY, WIND, TURB, EXPO, RADIO) with 8 visible rows, proportional
  scrollbar, fixed RESET/RESUME footer, and a `Press`/`Move`/`Release` touch
  state machine: a drag of >= tap slop cancels the row/footer tap and scrolls
  whole rows; actions only fire on release of a non-drag tap. `Touch` remains
  the single-tap compatibility path. `Menu::InStickZone` blocks the stick
  circle plus an 8 px guard; `Menu::TapOpensSetup` requires starting outside
  the zone and < 8 px movement; `Menu::IdleExpired` exposes the 30 s timeout.
  The always-visible SETUP button and `OnButton` are gone.
- `src/ui/menu.cpp` + `src/main.cpp`: HUD row On/Off (`Settings::hud`,
  0 = On default); NVS key `hud` loaded/clamped/saved; menu RESET restores it
  to On with the other flight settings. HUD Off skips `queue_hud` and the wind
  vane (speed/AGL/vario/CORE/SINK/timer/input name/fps), while the attitude
  window, `queue_touch_ring`, and crash message remain independent. A 6 s boot
  hint "tap outside stick: setup" replaces the persistent button.
- `src/main.cpp`: real touch flow opens the menu only on release of a
  non-drag tap outside the stick zone; taps inside the zone move the stick and
  never open the menu; drags never open it. Serial `[` / `]` scroll an open
  menu (for tools/tests); `[menu]` log includes `hud On/Off`.
- `tools` / tests: content_test C5/C5b/C5c/C5d/C7 updated for the footer,
  scrolling, HUD row, drag semantics, setup tap rules and idle timeout.

**Verification**
- `tools\\check_fast.ps1`: exit 0, all gates green (including content C5/C5b/
  C5c/C5d/C7 and all earlier radio/photo/physics/bind/quality gates).
- Device (COM5, boot banner `=== PicaSim CYD 0.40 ===`):
  - Synthetic tap inside stick `S 86 168` -> `[touch] 86 168 -> ail 0.00 ele
    0.00 held 1`, no menu opened; inside guard `S 150 168` likewise held 1.
  - Tap outside `S 250 60` -> `[menu] opened by setup tap`; frame
    `pc\\device_v040_menu_top.png` shows PLANE..EXPO, scrollbar and fixed
    RESET/RESUME footer; `]` logged `[menu] scroll 1`, `[` logged `scroll 0`,
    `]` again logged `scroll 1`; `pc\\device_v040_menu_bottom.png` shows
    VIEW..RADIO with footer unchanged.
  - HUD row at scroll 1 (`S 150 81`) logged `hud Off`; `device_v040_hud_off.png`
    shows flight with only attitude window/border (no HUD text/dials/input name/
    fps); HUD row at scroll 0 (`S 150 101`) logged `hud On`;
    `device_v040_hud_on.png` shows full HUD plus the boot setup hint and no
    permanent SETUP button.
  - Footer RESET tap logged `hud On` reset with the other flight settings;
    RESUME closed the panel. Opening via serial `M` and waiting 32 s logged
    `[menu] closed after idle`.
  - Previously captured `pc\\device_v040_hud_on.png` and `_hud_off.png` are the
    clean recapture after the first batch let two long serial frame dumps
    exceed the 30 s idle window.

### v0.41 implementation record (2026-12-18)

Implemented and verified; tag `v0.41-hud-start-screen`.

**Changes**
- `src/ui/hud.h/.cpp`: menu-palette flight HUD (navy cards, slate rows, white
  labels, yellow values, green lift/title, orange sink; no opaque black
  rectangles). Top-left card: speed, AGL, climb value + centred bar; top-centre
  card: flight timer, best time and wind vane; top-right small input-source
  card above the attitude window; fps readout only in dev builds. `HudData`,
  `HudVisibleFlags()` (single source of truth for HUD On/Off), `DrawBootHint`
  and `DrawCrashBanner` (navy banner, no black strip) live here. All HUD text
  is scale 1, fits the 31-character overlay limit and stays clear of the PIP
  frame and touch-stick ring.
- `src/ui/start_screen.h/.cpp`: PICASIM title, version (`config.h`
  `PICASIM_VERSION`), plane/site summary, best time and FLY / SETUP / RADIO
  buttons over the frozen 3D launch preview; Press/Move/Release touch handling
  with drag cancellation; full start-screen overlay drawn in the menu palette.
- `src/main.cpp`: boots to the start screen with flight paused and rendering
  skipped between inputs (`uiDirty`); FLY closes it and launches, SETUP opens
  the menu over it (RESUME/outside/idle returns to the start screen), RADIO
  opens Radio Setup (BACK returns). Start-button taps work through the same
  touch path as a finger; boot banner now reads `0.41` from `PICASIM_VERSION`.
  Flight HUD now uses `HudData`/`DrawHud`; PIP, stick ring and crash banner use
  independent visibility flags; the 6 s flight hint uses the navy card.
- `src/render/renderer.cpp/.h`: read-only `OverlayAt` snapshot API for tests;
  `OV_RECT` fills two RGB565 pixels per 32-bit store with clamped bounds once
  per rect; `OV_TEXT` has a direct scale-1 glyph fast path. HUD card drawing
  avoids hidden overdraw (slate panel + navy frame/gap strips, compact cards,
  dynamic input/fps label widths).
- `pc/hud_test.cpp` + `tools/check_fast.ps1`: H1/H1b palette/no-black/text
  limit/items, H2 exact On/Off visibility, H3 PIP/stick-ring avoidance, H4
  overlay budget headroom, H5 start-screen palette/title/version/summary/
  buttons, H6 button hit-testing/drag cancellation/consumption.
- `README.md`: documented start screen and redesigned HUD.

**Verification**
- `tools\\check_fast.ps1`: exit 0, all gates green including new `hud_test`
  (H1 PASS rects 15 texts 14; H4 PASS hud 33 full frame 46/96 headroom 50).
- Device (COM5, boot banner `=== PicaSim CYD 0.41 ===`):
  - Start screen frame `pc\\device_v041_start.png` shows PICASIM v0.41,
    PLANE/SITE summary, BEST and FLY/SETUP/RADIO buttons over the preview;
    static redraw-only-on-input verified by holding the start screen across
    serial idle periods.
  - Start buttons: `S 160 178` logged `[start] SETUP` (menu over start screen in
    `pc\\device_v041_start_menu.png`); `S 216 212` RESUME returned to start;
    `S 234 178` logged `[start] RADIO` (`device_v041_start_radio.png`);
    `S 276 207` BACK returned; `S 86 178` logged `[start] FLY`.
  - Frames on final build: `pc\\device_v041_hud_meadow.png` (Meadow chase,
    compact menu-palette HUD + hint), `device_v041_hud_mtnphoto.png`
    (MtnPhoto photo scene + HUD), `device_v041_hud_meadow_off.png` (HUD Off:
    only attitude window remains, no HUD layer).
  - HUD cost: deterministic relaunch runs on Meadow gave HUD On 15.84 ms vs
    HUD Off 15.26 ms raster = **+0.58 ms** (<= 1 ms budget; v0.39 HUD also had
    overlay cost, so the increase over the v0.39 HUD is no larger). Meadow
    pilot view raster 8.55 ms (7.8..10.5) at 23 fps vs v0.39 baseline 8.2 ms
    (+0.35 ms). MtnPhoto raster 15.23..15.70 ms at ~19-20 fps vs v0.39
    baseline 15.3 ms (within noise).

### v0.42 implementation record (2026-12-18)

Implemented and verified; tag `v0.42-scenery-detail`.

**Changes (itemised)**
1. **Varied ground colour / gullies** (`src/terrain.cpp`): `HillShadedColour`
   adds warm/dry patches and darker gully streaks from smooth world x/y
   functions, blended before peak snow and sun shading. The camera-independent
   base colour is cached per mesh vertex and invalidated only on style change
   (`sVertexBase`), so per-frame vertex setup is actually cheaper than v0.41
   (build ~-0.8 ms). No new flash rodata; cache is ~0.4 KB `.bss`.
2. **Smoother sky gradient** (`src/render/renderer.cpp`): three-stop eased
   top -> mid -> horizon gradient (`SkyGradientColour`) shared by the backdrop
   fill and terrain-rim fade (`BackdropColourAtRow`); replaces the linear
   two-colour ramp and constant haze above the horizon. Raster cost within
   noise (<0.2 ms); existing sun/ground checks pass.
3. **Distant clouds** (`src/render/renderer.cpp`): procedural ring of 10
   clouds (half low near the horizon for chase view, half higher for pilot/up
   views), each drawn as three overlapping shaded ellipses into the sky
   background before the 3D pass and clipped against the skyline rows. Only on
   analytic sites (`useSky && !photoOk`); photo sites keep their photographed
   sky and sun tests without a skyline stay cloud-free. No static table or
   persistent buffer (procedural placement + tiny stack projection list), so
   no `.bss`/flash-rodata growth. Cloud raster cost is within noise (<0.1 ms).
   An earlier static table/ellipse-cache version was removed after it enlarged
   `.bss` and hurt frame build cost.
4. **Denser near-camera terrain** (`src/terrain.cpp` + renderer helper):
   analytic hill mesh is now 14x14 vertices over the same world extent (step
   scaled by 12/13), giving smoother silhouettes/gully colour. Supporting
   optimisations keep the cost flat: `BackdropColourAtDirection` projects the
   rim-fade colour with the camera basis instead of `asinf`/`tanf` per vertex,
   and visual vertex height uses `fastmath::Exp2` with precomputed inverse
   scales. Trials: 17x17 dropped Meadow to 22 fps and Mountains raster to
   12.85 ms; 15x15 gave Mountains raster 13.85 ms / 21.2 fps; 14x14 keeps
   Mountains 22.0 fps / 12.45 ms. Heightfield near-mesh colour was deferred:
   MtnPhoto is a photograph, so adding colour geometry would cover the photo;
   its existing 500 m depth-only occluder is retained.
5. **Attitude glider shading** (`src/render/glider_view.cpp`): one body-up
   dot product per model sets top shade (0.72 + 0.35*upDot, clamped 0.35..1.0)
   and underside shade (0.56 - 0.18*upDot, clamped 0.30..0.78), replacing
   fixed 1.0/0.42. Level pose stays at the old top brightness; banking dims
   the top and inverted flight brightens the underside. Zero extra geometry
   and zero measurable raster cost.

**Per-item device measurements**
Protocol: COM5, dev build, menu RESET defaults (Weasel, Meadow/Chase, wind 6,
HUD On), `V` to Pilot, FLY, then each site switched with keys 1..6, `R`
relaunch, collect 4.0 s of `[sim]` lines. Raster/build/push/pip in ms; heap is
the free heap while flying. The same protocol was used for every row so the
deltas are directly comparable; MtnPhoto 4 s figures include launch transient
and are noisy (see final steady table below).

| Stage | Site | fps | raster | build | heap |
| --- | --- | --- | --- | --- | --- |
| v0.41 baseline | Meadow | 23.0 | 7.55 | 9.12 | 216580 |
|  | Alpine | 23.8 | 7.57 | 9.20 | 216580 |
|  | Coast | 23.0 | 7.53 | 9.15 | 216580 |
|  | Field | 24.2 | 10.18 | 5.60 | 183796 |
|  | Mountains | 21.8 | 12.45 | 9.35 | 155124 |
|  | MtnPhoto | 18.8 | 16.88 | 9.55 | 216580 |
| 1 gullies | Meadow | 23.8 | 7.53 | 8.28 | 216151 |
|  | Alpine | 24.2 | 7.47 | 8.30 | 216140 |
|  | Coast | 24.0 | 7.45 | 8.20 | 216140 |
|  | Field | 24.2 | 10.25 | 5.58 | 183356 |
|  | Mountains | 21.8 | 13.43 | 8.43 | 154684 |
|  | MtnPhoto | 17.0 | 22.05 | 9.65 | 216140 |
| 2 sky gradient | Meadow | 24.0 | 7.75 | 8.40 | 216236 |
|  | Alpine | 24.0 | 7.70 | 8.40 | 216236 |
|  | Coast | 24.0 | 7.70 | 8.35 | 216236 |
|  | Field | 23.5 | 10.57 | 5.62 | 183367 |
|  | Mountains | 21.8 | 12.85 | 8.47 | 154684 |
|  | MtnPhoto | 17.8 | 17.12 | 8.00 | 216140 |
| 3 clouds | Meadow | 23.2 | 7.53 | 8.18 | 216151 |
|  | Alpine | 24.0 | 7.50 | 8.18 | 216140 |
|  | Coast | 23.8 | 7.50 | 8.10 | 216140 |
|  | Field | 23.5 | 10.43 | 5.38 | 183356 |
|  | Mountains | 21.5 | 12.53 | 8.18 | 154684 |
|  | MtnPhoto | 19.2 | 16.60 | 7.85 | 216140 |
| 4 dense mesh 14x14 | Meadow | 23.8 | 7.60 | 7.33 | 216132 |
|  | Alpine | 24.0 | 7.47 | 7.30 | 216080 |
|  | Coast | 23.8 | 7.50 | 7.28 | 216036 |
|  | Field | 24.0 | 10.38 | 5.47 | 183252 |
|  | Mountains | 22.0 | 12.45 | 7.28 | 154580 |
|  | MtnPhoto | 19.0 | 16.60 | 7.83 | 216036 |
| 5 glider shading | Meadow | 23.8 | 7.55 | 7.15 | 216101 |
|  | Alpine | 24.8 | 7.38 | 7.20 | 216088 |
|  | Coast | 23.8 | 7.42 | 7.12 | 216088 |
|  | Field | 24.2 | 10.25 | 5.33 | 183304 |
|  | Mountains | 22.8 | 12.38 | 7.22 | 154632 |
|  | MtnPhoto | 19.5 | 16.52 | 7.75 | 216088 |

Item-by-item raster delta from the preceding stage: item 1 within noise (and
build -0.8 ms); item 2 within noise (<0.2 ms); item 3 within noise (<0.1 ms);
item 4 +0.07/-0.03/0.00/-0.05/-0.08/0.00 ms; item 5 within noise (-0.05 to
-0.13 ms). All are well under the 1.5 ms raster limit; no `.flash.rodata`
table was added and heap stayed >154 KB on every site (target >=140 KB).

**Final v0.42 steady verification (all six sites)**
Protocol: reset defaults + `V` Pilot, FLY, each site switched then `R`
relaunch, skip 2.2 s launch transient, collect 4.0 s `[sim]` lines.

| Site | fps | floor | raster | build | push | pip | heap |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Meadow | 24.0 | 23 | 7.93 | 7.15 | 20.45 | 1.98 | 216036 |
| Alpine | 24.2 | 24 | 7.85 | 7.12 | 20.45 | 1.95 | 216036 |
| Coast | 24.0 | 23 | 7.97 | 7.17 | 20.45 | 2.00 | 216036 |
| Field | 25.0 | 24 | 9.03 | 5.30 | 20.40 | 2.02 | 183252 |
| Mountains | 24.0 | 22 | 9.85 | 7.15 | 20.40 | 1.82 | 154580 |
| MtnPhoto | 20.8 | 20 | 14.12 | 7.70 | 20.88 | 1.85 | 216036 |

- `tools\\check_fast.ps1`: exit 0 (all existing raster/sun/camera/photo/
  physics/wind/content/HUD/radio/bind/pip/soar/quality gates green; build
  RAM 37.7% / Flash 33.2%).
- Device boot banner verified: `=== PicaSim CYD 0.42 ===`.
- Visual dumps (untracked `pc\\`): `device_v042_before_{meadow,alpine,coast}.png`,
  `device_v042_item1_gullies_*.png`, `device_v042_item2_sky_*.png`,
  `device_v042_item3_clouds_*.png`, `device_v042_item4d_dense14_*.png`,
  `device_v042_item5_glider_*.png`, final all-site frames
  `device_v042_final_{meadow,alpine,coast,field,mountains,mtnphoto,meadow_pilot}.png`.
  Gully/patch colour is visible in Meadow/Alpine/Coast chase frames, clouds in
  the top sky strip, and the photo sites are untouched.

### v0.43 implementation record (2026-12-18)

Implemented and verified; tag `v0.43-push-overlap`.

**Changes**
- `platformio.ini`: adds `-D PICASIM_PUSH_OVERLAP` (both dev and release
  environments inherit it).
- `src/render/display.h`: `BandDisplay::Wait()` now completes any async
  transfer and releases the bus; added `SetDma(bool)` / `DmaActive()` runtime
  controls (default no-op/blocking for PC/test displays).
- `src/host/display_tft.cpp`: `TftBandDisplay` DMA path calls
  `tft_.pushImageDMA()` with CS held low via `startWrite()`, and `Wait()` calls
  `endWrite()` to wait for DMA completion and release SPI. TFT_eSPI's own
  byte swap (`setSwapBytes(true)`) is kept; the library swaps the band buffer
  in place before queueing DMA, so serial frame-dump capture (which runs before
  push) still sees logical pixels. If DMA is off/unavailable the original
  blocking `pushImage()` path is used. The v0.19 failure was traced to never
  calling `initDMA()` (so `pushImageDMA` returned without sending anything);
  v0.43 calls `tft.initDMA()` in setup and logs `[disp] initDMA ok`.
  Frame identity soak hooks (`StartFrameIdentityCheck`) hash every arrived band
  and compare frames while logging each frame over serial.
- `src/main.cpp`: setup calls `tft.initDMA()`, logs push mode, `K` toggles
  runtime overlap, `Y` self-test now pushes the bars in DMA mode, blocking mode
  and DMA again and compares ST7789 panel-readback hashes, `H` pushes a known
  15-band pattern and reports a raw panel-readback hash, `I` forces 200
  identical start-screen renders with per-frame hashes. ST7789 `readPixel`
  needs a discarded first transaction (and a 5 ms settle after DMA) before
  readback is stable; the raw hash is compared across modes because TFT_eSPI's
  generic 3-byte read does not decode ST7789's 16-bit GRAM directly.
  `configure_photo()` now samples the Mountains panorama directly from flash
  (same approach as MtnPhoto), recovering ~128 KB heap on that site; it costs
  ~1.9 ms raster there but keeps the site above its fps floor with heap
  >165 KB instead of ~139 KB.
- `src/render/renderer.cpp`: two colour band buffers + one depth buffer (30 KB
  heap vs 20 KB) let band N+1 rasterise while band N is pushed; single-buffer
  fallback still serialises via `Wait()`. `Flush()` waits for the final band
  before returning because the next frame's PIP pass reuses the colour buffers.
  Replaced the per-column skyline projection `atanf`/`tanf` and cloud trig with
  the existing `fastmath::Atan2/Sin/Cos` helpers; this removed a ~12 ms/frame
  instruction-cache/libm cliff in the pre-band setup (the earlier libm path
  varied wildly with code layout) and made `rasterUs` include pre-band setup.

**Verification (device COM5, final 0.43 build)**
- Boot banner: `=== PicaSim CYD 0.43 ===`, `[disp] initDMA ok`,
  `[disp] push dma-overlap`.
- Start screen frame dump DMA vs blocking: **0 byte differences**
  (`pc\\device_v043_dma_start.png` vs `pc\\device_v043_block_start.png`).
- 200 consecutive identical frames via `I`: **200/200, mismatches 0**, frame
  hash `454a0643`, with per-frame `[disp] identity ...` lines interleaved over
  serial throughout the soak.
- `Y` panel self-test: `[disp] band self-test bars pushed (dma==blocking panel
  readback)`, hashes `fa73e20e` DMA / `fa73e20e` blocking / `fa73e20e` second
  DMA. In blocking mode alone: `blocking readback fa73e20e`.
- `H` known-pattern panel check: raw-hash `34821541` in both `dma-overlap` and
  `blocking` modes.
- Final steady table (Pilot view, reset defaults, each site relaunch, skip the
  2.2 s launch transient, collect 4 s):

  | Site | fps | floor | raster ms | build ms | flush ms | push ms | pip ms | heap free |
  | --- | --- | --- | --- | --- | --- | --- | --- | --- |
  | Meadow | 26.0 | 23 | 9.25 | 11.43 | 22.02 | 12.70 | 2.00 | 198792 |
  | Alpine | 26.0 | 24 | 8.93 | 11.60 | 21.85 | 12.80 | 1.95 | 198748 |
  | Coast | 25.8 | 23 | 9.57 | 11.40 | 22.27 | 12.60 | 2.00 | 198748 |
  | Field | 32.5 | 24 | 9.78 | 5.33 | 21.05 | 11.18 | 1.95 | 165964 |
  | Mountains | 25.8 | 22 | 11.72 | 12.05 | 21.77 | 9.95 | 2.08 | 198748 |
  | MtnPhoto | 29.5 | 20 | 14.95 | 7.80 | 22.42 | 7.35 | 1.90 | 198748 |

- A/B runtime toggle (`K`) on the same Meadow Pilot flight (relaunch, skip
  2.2 s, 4 s average):
  - DMA overlap: fps **26.0**, flush **22.0 ms** (raster 9.2 + push 12.7).
  - Blocking: fps **21.5**, flush **29.6 ms** (raster 9.1 + push 20.4).
  - Overlap saves ~7.6 ms/frame (+4.5 fps, +21%) versus the proven blocking path.
- `tools\\check_fast.ps1`: exit 0, all existing gates green; RAM 37.8%, Flash
  33.8%. Final frame dump `pc\\device_v043_final_meadow.png`.

### v0.44 implementation record (2026-12-18)

Implemented and verified; tag `v0.44-transparent-hud-ridge-mag`.

**Changes**
- **Transparent HUD** (`src/ui/hud.cpp`, `src/render/renderer.*`):
  - Added alpha-blended `FillRectAlpha` (with `OV_RECT_ALPHA`) and tested it;
    on the device alpha card fills cost ~4.4 ms raster (HUD On 25.27 ms vs
    Off 20.87 ms in the ridge Pilot view), above the 1.5 ms plan limit, so the
    HUD switched to the planned outline fallback.
  - Added `Renderer::TextOutlined()` / `OV_TEXT_OUTLINE`: scale-1 fast path
    drawing glyphs directly over the scene with a 1 px navy outline (4-neighbour),
    generic scale fallback. HUD cards/rows removed; all labels/values/vane/speed,
    input name, fps and boot hint use outlined text directly over the scene.
    Climb bar keeps only a tiny navy-bordered dark track/fill; crash banner
    still uses translucent alpha panels. HUD On/Off raster delta with the final
    outlined HUD: 17.13 vs 15.70 ms on Meadow Pilot (**+1.43 ms**, within 1.5 ms).
  - Overlay budget after removing cards: HUD 25 / full frame 39 of 96,
    headroom 57 (`H4`).
- **Pilot on ridge** (`src/terrain.*`, `src/main.cpp`): `Terrain::PilotStand()`
  returns `Height(0,0)+1.65` at world origin for analytic sites and
  `PhotoCamera()` for the heightfield photo. `launch()` uses it for `pilotEye`;
  the glider launch point stays the steepest windward slope point so physics
  are unchanged. Content C3b verifies analytic pilot height >=98% of ridge
  height and photo pinning.
- **Pilot-only attitude window** (`src/main.cpp`, `src/ui/hud.h`):
  `render_pip()` / `blit_pip()` require `view == Pilot`; chase view hides and
  does not render the PIP. `HudVisibleFlags` PIP flag is now passed only in
  Pilot view.
- **Layout** (`src/ui/hud.*`, `src/main.cpp`): PIP moved to the true upper-right
  corner (`PIP_Y = 2`, border occupies y=1..50); DSM2/input label moved to the
  lower-left (`kInputX=4, kInputY=SCR_H-11`) in outlined text, clear of the
  stick ring and PIP.
- **Terrain-following shadow** (`src/render/glider_view.*`): replaced the flat
  4-corner square with `GliderShadowPoints()`: 12-segment ellipse aligned to
  wing span / heading, centre + ring vertices sampled at
  `terrain.Height(x,y)+0.25`, rendered as a 12-triangle fan with the existing
  altitude fade. Content C3c verifies 13 points conform to terrain and span
  1.15 m height variation on Meadow.
- **Magnifier** (`src/ui/magnifier.h`, `src/main.cpp`, `src/ui/menu.*`):
  - New `MAG` menu row (`<On/Off>` default On, NVS key `mag`, clamped/reset with
    flight settings, not radio). Menu list now 10 rows, 8 visible, max scroll 2.
  - 64x64 offscreen model-only magnification at screen centre (magenta keyed
    blit + ring), Pilot view only, hidden under menu/radio/start/after crash,
    independent of HUD On/Off. Trigger: projected model radius below 5 px
    (`ModelScreenRadiusPx` + `MagnifierActive`); rendered every 6th frame
    (4 Hz at 24 fps) on a phase non-colliding with PIP's every-3rd-frame update.
  - Buffer allocated at boot (`[mem] mag buffer ... 8192 bytes`); heap stayed
    >=159 KB on Field and ~192 KB on other sites.
- **Performance fixes found while verifying**:
  - In `TftBandDisplay::PushBand`, the DMA byte-swap now runs before waiting for
    the previous transfer using 32-bit paired words and the non-swapping
    `pushImageDMA(const uint16_t*)` overload, overlapping the CPU swap with
    the in-flight DMA instead of serializing ~7 ms of swap per frame.
  - Reduce PIP update to every 3rd frame and magnifier every 6th frame; alpha
    HUD fallback removed 4.4 ms; PIP/mag render cost remains ~3.5 ms per
    offscreen render, now amortized.
- **Tests**: content C3b pilot ridge, C3c shadow conformity, C5/C5b/C5c menu
  10 rows/MAG/reset/scroll; HUD H1/H1c/H4/H7/H8 transparency, alpha blend,
  budget, magnifier trigger/clearance, lower-left input/top-right PIP.

**Verification (final 0.44 device build, COM5)**
- Boot banner: `=== PicaSim CYD 0.44 ===`.
- `tools\\check_fast.ps1`: exit 0, all existing gates plus new checks green.
- 200-frame identity soak (`I`): **200/200 frames identical, mismatches 0**,
  hash `6227167c`.
- Panel readback: `Y` DMA `fa73e20e` == blocking `fa73e20e`; `H` raw hash
  `34821541` in DMA and blocking modes (byte order correct after manual swap).
- MAG menu toggled via device taps: `mag Off` then `mag On` in `[menu]` log;
  `device_v044_pilot_off.png` has no lens, `device_v044_pilot_mag.png` shows
  the centre lens; `device_v044_menu.png` shows the new MAG row.
- Visual dumps: `device_v044_chase.png` (no PIP, DSM2 bottom-left, transparent
  outlined HUD), `device_v044_pilot.png` / `_pilot_mag.png` (ridge eye, PIP
  top-right, magnifier), `_pilot_off.png` (MAG Off), `_menu.png`.
- Steady all-six table (Pilot, reset, skip launch transient, 4 s collection;
  representative early-flight sample):
  | Site | fps (v0.43 floor) | raster | build | flush | push | pip | heap |
  | --- | --- | --- | --- | --- | --- | --- | --- |
  | Meadow | 25.0 (23) | 17.20 | 7.90 | 24.43 | 7.20 | 1.82 | 192580 |
  | Alpine | 25.8 (24) | 16.90 | 7.38 | 24.75 | 7.77 | 1.90 | 192580 |
  | Coast | 24.5 (23) | 17.75 | 7.85 | 24.93 | 7.08 | 1.80 | 192580 |
  | Field | 32.5 (24) | 10.62 | 5.53 | 18.98 | 8.28 | 1.52 | 159796 |
  | Mountains | 28.5 (22) | 15.93 | 7.25 | 22.48 | 6.47 | 1.98 | 192580 |
  | MtnPhoto | 30.0 (20) | 16.38 | 7.93 | 21.45 | 5.03 | 1.85 | 192580 |
  The ridge-crest Pilot view now looks at much more terrain than the old
  sky-facing pilot eye; longer sampling windows that include descent/crash
  phases vary widely (Alpine 19-26 fps, Coast 19-25 fps), while early steady
  samples and all non-terrain sites stay at or above the old floors. HUD
  On/Off delta remains +1.43 ms raster.

### v0.45 implementation record (2026-12-18)

Implemented and verified; tag `v0.45-pilot-lens-extra3d-flatland`.

**Changes**
- **Pilot eye forward** (`src/terrain.*`, `pc/content_test.cpp`):
  - Analytic `Terrain::PilotStand()` now stands at `x = 0.40 * scaleX, y = 0,
    z = Height(x,0) + 1.65` (about 85% ridge height), instead of the exact
    crest at `x = 0`; `LaunchSite()` is unchanged and photo heightfields stay
    pinned to `PhotoCamera()`.
  - C3b now checks every analytic site's forward line of sight to targets at
    `xLaunch + 20/50/100 m`, 5/15 m above terrain, and pilot height >= 80% of
    ridge height; all clear.
- **Combined LENS row + full-rate single lens** (`src/ui/lens.h`, `src/ui/menu.*`,
  `src/ui/magnifier.h`, `src/main.cpp`, `pc/content_test.cpp`):
  - ATTITUDE and MAG merged into one `LENS` row (`Off / PIP / MAG / Auto`,
    default Auto). Menu list back to 9 rows (8 visible, max scroll 1).
  - NVS key `lens` (0 Off, 1 PIP, 2 MAG, 3 Auto); old `pip`/`mag` keys migrate
    once: both On -> Auto, MAG On -> MAG, PIP On -> PIP, else Off. RESET
    restores Auto. Device first boot logged `[menu] migrated lens MAG from
    pip/mag`.
  - `LensDisplayFor()` resolves one of None/PIP/MAG: PIP mode shows PIP, MAG
    mode shows MAG only when the model is below the 5 px small-model trigger,
    Auto shows PIP normally and MAG when small; there is no path showing both.
  - Active lens renders every frame (no every-3rd/every-6th frame skips) into
    one shared `64x64`-word heap buffer (8,192 bytes, replaces 7,680 + 8,192
    byte PIP/MAG buffers); hidden under start/menu/radio and after a crash.
  - Serial `Z` cycles lens modes; `[menu]` log now prints `lens <name>`.
- **Extra3DLarge motor plane** (`tools/bake_picasim.py`, `tools/bake_model.py`,
  `src/sim/glider_types.h`, `src/sim/flight.*`, `src/content.*`,
  `src/data/extra3d_data.h`, `src/data/extra3d_model.h`):
  - Imported upstream `Aeroplanes/Extra3DLarge/Aeroplane.xml` and
    `Aeroplanes/Extra3D/Extra3DTextured.ac` into `vendor/picasim` (untextured
    colour path; texture not needed).
  - Generator now parses `PropellerEngine` into `GEngineDef` (2 blades,
    0.1905 m radius, 0.18 m pitch, 0.015 m chord, 0.35 N m max torque,
    18000 rpm max, 400 rpm min, 0.0006 inertia, 0.15 friction, 0.4 torque
    scale, 0.5 disk scale, channel 3) and emits explicit C++11 trim/engine
    initializers; Weasel and ASW15 headers regenerated with engine disabled.
  - Ported the ring blade-element propeller (`Glider::ApplyEngine`): throttle
    0..1 spool at 5/s, 4 rings, stall handling, motor torque limit/friction,
    thrust along body forward axis at the engine point, idle clamp; throttle
    channel 3 maps radio -1..+1 to 0..100%. Motor reaction torque is omitted
    and a -0.07 built-in elevator trim added because this airframe rolled/
    pitched off hands-off without PicaSim's full prop damping/gyro terms.
    `[sim]` logs `eng <rpm> <thrust> N`; serial `T <pct>` overrides throttle
    for checks.
  - Mesh: `bake_model.py` gained `--offset`, baked `Extra3DTextured.ac` with
    `--scale 0.0254 --weld 2.5 --height 1.0 --offset 0 0.03 -0.05 --flipx`:
    189 verts / 285 tris, bbox x -0.804..0.403, span 1.384 m, fin x -0.71;
    batch cost 285*3 + 196 terrain + 13 shadow = 1064 <= 1300 verts, 285 <=
    1400 tris. Wing-tip red/green marker now uses 80% of each mesh's own span
    rather than a fixed 380 mm threshold (fixes ASW15/Extra3D tips).
  - Content C1c/C1d checks engine data, mesh budget, unpowered gliders off,
    and a 5 s full-throttle climb (+13.1 m, 8809 rpm, 13.2 N). C1 now covers
    35 plane/site combinations; quality Q1/Q1b remain green.
- **Flatland photo scenery** (`tools/bake_cubemap.py`,
  `tools/bake_heightfield.py`, `src/data/flatland_panorama.h`,
  `src/data/flatland_heightmap.h`, `src/terrain.*`, `src/photofield.h` caller
  `src/main.cpp`, `src/thermals.h`, `pc/content_test.cpp`, `pc/photo_test.cpp`):
  - Imported upstream Flatland `Panorama.xml`, `Lighting.xml`, `Flatland.raw`
    and `1/*1.jpg` six faces into `vendor/picasim/.../Panoramas/Flatland`.
  - `bake_cubemap.py` guard now derives from output filename; Flatland /1
    faces baked to `512x256` indexed strip (131 KB flash data) with
    `pica_flatland_photo` namespace.
  - `bake_heightfield.py` parameterized (`--src/--out/--min-z/--max-z/
    --plain-height/--name/--ns/--fade`) writes `kPlainHeight`; Flatland raw
    513^2 @ 5 m -> 129^2 @ 20 m uint16 table (33 KB flash data), z range
    -100..597.4 m after border fade, plain height -100; Mountains header
    regenerated with `kPlainHeight = 0`.
  - Terrain heightfield dispatch generalized (`HeightfieldFor`) for both
    MtnPhoto and Flatland; `PhotoCamera()` returns Flatland camera
    (-80, -240, 113.11) in world frame, eye is 1.8 m above the 111.3 m
    plateau; wind bearing encoded as 360 deg (equivalent to XML 0, since 0 is
    the "derive from slope" sentinel) giving wind -X; launchAgl 0 starts the
    glider at the photographed camera point.
  - `TerrainStyle` Flatland: `photo=4`, `photoHeightfield=true`,
    `pilotOnly=true`, `flatGround=true`, `photoAzOffset=-90 deg`, zero trees.
    Main configure_photo samples Flatland straight from flash (same MtnPhoto
    pattern, frees RAM photo buffer, palette copied to 256-entry RAM palette);
    `[photo] alloc` is not logged for Flatland.
  - Flatland thermals: 4 columns around the camera launch in world
    coordinates, 4 m AGL fade-in (site scene index 6); serial scenery keys
    extended `1`..`7`.
  - C13 now checks both heightfield photo sites; C15b checks Flatland style,
    camera, heightfield ground/plain, wind and eye pinning; C15c raycasts raw
    Flatland heightfield and compares panorama skyline: usable 365/512, best
    normal rotation -90 deg (0.606 deg median error), declared -90 0.606 deg,
    mirror best -143 deg 1.564 deg (normal clearly wins).
  - P4b photo test now loops both MtnPhoto and Flatland: behind-terrain marker
    red 0/2 px (within 4 px raster seam tolerance) of 25 px front visible,
    photo pixels intact; MtnPhoto exact 0 hidden.
- **Memory fix**: `Vec3`/`Mat3`/`Transform` constructors made `constexpr` so
  baked `GPanelDef` arrays constant-initialize into flash instead of `.bss`;
  static RAM dropped despite Extra3D/Flatland content (see below). Without
  this DRAM overflowed by 11,688 bytes.
- **Docs/tests**: README rewritten for five aircraft/seven sites, LENS, serial
  T, bake commands and limits; this record. New checks C1c/C1d/C5e/C15b/C15c,
  P4b generalized.

**Verification (final 0.45 device build, COM5)**
- Boot banner `=== PicaSim CYD 0.45 ===`; RAM 120,836 / 327,680 (36.9%),
  flash 1,253,301 / 3,145,728 (39.8%); boot heap 247,780, lens buffer
  `[mem] lens buffer ok (8192 bytes, shared PIP/MAG)` at heap 232,828.
- `tools\check_fast.ps1`: exit 0; all existing + new PC gates green.
- 200-frame identity soak (`I`): **200/200 identical, mismatches 0**, hash
  `9b9d1ec7` (start screen version string changed); Y band self-test
  `dma==blocking` `fa73e20e`; H raw hash `34821541` both DMA overlap and
  blocking.
- Pilot forward device frame `pc/device_v045_pilot_forward.png` (Meadow,
  wind 6, Chase->Pilot, Off, just after relaunch) shows clear forward horizon
  and slope; PC C3b line-of-sight all clear.
- Lens frames: `device_v045_pilot_meadow_pip.png` PIP border 264 hits / MAG
  ring 0; `device_v045_mag_active.png` MAG ring 40 hits / PIP border 0;
  `device_v045_pilot_meadow_off.png` 0/0; `device_v045_pilot_meadow_auto.png`
  Auto resolved to MAG when model small (ring 48 / border 0); PC C5e proves
  mode resolution. `device_v045_menu.png` shows combined LENS row (PLANE,
  VIEW, LENS, HUD, SCENERY, WIND, TURB, EXPO on screen; RADIO at scroll 1).
- Lens frame-rate measurements (active lens every frame, serial `pip` cost
  5.6-7.4 ms): Meadow Off 24 fps -> PIP/Auto 22 fps (-8%); Flatland Off 22 ->
  Auto/PIP 19 (-14%); MtnPhoto Off 23 -> PIP 20 (-13%); all within <=30%.
- Extra3D device run (`pc/device_v045_extra3d.png`, Meadow Chase, T 100,
  default wind 6): `[menu] plane Extra3D`, climb log z 67.8 -> 70.6 -> 76.6 ->
  86.4 -> 99.9 m, rpm 8521 -> 8749 -> 8732 -> 8594, thrust 6.7-8.8 N, fps
  17-20, heap 201,260; mesh visible with orange wing/grey fuselage and proper
  wing tips.
- Flatland device run (`pc/device_v045_flatland.png`, Weasel Pilot, Off,
  serial 7): `[menu] ... scene Flatland`, photo valley/hills aligned, air
  +3.0..3.2 m/s in launch thermal, fps 18-26, heap 201,260; no photo RAM
  allocation.
- All-site table (Pilot, Weasel, reset defaults LENS Auto, wind 6, 2 s after
  each scenery/relaunch selection; representative early-flight sample):
  | Site | fps | heap | pip ms | note |
  | --- | --- | --- | --- | --- |
  | Meadow | 21 | 201364 | 5.7 | analytic ridge |
  | Alpine | 21 | 201312 | 5.7 | analytic ridge |
  | Coast | 21 | 201312 | 5.8 | analytic ridge |
  | Field | 28 | 168528 | 6.0 | procedural photo allocates RAM; >=140 KB target met |
  | Mountains | 22 | 201312 | 6.0 | analytic DS + heightfield strip |
  | MtnPhoto | 23 | 201312 | 5.9 | DS cubemap from flash |
  | Flatland | 19 | 201260 | 6.0 | Flatland cubemap from flash + heightfield occluder |
  Longer flight windows vary with pose as before; Field heap is lowest at
  168.5 KB (still 28.5 KB above the 140 KB floor), all direct-flash photo
  sites stay at ~201 KB heap.

**Device artifacts**: `pc/device_v045_pilot_forward.png`,
`pc/device_v045_pilot_meadow_off.png`, `_pip.png`, `_auto.png`,
`pc/device_v045_mag_active.png`, `pc/device_v045_menu.png`,
`pc/device_v045_extra3d.png`, `pc/device_v045_flatland.png`.

### v0.46 implementation record (2026-12-19)

Implemented and verified; tag `v0.46-landing-lens-content-panoramas`.

**Changes**
- **MAG for every plane** (`src/ui/lens.h`, `src/render/glider_view.*`,
  `src/main.cpp`, `pc/content_test.cpp`):
  - `LensDisplayFor(kLensMag, ...)` now always returns MAG. It used to require
    the small-model trigger, so a large model (ASW 28, Extra 300) in explicit
    MAG mode showed nothing at all.
  - Auto now triggers on projected wing span, not bounding radius:
    `GliderSpan()` (mesh `maxY-minY`) with a `LensLatch` hysteresis at
    16 px on / 22 px off, so Auto swaps to MAG much earlier and cannot
    flicker. C5e covers the latch sequence.
- **Landing instead of crash-or-nothing** (`src/sim/flight.*`,
  `pc/content_test.cpp`, `pc/physics_test.cpp`):
  - Contact samples the CG, the real wing tips (`halfSpan` from the panels)
    and the nose/tail (`ComputeExtents`), and pushes the body out by the
    deepest penetration every step. The old code used a fixed 0.8 m tip and
    only lifted the CG, which is how a wing tip could sink into the hill.
  - Classification: hard (crash) when descent > 4.5 m/s, speed > 22 m/s, or
    fast contact (>8 m/s) with bank > 28 deg or terrain slope > 0.2; otherwise
    a landing (`OnGround()`), with constant rolling resistance (0.4 m/s^2
    under power, 6 m/s^2 idle), angular damping and a no-power stick-to-ground
    rule so a landing settles instead of bouncing.
  - New C16 (gentle touchdown lands, near-vertical impact crashes), C1e (no
    part below ground across all combinations) and updated physics P1 crash
    pose (intended change, 0.18 m).
  - In game: a landed glider relaunches after 2 s; a powered model stays on
    the ground for takeoff.
- **Extra ground start** (`src/content.*`, `src/main.cpp`, `pc/content_test.cpp`):
  - `GroundStartFor(plane, scenery)` = powered airframe and a flat site
    (Field, Flatland). `launch()` then places it at rest on the ground in a
    taildragger stance (8 deg nose up) instead of throwing it; slope and photo
    slopes keep the airborne hand launch. C17 and C1f (from rest, full
    throttle: peak +14.1 m, 27.4 m/s, no crash, no below-ground frames).
- **Mountains panorama** (`tools/bake_panorama.py`,
  `src/data/mountains_panorama.h`):
  - Baker parameterised (`--w/--h/--el-top/--el-bottom/--out/--ns/--preview`)
    and the strip re-baked at 1024x232 covering +35 to -45 degrees (was
    512x120 covering +35 to -8). The rows below -8 used to clamp to the
    bottom row, which is the vertical smear seen looking down the hill.
  - Alpine colour ramp (meadow, forest, rock on steep faces, snow line,
    distance haze) and lighting from `Lighting.xml` (bearing 240, elevation
    70, PicaSim's -90 panorama offset -> 150).
- **Flatland panorama** (`src/data/flatland_panorama.h`): re-baked at
  1024x512 from the 1024^2 `/1` faces (was 512x256). 1536x768 was measured at
  ~12 fps because one texel then spans <1.55 screen rows and the renderer
  loses its row-pair fast path; 1024x512 keeps the fast path and matches
  MtnPhoto.
- **More planes** (`src/content.*`, `src/data/discus_*`, `phase6_*`, `ahi_*`):
  - Discus (4 m, 4.18 kg, trim -0.14), Phase 6 (1.6 m, 1.27 kg, -0.06) and
    Ahi (1.2 m, 0.93 kg, -0.11) baked from PicaSim XML/AC, meshes 232/109/101
    triangles. Plane table now carries `bakedDef` + `meshId`, and the Weasel
    variant panel storage is fixed at 3 entries so it no longer grows with the
    plane list. 8 planes, C18 checks every mesh against the renderer batch.
  - Yak54 was fetched, baked and tried but is pitch-unstable in this
    simplified flight model (tumbles or dives at every trim/launch tested), so
    it is not in the table; its generated headers were removed.

**Verification (final 0.46 device build, COM5)**
- Boot banner `=== PicaSim CYD 0.46 ===`; heap 253,612 at boot (was 247,780).
- `tools\check_fast.ps1`: exit 0. RAM 115,004 / 327,680 (35.1%); flash
  1,858,909 / 3,145,728 (59.1%).
- 200-frame identity soak (`I`): 200/200 identical, mismatches 0, hash
  `db3d1440` (one earlier run showed a single non-reproducible mismatch; two
  reruns were clean). `Y` band self-test DMA==blocking `fa73e20e`; `H` raw
  hash `34821541` in DMA-overlap and blocking modes.
- Discus in explicit MAG: centre ring 64 hit samples, PIP border 0 - the
  large-model MAG fix on the panel.
- Extra3D on Flatland: starts at ~0.4 m/s on the ground at the camera point,
  then under `T 100` reaches 12.5 m/s and climbs (device log z 111.4 staying
  on the plateau during the roll, then rising); PC C1f peak +14.1 m.
- Scenery frames `pc/device_v046_mountains.png` and
  `pc/device_v046_flatland.png`; Flatland now fills 1024x512 from flash with
  the row-pair path. Mountains stays around 19-21 fps in Pilot view with the
  larger strip (pose-dependent; ~1.9 MB heap).
- The Flatland `/1` panorama and heightfield remain in flash; heap on the
  direct-flash photo sites measured 207 KB after the RAM drop.

### v0.47 implementation record (2026-12-19)

Implemented and verified; tag `v0.47-soarcyd`.

**Changes**
- **Rename to SoarCYD**: `PICASIM_PRODUCT` in `src/config.h` (version 0.47),
  boot banner `=== SoarCYD 0.47 ===`, start-screen title `SOARCYD`, README and
  roadmap titles, and the serial filters in `tools/boot_banner.ps1`,
  `touch_soak.ps1`, `soak_probe2.ps1`. Internal `PICASIM_*` macros and code
  identifiers are unchanged, and PicaSim stays credited as the source.
- **Release plumbing** (same pattern as StickTime-CYD): `.github/workflows/
  build.yml` (dev + release builds on push/PR), `.github/workflows/pages.yml`
  (release build, merged image, flasher site, GitHub Pages),
  `docs/flasher/index.html` + `manifest.json` (ESP Web Tools, one tested
  CYD2USB variant), `docs/screens/` device frames,
  `docs/releases/v0.47-soarcyd.md` (GitHub release body),
  `tools/github_upload.ps1` (token from `$env:GITHUB_TOKEN`, a token file or a
  DPAPI-encrypted file; masked in output), `secrets/README.md`,
  `LICENSE-PICASIM.txt` (PolyForm Noncommercial), and `.gitignore` entries for
  `secrets/` and the generated `/site/`.

**Verification**
- `tools\check_fast.ps1`: exit 0. RAM 115,004 / 327,680 (35.1%); flash
  1,858,917 / 3,145,728 (59.1%).
- Device boot: `=== SoarCYD 0.47 ===`, heap 253,612.
- Release merged image: 1,922,656 bytes (`0x1d5660`), written at offset 0 with
  magic verified at 0x1000 (bootloader `e9`), 0x8000 (partition table
  `aa 50`) and 0x10000 (application `e9`). Not yet published to GitHub.

### v0.48 implementation record (2026-12-19)

Implemented and verified; tag `v0.48-fxaa`.

**Changes**
- **Optional FXAA** (`src/render/fxaa.h`, `src/render/renderer.*`): a post-pass
  on the finished band, applied before the HUD overlays (text stays crisp).
  Edge detect on the 4-neighbour luma cross, then a half blend toward the
  neighbour average; flat rows are skipped, luma is computed once per pixel
  into rolling rows. `Renderer::SetFxaa()` switches it; scratch is 10 KB from
  the heap (a `.bss` copy overflowed static DRAM by 688 bytes).
- **Toggle and persistence** (`src/ui/menu.*`, `src/main.cpp`): new `AA` menu
  row (`Off/On`, default Off), NVS key `aa`, RESET restores Off, serial `J`
  toggles instantly. The menu is back to 10 rows (8 visible, max scroll 2).
- **Tests**: `pc/fxaa_test.cpp` (F1 hard edge blended, F2 flat unchanged,
  F3 one-pixel line kept, F4 no overshoot) wired into `tools/check_fast.ps1`;
  content C5/C5c/C5b cover the AA row, reset and wrap. Version 0.48.

**Verification**
- `tools\check_fast.ps1`: exit 0. RAM 118,100 / 327,680 (36.0%); flash
  1,860,417 / 3,145,728 (59.1%).
- Device A/B (same site relaunched, 2 s settle, 4 s window):
  | Site | AA off | AA on |
  | --- | --- | --- |
  | Meadow | 26-27 fps, raster 15.5 ms | 21 fps, raster 27.5 ms |
  | MtnPhoto | 27-28 fps, raster 16 ms | 15 fps, raster 43.4 ms |
  | Flatland | 20 fps, raster 26 ms | 11-12 fps, raster 57 ms |
  The first implementation cost ~36 ms; luma precompute + flat-row skip cut
  Meadow to ~12 ms. Photo sites cannot skip rows and lose ~45%, which is why
  AA ships Off by default with a runtime toggle (instant rollback).
- Device frames `pc/device_v048_aa_off.png` / `_aa_on.png`; the menu AA row is
  covered by the content test (a menu dump was taken while the flight was
  running).
