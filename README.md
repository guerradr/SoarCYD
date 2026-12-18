# PicaSim on the Cheap Yellow Display (CYD)

A small port of [PicaSim](https://github.com/Rowlhouse/PicaSim) to the CYD
(ESP32-WROOM-32, 2.8" ST7789 320x240, XPT2046 touch, 4 MB flash, no PSRAM).
It flies slope gliders over analytic ridge sites using PicaSim's own
aerofoil/wing force model, with a banded software 3D renderer on the LCD.
Everything runs in the ESP32's internal memory.

![a rendered frame](pc/frame.png)

## Status

| Piece | State |
| --- | --- |
| CYD firmware builds (`cyd2usb`, `cyd2usb_release`) | verified on this PC |
| Renderer + terrain + glider frame | verified on the PC (image above) and on the device (numeric frame dumps) |
| Flight model (Weasel/Ridge/Micro, ASW15, Extra3D, Discus, Phase6, Ahi) | verified on the PC: stable glide, symmetric elevator response, Extra3D 19-panel airframe with baked `PropellerEngine`, 56 plane/site combinations fly |
| Runs on the CYD (COM5) | verified: boots, flies, auto-relaunch, ~215 KB heap free on flight sites, 20-24 fps steady (v0.39/v0.41) |
| HUD redesign + start screen (v0.41) | verified on the CYD: start/menu/radio frames, Meadow/MtnPhoto HUD frames, HUD delta 0.58 ms raster, Meadow pilot 8.55 ms vs 8.2 ms v0.39 |
| Scenery detail (v0.42) | verified on the CYD: vertex colour/gully patches, smooth sky gradient, procedural clouds, 14x14 mesh, attitude glider shading; steady fps 24/24.2/24/25/24/20.8, heap >=154 KB |
| Display push overlap (v0.43) | DMA double-buffered band push behind `PICASIM_PUSH_OVERLAP`; `K` runtime toggle; `Y` panel readback DMA==blocking; 200/200 identical frames; Meadow 26.0 vs 21.5 fps blocking; heap >=165 KB |
| Transparent HUD + ridge pilot + magnifier (v0.44) | transparent outlined HUD (alpha cards measured 4.4 ms, fell back), ridge-crest pilot eye, Pilot-only PIP at top-right, DSM2/input lower-left, MAG row + 64 px magnifier, terrain-following shadow; all PC gates, panel readback and 200-frame soak pass |
| Pilot forward + LENS + Extra3D + Flatland (v0.45) | pilot eye forward on the upper slope with clear forward line of sight; combined LENS row (Off/PIP/MAG/Auto, default Auto), shared 8 KB buffer, one active lens rendered every frame; PicaSim Extra3DLarge motor plane (2.09 kg, NACA0015, ring blade-element engine, throttle climb); PicaSim Flatland panorama + 129^2 heightfield with thermal photo site; all PC gates, panel readback, soak and device frames pass |
| Landing, lens, content and sharper panoramas (v0.46) | contact solver separates landings from crashes (no more below-ground flight); Extra ground-starts on flat sites; explicit MAG always magnifies and Auto uses a span trigger with hysteresis; Discus, Phase 6 and Ahi added; Flatland panorama doubled to 1024x512 and Mountains re-baked 1024x232 down to -45 deg with an alpine ramp; 56 plane/site combinations, all gates and device self-tests pass |
| DSM2 satellite input | verified on the CYD: packets parsed, TX stick values tracked, correct axis directions |
| Touch settings menu, touch stick | verified on the CYD over the same code path a finger uses |
| Display image quality | measured only as numbers (frame dumps); needs eyes on the panel for "does it look good" |

The firmware is flashed and running on the connected CYD (COM5). What cannot be
verified from a serial link is how the panel looks to a person: the numeric
checks (`tools/frame_verify.py`, `tools/vane_verify.py`) prove geometry, colours
and laid-out instruments, not appeal.

## What is PicaSim and what was reused

PicaSim is a full R/C flight simulator (SDL2 + OpenGL + OpenAL + ImGui + Bullet).
None of that host layer can run on a CYD, so the port keeps the flight model and
replaces everything around it:

- **Reused from PicaSim 1.9.0** (`vendor/picasim`, pinned data):
  - `AerofoilDefinition`'s lift/drag model: the CL/flying/turbulence graph built
    from `CL0`, `CLPerDeg`, stall ranges and drag bucket, the aspect-ratio
    correction, the Re correction (`CDPower`), induced and stalled drag, and the
    pitching moment - ported into `src/sim/flight.cpp`.
  - `Wing::UpdatePrePhysics` control mixing (per-channel/abs/differential/
    exponential, servo rate and clamp, flap angle to extra CL/CD/CM/camber).
  - `AerofoilDefinition::ApplyForces` force directions, ground-effect formula,
    lift-position offset and the air-density model.
  - The Weasel, ASW15, Extra3DLarge, Discus, Phase 6 and Ahi aeroplane
    definitions and their aerofoils (NACA0006/0009/0015, HS130, RG15, SB96V,
    SB96VS, Wortmann FX61-163), plus the Extra3DLarge `PropellerEngine` data
    (2 blades, 0.1905 m radius, 0.35 N m, 18000 rpm, 4-ring blade-element
    thrust/torque model).
  - The Mountains, MountainsDynamicSoaring and Flatland panorama
    faces/heightfields, resampled to palette-indexed panoramas and 20 m
    collision heightfields.
- **New**: the ESP32 host, the banded z-buffered triangle renderer, the rigid
  body, the terrain mesh, the HUD, touch sticks and the S.Bus decoder.

## Hardware and wiring

Target: CYD2USB (dual-USB CYD), same board as the StickTime CYD port.

| Function | Pins |
| --- | --- |
| Display (ST7789, HSPI) | MOSI 13, MISO 12, SCLK 14, CS 15, DC 2, backlight 21 |
| Touch (XPT2046, VSPI) | SCLK 25, MISO 39, MOSI 32, CS 33, IRQ 36 |
| DSM2/DSMX satellite | data to GPIO 27, 3.3 V (20 mA max) and GND from the board |
| S.Bus receiver (fallback) | signal to GPIO 22, 5 V and GND from the board |
| BOOT button | GPIO 0 (reserved for pause/back) |
| Speaker | GPIO 26 (not used yet) |

Input priority: DSM2 satellite on GPIO 27, then S.Bus on GPIO 22, then touch.
The DSM2/DSMX satellite is a 3-wire device (orange = 3.3 V, black = GND,
grey = data) sending 16-byte packets at 115200 8N1. Both receivers publish
the transmitter's physical channels 1..4 unchanged (zero-based raw 0..3);
`PPM_RX_PIN` (GPIO 27) is the shared input, as in the StickTime port.

The S.Bus input is the same proven approach as the StickTime CYD port: the
ESP32's UART does 100000 baud 8E2 with the line inverted in software, so the
receiver's signal wire connects directly.

Radio Setup's **ORDER** row maps physical channels 1..4 to the axes with a
preset: **AETR** (CH1 ail, CH2 ele, CH3 thr, CH4 rud), **TAER** (default: CH1
thr, CH2 ail, CH3 ele, CH4 rud), **RETA** (CH1 rud, CH2 ele, CH3 thr, CH4 ail)
or **CUSTOM** (edit CH-/CH+ on an axis; the order switches to CUSTOM).
Pre-v0.38 saved mappings are migrated once so their effective satellite
behaviour is unchanged; the preset is saved under the NVS key `rord`. Serial
`O` cycles the preset and `Q` prints the current order/channels/invert/trim.
The main-menu RESET restores flight settings only; radio order, invert, trim
and bind protocol are left alone.

### Binding a DSM2/DSMX satellite

Open the Radio Setup page (SETUP -> RADIO, or serial `A`). Its **BIND** row has
a protocol segment - tap it to cycle 3 pulses (DSM2 1024 / 22 ms), 5 (DSM2
2048 / 11 ms) or 9 (DSMX 2048 / 11 ms) - and a BIND button. Tap **BIND**: the
status line says "unplug the satellite now". Unplug the satellite and plug it
back in; the board sees the power cycle on GPIO 27, waits 50 ms, sends one pulse
group, restores the receiver UART and listens. Put the transmitter in bind mode
during that window. The status line shows `BOUND: N frames` when packets arrive,
or "no frames - tap BIND to retry" after 30 s. **STOP** (the same button while
running) or serial `C` cancels at any time; the UART is always restored. Serial
`B` starts the same wizard with the page's selected protocol. The wizard polls
every 1 ms while it waits for the power cycle and freezes the last frame, so it
never blocks the game loop.

## Controls

- **Start screen** (boot): PICASIM title, version, current plane/site and best
  time over a frozen preview, with FLY / SETUP / RADIO buttons. FLY launches;
  SETUP opens the settings panel over the start screen (RESUME returns to it);
  RADIO opens Radio Setup. The flight is paused and the screen is redrawn only
  on input.
- **DSM2/DSMX satellite** (GPIO 27, primary): physical TX channels 1..4, mapped
  to the axes by the Radio Setup ORDER preset (default TAER; choose AETR or
  RETA for a transmitter that uses that order).
- **S.Bus transmitter** (GPIO 22, fallback when no satellite packets arrive):
  physical channels 1..4, mapped by the same ORDER preset.
- **Touch** (last resort): drag the virtual stick in the lower-left area -
  horizontal = aileron, vertical = elevator. A tap relaunches after a crash;
  crashes also auto-relaunch after 2 s.
- **SETUP** (flight touch): a single tap outside the touch-stick circle (the
  centre is 86,168 with a 64 px throw plus an 8 px guard) opens the settings
  panel; taps/drags inside that circle only move the stick and drags never
  open the panel. There is no permanent SETUP button; a short boot hint says
  "tap outside stick: setup". The panel has a scrollable list (PLANE, VIEW,
  LENS, HUD, SCENERY, WIND, TURB, EXPO, RADIO) and a fixed footer with RESET and
  RESUME. Swipe/drag up or down scrolls whole rows without changing a setting;
  a tap (no drag) activates a row. RESET restores flight settings only (never
  radio setup or bind protocol). The flight pauses while the panel is open and
  closes on RESUME, an outside tap, or 30 s idle. Serial `[` / `]` scroll the
  open menu. The LENS row cycles Off / PIP / MAG / Auto (default Auto: PIP
  normally, MAG when the model is below the small-model threshold; only one
  lens is ever shown). Old NVS `pip`/`mag` settings migrate once to `lens`.
  The HUD row turns the flight HUD On/Off (the active lens, touch-stick ring
  and crash message stay independent). Settings are saved to NVS and restored
  at boot.

| View mode (SETUP -> VIEW: Chase / Pilot) | What you see |
| --- | --- |
| Chase | Camera behind the model at a constant size; no attitude window. |
| Pilot | A fixed eye on the forward upper slope for analytic sites (the photograph camera point for a photofield), tracking the model. It zooms with distance, keeps the horizon in frame, and shows the one active lens (PIP or MAG from LENS). |

The **lens** is a second view from the same pilot eye aimed at the model: a
flat background, no ground and no horizon, so roll, pitch and yaw are readable
at a glance. LENS chooses Off, PIP (top-right 80x48 window), MAG (centre 64x64
magnifier) or Auto. Explicit MAG always magnifies; Auto shows PIP normally and
swaps to MAG once the model's projected wing span falls below 16 px (back to
PIP above 22 px, so it cannot flicker). Only one lens is drawn at a time;
the active lens is rendered every frame into one shared 64x64-word buffer and
hidden in chase view, under the menu/radio/start screen and after a crash.
Switch views with the **VIEW** row in SETUP, or `V` on the serial console.


| Glider | Throw | Character |
| --- | --- | --- |
| Weasel | 10 m/s | the baked PicaSim model; the reference |
| Ridge | 13 m/s | 1.6x span, 1.9x mass: floats, needs a firm throw |
| Micro | 9 m/s | small and light, agile, leaves the slope easily |
| ASW15 | 16 m/s | scale 5 m / 9.26 kg sailplane, NACA0009 + Wortmann FX61-163 |
| Extra3D | 12 m/s | PicaSim Extra3DLarge: 1.5 m span, 2.09 kg, NACA0015; 0.35 N m propeller engine on throttle channel 3 (CYD maps the radio's -1..+1 throttle to 0..100%); -0.07 built-in elevator trim; throttle spool ~0.2 s, climb verified at full throttle. On flat sites it starts on the ground at zero speed and takes off under throttle; on slopes it is hand-launched |
| Discus | 15 m/s | PicaSim Discus: 4 m scale sailplane, 4.18 kg, 26 panels; -0.14 trim |
| Phase6 | 11 m/s | PicaSim Phase 6: 1.6 m slope soarer, 1.27 kg; -0.06 trim |
| Ahi | 10 m/s | PicaSim Ahi: 1.2 m light slope soarer, 0.93 kg; -0.11 trim |

| Site | Summit | Slope at the launch | Look | Thermals |
| --- | --- | --- | --- | --- |
| Meadow | 70 m | 38.7 deg | green rolling hill, 6 trees | 4 columns, 3.0-4.1 m/s |
| Alpine | 100 m | 48.8 deg | snow-capped peak, deeper blue sky | 4 columns, up to 4.4 m/s |
| Coast | 48 m | 26.7 deg | low, wide, most trees | 4 columns, 2.4-2.8 m/s |
| Field | 0 m | flat | flat thermal site with procedural panorama | 4 columns near launch |
| Mountains | 150 m | 70.7 deg | steep dynamic-soaring ridge + heightfield strip | none (shear/lee sink) |
| MtnPhoto | 126.2 m | 19.9 deg | MountainsDynamicSoaring photo cubemap (512x256) + heightfield occluder | none (ridge/DS) |
| Flatland | 113.1 m | 0.0 deg (camera plateau) | Flatland 1024x512 photo cubemap + 129^2 heightfield occluder, Pilot only | 4 columns around camera launch, 4 m fade-in |

The air is alive away from the ridge: each site has four drifting thermal
columns with a ring of sink around them, so leaving the slope is a real choice.
Scenery detail is incremental and measured: analytic terrain vertices blend
warm sunlit patches and darker gully streaks, the sky uses a smooth three-stop
gradient with procedural distant clouds (photo sites keep their own sky),
the analytic hill mesh is a 14x14 grid over the same world extent, and the
glider's top/underside shading follows its attitude relative to the sun.

The HUD is a transparent navy-outlined text layer (no backing cards): speed,
AGL and climb + bar at top-left, flight time, best time and wind vane at
top-centre, input source at lower-left, and fps in dev builds only. The active
PIP or MAG lens is Pilot-view only and sits in the true upper-right corner
(PIP) or screen centre (MAG); it is hidden and not rendered in chase view. The
pilot's ground eye stands part-way down the upper forward slope on analytic
sites (x = 0.40 * scaleX, 1.65 m up; photo sites stay at the photograph's
camera point) so the ridge does not block the view flying away, and the glider
shadow is a terrain-conforming ellipse. HUD Off hides the flight HUD layer
while keeping the active lens, touch-stick ring and crash message.

## Build and checks

Requires PlatformIO Core 6.

```powershell
# firmware (dev build with serial diagnostics)
pio run -e cyd2usb -t upload

# release build (no serial diagnostics)
pio run -e cyd2usb_release -t upload
```

Display push path: `platformio.ini` enables `PICASIM_PUSH_OVERLAP`, which
initialises TFT_eSPI's DMA engine and rasterises the next 16-row band while the
previous one is being pushed. Serial `K` toggles DMA overlap vs the original
blocking push at runtime, `Y` runs the band bar self-test (and compares ST7789
panel readback between DMA and blocking), `H` pushes a known 15-band pattern
and reports its panel-readback hash, and `I` renders 200 identical start-screen
frames with per-frame hashes to check consecutive-frame identity. Serial `T
<pct>` (or `T -1` to return to radio) overrides throttle 0..100% for motor-plane
checks; `1`..`7` select sceneries.

Checks used while building (all run on this PC):

```powershell
tools\check_fast.ps1            # CYD build + raster/sun/camera/wind/content checks
tools\build_native.ps1          # renders pc/frame.png with the same code
tools\device_check.ps1          # dumps one frame per site and verifies it numerically
# flight test (Zig is the PC compiler on this machine):
& 'C:\tools\zig-x86_64-windows-0.17.1\zig.exe' c++ -std=c++17 -O2 -I src `
    pc/fly_test.cpp src/sim/flight.cpp src/terrain.cpp src/render/renderer.cpp -o pc/fly_test.exe
./pc/fly_test.exe
```

`tools\bake_picasim.py` regenerates `src/data/glider_data.h` (Weasel),
`src/data/asw_data.h`, `src/data/extra3d_data.h`, `src/data/discus_data.h`,
`src/data/phase6_data.h`, `src/data/ahi_data.h` (ASW15, Extra3DLarge, Discus,
Phase 6 and Ahi, including each `PropellerEngine` block) and
`src/data/terrain_data.h`.
`tools\bake_model.py --scale 0.0254 --weld 2.5 --height 1.0 --offset 0 0.03
-0.05 --flipx --prefix kExtra3DModel` bakes `src/data/extra3d_model.h` (285
triangles). `tools\bake_cubemap.py --name Flatland --w 1024 --h 512 --out
src/data/flatland_panorama.h --ns pica_flatland_photo` and
`tools\bake_heightfield.py --src .../Flatland/Flatland.raw --out
src/data/flatland_heightmap.h --min-z -8.38 --max-z 609.42 --plain-height -100
--name Flatland --ns pica_flatland_height --fade 120` bake the Flatland
panorama and collision grid.

## Limits of this build

- Eight aircraft and seven sceneries: Weasel/Ridge/Micro, ASW15, Extra3D,
  Discus, Phase6, Ahi; and Meadow, Alpine, Coast, Field, Mountains, MtnPhoto,
  Flatland. There is no sound, AI, challenges or full scoring beyond the best
  flight time. (Yak54 was fetched and baked but is pitch-unstable in this
  simplified model, so it is not selectable.)
- The Extra3D engine is a simplified port of PicaSim's ring blade-element
  propeller model (thrust, spool and torque limit) with the motor reaction
  torque omitted (it rolled the airframe hands-off without PicaSim's prop
  damping/gyro terms), no prop wash on wings, and no wheel/ground-roll model.
  It uses a -0.07 fixed elevator trim for hands-off stability.
- Ground contact is a simple contact solver (push out of the terrain, rolling
  resistance, hard-impact classification) rather than a full wheel/suspension
  model. Landings are possible and a powered model can take off from flat
  ground, but there is no runway, wheel steering or brake.
- Wing wash interactions, slop angles, tethers and tow ropes are not ported.
- Flatland launches at the photographed camera point (about 1.8 m above its
  plateau), so gliders land naturally after a few seconds unless they find the
  thermal columns; its PC C1 gate checks a real flight rather than a 20 s soar.
- Inertia is computed from part masses and positions rather than Bullet's
  compound-shape principal inertia (an approximation). The Weasel variants are
  scaled from the baked Weasel rather than re-baked from the game.
- The visual wing thickness is exaggerated on the Weasel/ASW meshes; Extra3D
  uses height scale 1.0.
- Flatland's six /1 faces are downsampled to a 1024x512 palette strip and its
  heightfield to 129x129 @ 20 m; the /2 detail set is not included. 1536x768
  was tried and measured ~12 fps (the photo sampler loses its row-pair fast
  path once a texel is under ~1.55 screen rows), so 1024x512 (the same as
  MtnPhoto) is the largest size that stays fast.
- The baked airframe tables are constant-initialized (`constexpr` math types)
  so their 14+ KB of panel data lives in flash, not static RAM.

## Credits and licences

- **PicaSim** by Danny Chapman, PolyForm Noncommercial License 1.0.0
  (`vendor/picasim/LICENSE.txt`). This port is a personal, non-commercial
  derivative; all PicaSim data and formulas keep their licence and credit.
- Display/board setup follows the owner's StickTime CYD port (GPL-2.0 code was
  not copied; the S.Bus decoder here is written from the protocol description).
- TFT_eSPI (Bodmer, BSD) and XPT2046_Touchscreen (Paul Stoffregen, MIT) come
  from PlatformIO.
