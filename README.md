# PicaSim on the Cheap Yellow Display (CYD)

A small port of [PicaSim](https://github.com/Rowlhouse/PicaSim) to the CYD
(ESP32-WROOM-32, 2.8" ST7789 320x240, XPT2046 touch, 4 MB flash, no PSRAM).
It flies a **Weasel** slope glider over PicaSim's **Mountains** heightmap using
PicaSim's own aerofoil/wing force model, with a banded software 3D renderer on
the LCD. Everything runs in the ESP32's internal memory.

![a rendered frame](pc/frame.png)

## Status

| Piece | State |
| --- | --- |
| CYD firmware builds (`cyd2usb`, `cyd2usb_release`) | verified on this PC |
| Renderer + terrain + glider frame | verified on the PC (image above) |
| Flight model (Weasel) | verified on the PC: stable glide, symmetric elevator response |
| Runs on the CYD (COM5) | verified: boots, flies, auto-relaunch, 243 KB heap free |
| DSM2 satellite input | verified on the CYD: packets parsed, TX stick values tracked, correct axis directions |
| Device frame output | verified by streaming a real frame over serial (`tools/frame_dump.py`) |
| Display image, touch mapping | not verifiable from the serial link; needs eyes on the panel |

The firmware is flashed and running on the connected CYD (COM5): it boots,
flies, reads the DSM2 satellite and streams its rendered frames back over
serial for checking. What cannot be verified from a serial link is what the
panel actually looks like - the open ground-rendering issue is documented for
handover in [`docs/HANDOVER-ground.md`](docs/HANDOVER-ground.md).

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
grey = data) sending 16-byte packets at 115200 8N1; the decoder publishes AETR
channels. `PPM_RX_PIN` (GPIO 27) is the shared input, as in the StickTime port.

The S.Bus input is the same proven approach as the StickTime CYD port: the
ESP32's UART does 100000 baud 8E2 with the line inverted in software, so the
receiver's signal wire connects directly.

## Controls

- **DSM2/DSMX satellite** (GPIO 27, primary): AETR sticks from the bound TX.
- **S.Bus transmitter** (GPIO 22, fallback when no satellite packets arrive): AETR sticks.
- **Touch** (last resort): drag the virtual stick in the lower-left area -
  horizontal = aileron, vertical = elevator. A tap relaunches after a crash;
  crashes also auto-relaunch after 2 s.

## Build and checks

Requires PlatformIO Core 6.

```powershell
# firmware (dev build with serial diagnostics)
pio run -e cyd2usb -t upload

# release build (no serial diagnostics)
pio run -e cyd2usb_release -t upload
```

Checks used while building (all run on this PC):

```powershell
tools\check_fast.ps1            # CYD firmware builds
tools\build_native.ps1          # renders pc/frame.png with the same code
# flight test (Zig is the PC compiler on this machine):
& 'C:\tools\zig-x86_64-windows-0.17.1\zig.exe' c++ -std=c++17 -O2 -I src `
    pc/fly_test.cpp src/sim/flight.cpp src/terrain.cpp src/render/renderer.cpp -o pc/fly_test.exe
./pc/fly_test.exe
```

`tools\bake_picasim.py` regenerates `src/data/glider_data.h` (from the Weasel
XML and its aerofoils) and `src/data/terrain_data.h` (from the Meadow heightmap).

## Limits of this build

- One glider (Weasel), one site (Mountains slope), no menu, no sound, no AI, no
  challenges, no saved settings.
- Ground contact is crash-or-rest, not a full wheel/collision model.
- Wing wash interactions, engine wash, slop angles, tethers and tow ropes are
  not ported (they need parts of the game a glider does not use here).
- Inertia is computed from part masses and positions rather than Bullet's
  compound-shape principal inertia (an approximation).
- The visual wing thickness is exaggerated so the glider is visible.

## Credits and licences

- **PicaSim** by Danny Chapman, PolyForm Noncommercial License 1.0.0
  (`vendor/picasim/LICENSE.txt`). This port is a personal, non-commercial
  derivative; all PicaSim data and formulas keep their licence and credit.
- Display/board setup follows the owner's StickTime CYD port (GPL-2.0 code was
  not copied; the S.Bus decoder here is written from the protocol description).
- TFT_eSPI (Bodmer, BSD) and XPT2046_Touchscreen (Paul Stoffregen, MIT) come
  from PlatformIO.
