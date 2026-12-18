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
| Flight model (Weasel, plus two derived variants) | verified on the PC: stable glide, symmetric elevator response, 9 plane/site combinations fly |
| Runs on the CYD (COM5) | verified: boots, flies, auto-relaunch, ~215 KB heap free on flight sites, 20-24 fps steady (v0.39/v0.41) |
| HUD redesign + start screen (v0.41) | verified on the CYD: start/menu/radio frames, Meadow/MtnPhoto HUD frames, HUD delta 0.58 ms raster, Meadow pilot 8.55 ms vs 8.2 ms v0.39 |
| Scenery detail (v0.42) | verified on the CYD: vertex colour/gully patches, smooth sky gradient, procedural clouds, 14x14 mesh, attitude glider shading; steady fps 24/24.2/24/25/24/20.8, heap >=154 KB |
| Display push overlap (v0.43) | DMA double-buffered band push behind `PICASIM_PUSH_OVERLAP`; `K` runtime toggle; `Y` panel readback DMA==blocking; 200/200 identical frames; Meadow 26.0 vs 21.5 fps blocking; heap >=165 KB |
| Transparent HUD + ridge pilot + magnifier (v0.44) | transparent outlined HUD (alpha cards measured 4.4 ms, fell back), ridge-crest pilot eye, Pilot-only PIP at top-right, DSM2/input lower-left, MAG row + 64 px magnifier, terrain-following shadow; all PC gates, panel readback and 200-frame soak pass |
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
  - The Weasel aeroplane definition and its aerofoils, and the Meadow heightmap.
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
  ATTITUDE, HUD, MAG, SCENERY, WIND, TURB, EXPO, RADIO) and a fixed footer with
  RESET and RESUME. Swipe/drag up or down scrolls whole rows without changing
  a setting; a tap (no drag) activates a row. RESET restores flight settings
  only (never radio setup or bind protocol). The flight pauses while the panel
  is open and closes on RESUME, an outside tap, or 30 s idle. Serial `[` / `]`
  scroll the open menu. The HUD row turns the flight overlay On/Off (the
  attitude window, touch-stick ring and crash message stay independent).
  Settings are saved to NVS and restored at boot.

| View mode (SETUP -> VIEW: Chase / Pilot) | What you see |
| --- | --- |
| Chase | Camera behind the model at a constant size; no attitude window. |
| Pilot | A fixed eye on the ground at the ridge crest for analytic sites (the photograph camera point for a photofield), tracking the model. It zooms with distance, keeps the horizon in frame, and shows the optional top-right attitude window and centre magnifier. |

The **attitude window** (top right, Pilot view only) is a second view from the
same pilot eye aimed at the model: flat background, no ground, no horizon, just
the model, so roll, pitch and yaw are readable at a glance. It renders every
third frame and reuses the last buffer between renders; it is hidden and not
rendered in Chase view. Switch views with the **VIEW** row in SETUP, or `V` on
the serial console.


| Glider | Throw | Character |
| --- | --- | --- |
| Weasel | 10 m/s | the baked PicaSim model; the reference |
| Ridge | 13 m/s | 1.6x span, 1.9x mass: floats, needs a firm throw |
| Micro | 9 m/s | small and light, agile, leaves the slope easily |

| Site | Summit | Slope at the launch | Look | Thermals |
| --- | --- | --- | --- | --- |
| Meadow | 70 m | 38.7 deg | green rolling hill, 6 trees | 4 columns, 3.0-4.1 m/s |
| Alpine | 100 m | 48.8 deg | snow-capped peak, deeper blue sky | 4 columns, up to 4.4 m/s |
| Coast | 48 m | 26.7 deg | low, wide, most trees | 4 columns, 2.4-2.8 m/s |

The air is alive away from the ridge: each site has four drifting thermal
columns with a ring of sink around them, so leaving the slope is a real choice.
Scenery detail is incremental and measured: analytic terrain vertices blend
warm sunlit patches and darker gully streaks, the sky uses a smooth three-stop
gradient with procedural distant clouds (photo sites keep their own sky),
the analytic hill mesh is a 14x14 grid over the same world extent, and the
glider's top/underside shading follows its attitude relative to the sun.

The HUD is a transparent navy-outlined text layer (no backing cards): speed,
AGL and climb + bar at top-left, flight time, best time and wind vane at
top-centre, input source at lower-left, and fps in dev builds only. The
attitude window is Pilot-view only and sits in the true upper-right corner; it
is hidden and not rendered in chase view. The MAG row toggles a centre 64 px
magnifier that appears when the distant model is only a few pixels across.
The pilot's ground eye stands on the ridge crest on analytic sites (photo
sites stay at the photograph's camera point), and the glider shadow is a
terrain-conforming ellipse. HUD Off hides the flight HUD layer while keeping
the attitude window, touch-stick ring and crash message.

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
frames with per-frame hashes to check consecutive-frame identity.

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

`tools\bake_picasim.py` regenerates `src/data/glider_data.h` (from the Weasel
XML and its aerofoils) and `src/data/terrain_data.h` (from the Meadow heightmap).

## Limits of this build

- Three gliders and three sites, all synthetic: no heightmap terrain, no sound,
  no AI, no challenges, no scoring.
- Ground contact is crash-or-rest, not a full wheel/collision model.
- Wing wash interactions, engine wash, slop angles, tethers and tow ropes are
  not ported (they need parts of the game a glider does not use here).
- Inertia is computed from part masses and positions rather than Bullet's
  compound-shape principal inertia (an approximation). The glider variants are
  scaled from the baked Weasel rather than re-baked from the game.
- The visual wing thickness is exaggerated so the glider is visible.

## Credits and licences

- **PicaSim** by Danny Chapman, PolyForm Noncommercial License 1.0.0
  (`vendor/picasim/LICENSE.txt`). This port is a personal, non-commercial
  derivative; all PicaSim data and formulas keep their licence and credit.
- Display/board setup follows the owner's StickTime CYD port (GPL-2.0 code was
  not copied; the S.Bus decoder here is written from the protocol description).
- TFT_eSPI (Bodmer, BSD) and XPT2046_Touchscreen (Paul Stoffregen, MIT) come
  from PlatformIO.
