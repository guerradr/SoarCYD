# 3D on the CYD: lessons from SoarCYD and the StickTime CYD port

What to keep (and what to avoid) when a 3D game has to run at speed on an
ESP32 Cheap Yellow Display: 320x240 ST7789 over SPI, XPT2046 touch, 240 MHz
dual-core, 320 KB DRAM, 4 MB flash, **no PSRAM**.

Every number below was measured on this board unless it says otherwise. The
rules are the ones that survived those measurements.

---

## 1. The budget comes first

A 320x240 RGB565 frame is 150 KB - almost half of DRAM. The SPI link is the
other hard wall: at 80 MHz the panel needs roughly **15 ms per full frame**
just to receive the pixels (StickTime's measurement), so 60 fps is impossible
and ~25 fps is the practical ceiling without a memory mod.

Measured on SoarCYD, a full 3D scene in Pilot view:

| Cost | Typical |
| --- | --- |
| Raster (terrain + glider + backdrop) | 13-25 ms |
| Push over SPI (overlapped with raster) | 5-9 ms |
| Flush total (raster + push) | 20-30 ms |
| Physics (100 Hz, 14-30 panels) | ~1 ms/step |
| Result | 19-28 fps |

Design to that budget: the renderer, not the flight model, is what decides
the frame rate.

## 2. Architecture that works: banded, double-buffered, z-buffered

- **Never allocate a full framebuffer.** Render horizontal bands (16 rows =
  10,240 bytes each) and push them as they finish.
- **Two colour band buffers + one depth buffer** (3 x 10 KB from the heap) let
  band N+1 rasterise while band N is still being pushed by DMA. This overlap
  measured **+4.5 fps (21.5 -> 26.0, +21%)** on SoarCYD.
- Bands are pushed **bottom-to-top**; anything that reassembles a frame must
  reverse them (the frame-dump tools do).
- Keep a **depth buffer per band** and sort triangles near-first: occluded
  pixels are rejected before their colour is computed. That is where the
  per-pixel cost goes on a slope that covers the screen.
- A **depth-only triangle** pass (no colour write) is the cheap way to make a
  photographic backdrop solid: rasterise the heightfield before the colour
  triangles and the glider hides behind photographed ridges without touching
  the photo pixels.
- Clip depth-only work to the **colour geometry's screen bounding box**. If no
  colour triangle can draw there, no depth work is needed.

## 3. Rasteriser correctness is not optional

- The banded triangle rasteriser had an x-step sign bug (`+e0dx` instead of
  `-e0dy`) that sheared every triangle that was not near 45 degrees. It looked
  like "terrain shards" and survived four versions of blaming the display,
  shading and camera. **Test the rasteriser against a double-precision oracle**
  with giant triangles, quads sharing a diagonal, a terrain grid across band
  seams and a near-plane clip.
- Use a **per-edge conservative epsilon in pixels** (0.05 px), not a fraction
  of the triangle area: an area-scaled epsilon spills up to ~5 px on huge
  triangles.
- **Band identity test**: render the same scene with 15 bands and with one
   240-row band and byte-compare. If they differ, the fault is in the band
  logic, not the geometry.
- Clip before projecting when a vertex is behind the eye; a fan that straddles
  the near plane is where cracks and wild coordinates appear.

## 4. Cost model: pixels, not triangles

- Per-pixel work dominates everything. A full-screen background fill, a photo
  lookup or a translucent card costs far more than hundreds of small
  triangles.
- **Prefer palette indices over RGB565 for full-screen textures.** Sampling a
  `uint8_t` cell and a 16-bit palette was **~10 ms/frame faster** than fetching
  RGB565 directly.
- **Reuse rows when a texel spans 2+ screen rows.** The photo sampler copies
  the previous row for odd rows when `texelRows >= 1.55`; that nearly halves
  the fill cost. When a bake got finer than that, the fast path switched off
  and Flatland dropped from ~19 fps to **~12 fps** at 1536x768 - the resolution
  increase was reverted to 1024x512 for exactly this reason.
- Keep table widths that the hot loop can shift: **power-of-two azimuth bins**
  (512, 1024) use a shift; 768 falls back to a slower wrap path.
- Interpolate the spherical mapping on a **16 px knot grid** and only pay an
  exact per-pixel ray in the few cells near a pole, where the azimuth
  singularity would exceed the error budget.
- Overdraw is the enemy: a depth-only occluder that covers the screen is
  wasted work unless the colour pass behind it is bounded.

## 5. Memory: static RAM is the scarce resource, flash is not

- Put every baked table in **flash** (`const`, in its own namespace so the
  linker keeps it). SoarCYD went from 123.9 KB to **115.0 KB of static RAM**
  while *adding* two planes and two panoramas, simply by making the math types
  (`Vec3`, `Mat3`, `Transform`) `constexpr` so panel tables stopped needing
  runtime constructors and landed in `.bss` no longer.
- If a C++11 aggregate has a member with a default value or a non-constexpr
  constructor, the whole table becomes runtime-initialised RAM. Check the
  map/`nm` output after adding a table.
- **Direct from flash vs a RAM copy**: a RAM copy was only ~0.5 ms/frame faster
  for the panorama, while the copy needed a block the heap cannot supply
  (largest block measured ~110 KB). Sample from flash and keep the heap.
- Watch the **flash cache working set** (32 KB): a 2 MB table streamed
  sequentially is fine, a random walk is not. Row-major tables sampled by
  screen row are sequential; that is why the layout matters.
- Allocate big buffers **once at boot**, log the result, and free a buffer when
  a site no longer needs it. Heap fragmentation, not the free total, is what
  kills an allocation: an 80 KB request failed at 80 KB free / 3 KB largest
  block (StickTime).
- Band buffers must be **DMA-capable** (`MALLOC_CAP_DMA` on the ESP32,
  StickTime's lesson). A normal `malloc` can land in a region DMA cannot read.

## 6. Offscreen views (PIP / magnifier) cost a second scene

- One `Renderer` instance serves everything - a second instance is ~34 KB of
  DRAM you do not have. Render the small view first, flush it to its own
  buffer, then `Begin()` the main frame.
- Use **one shared offscreen buffer** for all small views; SoarCYD's 80x48
  PIP and 64x64 MAG share 8,192 bytes of heap.
- Render only **one** lens at full rate rather than two at half rate: every
  other frame is 50% of the update rate, and the owner notices. Measured lens
  cost 5-7 ms/frame; at 24 fps that is a 10-15% fps drop, within budget.
- A model-only view needs no ground and no horizon: `SetSky(key)` + a keyed
  blit gives transparency for free, and a flat background makes the model's
  attitude readable.

## 7. HUD and overlays are cheap - if you choose the right primitive

- The overlay list has a hard budget (**96** in SoarCYD). If it overflows, the
  tail is silently dropped - that is how radio buttons and menu rows vanished
  once. Assert the budget in tests.
- **Alpha-blended cards are expensive**: 4.4 ms of raster for a HUD of them,
  above the 1.5 ms plan limit. **Outlined text over the scene** cost only
  +1.43 ms and reads better on a small panel. Keep alpha panels for rare,
  large elements (crash banner).
- Text is an overlay, not a triangle: 14 text items are far cheaper than the
  same area filled with rectangles.
- Outlined text needs a fast scale-1 path (glyph + 4-neighbour outline); a
  generic scaled path is several times slower.

## 8. Geometry budgets

- SoarCYD's batch caps are **MAX_VERTS = 1300, MAX_TRIS = 1400** for
  terrain + glider + shadow + lens frame combined. The ASW15 airframe plus the
  14x14 terrain needs ~1120 vertices, so 1300 leaves headroom.
- Budget the whole frame, not the model: a 285-triangle plane is 855 vertices
  by itself (3 per triangle with per-face colours), plus 196 terrain + 13
  shadow vertices = 1064.
- Per-face colours need every triangle to own its vertices; sharing them lets
  Gouraud interpolation bleed colours between faces and makes the model
  unreadable.
- Weld/decimate meshes at bake time. A 143 KB AC3D model became 285 triangles
  with a 2.5 (model-unit) grid weld; the silhouette survived, the raster cost
  did not.
- Mark wing tips relative to each mesh's own span, not a fixed millimetre
  threshold: a fixed 380-mm rule covered the whole 5 m ASW15 wing and half of
  the 1.5 m Extra3D wing.

## 9. Terrain and backdrops

- An analytic terrain (a Gaussian ridge) is nearly free: 14x14 vertices per
  frame, shaded once per style and cached.
- Cache **camera-independent** vertex colours per style; only recompute when
  the scenery changes.
- Use `exp2` with a pre-scaled constant instead of `expf` in the per-vertex
  hot path (sub-centimetre visual error, measurable time saved).
- A **512-entry skyline table** (elevation per azimuth) plus a per-column fill
  beats a flat gradient and is far cheaper than a full distant heightfield.
- The sun is a few depth-tested billboard discs at 420-442 m: real triangles so
  terrain occludes it, and discs (not annuli) so overlapping edges cannot
  leave one-pixel seams.
- Heightfield photofields: 129x129 at 20 m is enough for collision and the
  depth occluder; a finer grid blows the vertex budget for the occluder long
  before it looks better.

## 10. The display push path

- `SPI_FREQUENCY=80000000` works on the CYD2USB; 40 MHz is the safe fallback.
- TFT_eSPI's DMA push is the fast path. Overlap the **byte swap** with the
  in-flight DMA (swap the next band while the previous one transfers) instead
  of serialising ~7 ms of swapping per frame.
- Verify the panel, not just the buffer: read back a known bar pattern in DMA
  and blocking modes and compare hashes. SoarCYD: `Y` self-test
  `fa73e20e == fa73e20e`, `H` raw hash `34821541` in both modes.
- A 200-frame identity soak (same scene, per-band hashes) catches band races
  and stale buffers that a single frame cannot.
- Touch and display belong on different SPI buses (VSPI vs HSPI here); sharing
  one bus serialises them.

## 11. Bake at build time, measure on the device

- Generate every big table on the PC (panorama strips, heightfields, aerofoil
  graphs, meshes) and commit the generated header. The device should only
  index it.
- Parameterise the bakers (`--w/--h/--src/--out/--ns/...`) instead of editing
  constants: the same script then produces Mountains and Flatland.
- Keep the `constexpr` data in a named namespace and put it in flash; a table
  in a function-local `static const` can still land in RAM depending on the
  toolchain.
- The generated header is text; its size on disk is not the data size. What
  matters is the linked image (`pio run` prints RAM/Flash usage).

## 12. Measurement discipline

- Numbers from the device, not from how the panel looks: `[sim]` lines print
  fps, raster/flush/push ms, heap, stack and triangles; frame dumps over
  serial become PNGs for inspection.
- Add **A/B toggles** for the thing under test: `K` (DMA overlap vs blocking),
  `F` (photo backdrop on/off), `Z` (lens), `V` (view). A 4-second average with
  and without tells you the real cost.
- Cross-check the device with a PC build of the same code: an oracle for the
  rasteriser and a byte-identical band comparison catch what a panel cannot
  show.
- Beware measurements taken on the **start screen**: its cached frame is not
  a live flight. Early samples showed "fps 0" and were discarded only after
  realising the flight was paused - always check that the flight is running.
- FPS varies with pose. Compare like with like (same site, same phase) and
  record the window length.

## 13. What StickTime taught the same board

StickTime is a 2D game, but its CYD port solves the same display problem and
its findings transfer:

- **No full framebuffer.** The game's draw calls are recorded (200-320 calls,
  a few KB) and replayed into bands - the same record/replay idea as a 3D
  display list, and it keeps a 150 KB buffer out of the heap.
- **Bands of 16 rows fit the cache** while every layer (sky, ground, overlays,
  text) is drawn on them; larger bands re-fetch pixels from memory for each
  layer. On a Pi 4, 16-row bands beat 6 bands by 15%.
- **DMA-capable buffers** (`heap_caps_malloc(MALLOC_CAP_DMA)`) are required for
  `pushImageDMA`.
- The **SPI floor is ~15 ms per frame at 80 MHz**; with ~19 ms of Lua the frame
  costs 45-55 ms unless the push of frame N overlaps the game of frame N+1.
  Practical ceiling without a RAM mod: **~25 fps**.
- Record text as one command per run, not per glyph.
- A full GC every few frames keeps the largest contiguous block inside the pool
  (peak 218 KB -> 181-196 KB); an out-of-memory frame is collected and retried
  once.
- Touch and display on separate SPI buses.
- Don't assume 25 fps: re-measure with the real game before promising it.

## 14. Anti-aliasing: measured, not assumed

The rasteriser draws hard edges, so AA is tempting, but on this CPU it is a
real fraction of the frame. FXAA (edge detect on a 4-neighbour luma cross,
then a half blend toward the neighbour average, applied to the finished band
before the HUD overlays) was implemented and measured:

| Site | AA off | AA on | Cost |
| --- | --- | --- | --- |
| Meadow (analytic) | 26-27 fps, raster 15.5 ms | 21 fps, raster 27.5 ms | ~12 ms (-19%) |
| MtnPhoto (photo) | 27-28 fps, raster 16 ms | 15 fps, raster 44 ms | ~28 ms (-44%) |
| Flatland (photo) | 20 fps, raster 26 ms | 11-12 fps, raster 57 ms | ~31 ms (-45%) |

Lessons:
- The naive filter (five luma computations per pixel) cost **~36 ms**; computing
  luma once per pixel into rolling rows and skipping flat rows brought it to
  ~12 ms on analytic terrain. Photo textures have no flat rows, so they stay
  expensive.
- Ship AA as an **option, default off**, with a runtime toggle (menu row, NVS,
  serial key): it is a taste trade (smooth edges vs 20-45% of the frame rate),
  and the toggle is the rollback.
- MSAA 2x or SSAA 2x would cost more than FXAA (more fragments, or 4x the
  fill), so FXAA is the only variant worth keeping on this board.

## 15. Anti-patterns (each of these was tried and cost something)

| Tried | Why it failed |
| --- | --- |
| Full 320x240 framebuffer | 150 KB, almost half of DRAM |
| Alpha-blended HUD cards | 4.4 ms raster, over the 1.5 ms limit |
| RGB565 full-screen photo table | ~10 ms/frame slower than palette indices |
| Copying the panorama to RAM | No heap block large enough; saved only ~0.5 ms |
| Rendering PIP and MAG every 3rd/6th frame | Halved update rate; exclusive full-rate lens is better |
| Two `Renderer` instances | ~34 KB DRAM |
| 1536x768 Flatland panorama | Texel rows < 1.55 px, row-pair path off, ~12 fps |
| Non-power-of-two panorama width | Falls off the shift-based azimuth path |
| Runtime-initialised baked tables | 12+ KB of RAM; `constexpr` constructors move them to flash |
| Fixed 0.8 m wing-tip contact point | Wrong for a 5 m sailplane, and CG-only lift let tips sink into hills |
| Area-scaled raster epsilon | Up to ~5 px spill on giant triangles |

## 16. Checklist for a new 3D project on the CYD

1. Compute the frame budget from the SPI floor (15 ms) and aim for 20-30 fps.
2. Write the banded renderer with depth, double-buffered colour bands and DMA
   overlap from day one.
3. Prove the rasteriser on the PC against an oracle, and the bands byte-identical.
4. Keep a full frame at zero permanent RAM: one scene renderer, one shared
   offscreen buffer.
5. Prefer palette indices for full-screen images and outlined text for the HUD.
6. Put all baked data in flash; watch static `.bss` after every table.
7. Measure on the device with A/B toggles and frame dumps; keep a 200-frame
   identity soak as a regression.
8. Never trade resolution for an unmeasured fps guess - bake, flash, measure,
   and revert if the fast path is lost.
