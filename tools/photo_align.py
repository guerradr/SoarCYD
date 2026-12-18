#!/usr/bin/env python3
"""Aligns the baked photofield with PicaSim's heightfield (the world frame).

The MtnPhoto site is PicaSim's MountainsDynamicSoaring panorama: a photographic
cubemap of a real valley, and - in PicaSim - also a 513x513 heightfield that is
used for collision and for depth-only occlusion. The two must share one azimuth
frame, or the glider crashes on the wrong silhouette and the depth mesh hides it
behind the wrong hill.

This tool measures that frame offset instead of assuming it:

  1. raycasts the heightfield from the panorama camera -> skyline elevation per
     world azimuth (the frame physics must use), also recording how far each
     ray stays inside the heightfield table and where its skyline peak is;
  2. reads the sky/terrain boundary out of the baked photo strip
     (src/data/ds_panorama.h) -> skyline elevation per table azimuth;
  3. slides the photo against the heightfield over every candidate rotation in
     both orientations (normal and left-right mirrored), using only columns
     whose heightfield rays stay inside the table for a meaningful distance
     (the peak at least 100 m inside the edge, and the ray itself inside for
     more than 650 m);
  4. reports the best candidates for each orientation and verifies that the
     declared rotation (TerrainStyle::photoAzOffset, -90 degrees) is the clear
     winner and that a mirrored photo is clearly worse.

Usage:
  python tools/photo_align.py                  # report + verify, exit 1 on fail
  python tools/photo_align.py --profiles       # ASCII skyline comparison
  python tools/photo_align.py --declared -90 --step 1.0
"""
import argparse
import math
import os
import re

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# --- PicaSim's Mountains heightfield (Panorama.xml) -------------------------
NX = 513
DX = 5.0
MIN_Z = -25.0
MAX_Z = 141.75
# MountainsDynamicSoaring/Panorama.xml cameraPos, in heightfield coordinates.
CAM_X = 650.369
CAM_Y = 2006.53
CAM_Z = 126.249
# Terrain.cpp: world = heightfield position + (xMin, xMin, 0), xMin = -size/2.
TERRAIN_SIZE = (NX - 1) * DX
X_MIN = -0.5 * TERRAIN_SIZE

# --- the baked photo strip --------------------------------------------------
PAN_H = r"src/data/ds_panorama.h"

# Meaningful-coverage limits for heightfield rays (metres).
PEAK_MARGIN = 100.0
EXIT_MIN = 650.0

# The offset declared by TerrainStyle::photoAzOffset for MtnPhoto, degrees.
DECLARED_DEG = -90.0


def load_heights():
    raw = np.fromfile(os.path.join(ROOT, "vendor", "picasim", "data", "SystemData",
                                   "Panoramas", "Mountains", "heightmap.raw"), dtype="<u2")
    if raw.size != NX * NX:
        raise SystemExit("unexpected heightmap size %d" % raw.size)
    h = MIN_Z + raw.astype(np.float64) / 65535.0 * (MAX_Z - MIN_Z)
    return h.reshape(NX, NX)


def load_photo():
    """Palette RGB and the index table from the generated header."""
    text = open(os.path.join(ROOT, PAN_H), encoding="ascii").read()
    pal_txt = re.search(r"kPalette\[256\] = \{(.*?)\};", text, re.S).group(1)
    pal = [int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{4})", pal_txt)]
    body = re.search(r"kCells\[kPanH\]\[kPanW\] = \{(.*?)\n\};", text, re.S).group(1)
    rows = re.findall(r"\{([^{}]*)\}", body)
    cells = np.array([[int(v) for v in r.split(",")] for r in rows], dtype=np.int16)
    p = np.array(pal, dtype=np.int32)
    rgb = np.stack([((p >> 11) & 31) * 255 // 31,
                    ((p >> 5) & 63) * 255 // 63,
                    (p & 31) * 255 // 31], axis=1).astype(np.float32)
    return rgb[cells], cells.shape  # ((H, W, 3), (H, W))


def skyline_heightfield(h, az, steps):
    """Highest terrain elevation along each azimuth, its range, and how far
    the ray stays inside the heightfield table. All returns are per azimuth:
    elevation (radians), peak range (m), exit range (m), has-terrain mask."""
    ca, sa = np.cos(az), np.sin(az)
    xs = CAM_X + ca[:, None] * steps[None, :]
    ys = CAM_Y + sa[:, None] * steps[None, :]
    gx = np.clip(xs / DX, 0, NX - 1.001)
    gy = np.clip(ys / DX, 0, NX - 1.001)
    x0 = np.floor(gx).astype(np.int32)
    y0 = np.floor(gy).astype(np.int32)
    fx = gx - x0
    fy = gy - y0
    hs = (h[y0, x0] * (1 - fx) * (1 - fy) + h[y0, x0 + 1] * fx * (1 - fy) +
          h[y0 + 1, x0] * (1 - fx) * fy + h[y0 + 1, x0 + 1] * fx * fy)
    # The table is [0, TERRAIN_SIZE) along both axes; samples outside it are
    # masked, otherwise the clamped edge reads as a wall at infinity.
    inside = (xs > 0) & (xs < TERRAIN_SIZE) & (ys > 0) & (ys < TERRAIN_SIZE)
    elev = np.where(inside, np.arctan2(hs - CAM_Z, steps[None, :]), -np.inf)
    best_idx = np.argmax(elev, axis=1)
    best = elev[np.arange(len(az)), best_idx]
    peak_r = steps[best_idx].astype(np.float64)
    # Rays leave the table once; the last inside sample is the meaningful reach.
    first_out = np.argmax(~inside, axis=1)
    all_in = inside.all(axis=1)
    exit_r = np.where(all_in, steps[-1], steps[np.maximum(first_out - 1, 0)]).astype(np.float64)
    has = np.isfinite(best)
    return np.where(has, best, -1.5), peak_r, exit_r, has


def photo_skyline(rgb):
    """Sky/terrain boundary row per column of the baked strip.

    Terrain is olive/brown (blue clearly below green) or dark; sky is blue
    dominant or bright cloud. A lone dark bluish cloud pixel is not terrain:
    the dark rule also needs blue not to dominate green. The boundary is the
    first row of ten consecutive terrain rows, so it is the real skyline start
    rather than a window that begins three rows early.
    """
    H, W, _ = rgb.shape
    lum = rgb.mean(axis=2)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    terr = ((b < g - 4) & (b < 195)) | ((lum < 75) & (b <= g + 6))
    run = 10
    csum = np.apply_along_axis(
        lambda c: np.convolve(c.astype(np.int32), np.ones(run, dtype=np.int32), mode="valid"),
        0, terr)
    hits = csum >= run
    boundary = np.where(hits.any(axis=0), np.argmax(hits, axis=0), H - 1)
    return boundary.astype(np.int32), hits.any(axis=0), lum


def boundary_elevation(boundary, H):
    el_top = math.pi / 2
    el_bottom = -math.pi / 2
    return el_top + (el_bottom - el_top) * (boundary + 0.5) / H


def score_offset(dem_el, photo_el, offsets_deg, covered, mirror=False):
    """Median absolute elevation error for each candidate offset, in radians.
    Only world columns in `covered` score. Photo column for world index i is
    (i + shift) mod W; mirroring reverses the photo columns first."""
    W = len(photo_el)
    p = photo_el[::-1] if mirror else photo_el
    idx = np.flatnonzero(covered)
    out = []
    for off in offsets_deg:
        shift = int(round(off / 360.0 * W))
        sampled = p[(idx + shift) % W]
        out.append(float(np.median(np.abs(dem_el[idx] - sampled))))
    return np.array(out)


def error_at(dem_el, photo_el, off_deg, covered, mirror=False):
    return float(score_offset(dem_el, photo_el, [off_deg], covered, mirror)[0])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--profiles", action="store_true")
    ap.add_argument("--step", type=float, default=1.0, help="offset search step, degrees")
    ap.add_argument("--declared", type=float, default=DECLARED_DEG,
                    help="declared photo azimuth offset, degrees (default -90)")
    ap.add_argument("--report-only", action="store_true",
                    help="print the alignment without failing on the declared offset")
    args = ap.parse_args()

    h = load_heights()
    rgb, (H, W) = load_photo()
    az = -math.pi + (np.arange(W) + 0.5) * 2.0 * math.pi / W
    # Dense near field (2 m) and logarithmic far field up to 3 km.
    steps = np.concatenate([np.arange(2.0, 600.0, 2.0), np.geomspace(600.0, 3000.0, 80)])
    dem_el, peak_r, exit_r, has = skyline_heightfield(h, az, steps)
    boundary, has_terrain, lum = photo_skyline(rgb)
    photo_el = boundary_elevation(boundary, H)

    # A column is usable only when its heightfield skyline is a real interior
    # peak (not the faded table edge) and the ray stays inside the table for a
    # meaningful distance. Directions that leave the 2.56 km table early show
    # distant mountains in the photograph that the heightfield does not hold.
    covered = has & (peak_r + PEAK_MARGIN < exit_r) & (exit_r > EXIT_MIN)
    print("heightfield skyline: %.1f..%.1f deg, usable coverage %.0f%% of the turn "
          "(%d/%d columns)" % (math.degrees(dem_el.min()), math.degrees(dem_el.max()),
                               100.0 * covered.mean(), int(covered.sum()), W))
    print("photo  skyline:      %.1f..%.1f deg (%d/%d columns with terrain)"
          % (math.degrees(photo_el.min()), math.degrees(photo_el.max()),
             int(has_terrain.sum()), W))

    offsets = np.arange(-180.0, 180.0, args.step)
    normal = score_offset(dem_el, photo_el, offsets, covered, False)
    mirror = score_offset(dem_el, photo_el, offsets, covered, True)
    n_order = np.argsort(normal)
    m_order = np.argsort(mirror)

    print("\nnormal orientation, best offsets (median |elevation error|):")
    for i in n_order[:6]:
        print("  %+7.1f deg   %.3f deg" % (offsets[i], math.degrees(normal[i])))
    print("  worst: %+7.1f deg   %.3f deg"
          % (offsets[n_order[-1]], math.degrees(normal[n_order[-1]])))

    print("\nmirrored orientation, best offsets (median |elevation error|):")
    for i in m_order[:6]:
        print("  %+7.1f deg   %.3f deg" % (offsets[i], math.degrees(mirror[i])))

    best_n_off = offsets[n_order[0]]
    best_n_err = normal[n_order[0]]
    best_m_off = offsets[m_order[0]]
    best_m_err = mirror[m_order[0]]
    dec_err = error_at(dem_el, photo_el, args.declared, covered, False)
    dec_mirror_err = error_at(dem_el, photo_el, args.declared, covered, True)
    print("\ndeclared %+7.1f deg: normal %.3f deg, mirrored %.3f deg"
          % (args.declared, math.degrees(dec_err), math.degrees(dec_mirror_err)))
    print("margins: normal best vs declared %.3f deg; declared vs mirror best %.3f deg; "
          "declared vs mirrored at declared %.3f deg"
          % (math.degrees(dec_err - best_n_err),
             math.degrees(best_m_err - dec_err),
             math.degrees(dec_mirror_err - dec_err)))

    # The declared rotation must be the best normal rotation (within one search
    # step, since a one-row photo-boundary change is ~0.35 deg), the best mirror
    # must be clearly worse, and a mirror at the declared offset must be far off.
    ok = (abs(best_n_off - args.declared) <= max(args.step, 1.0) and
          dec_err <= best_n_err * 1.10 + 1e-6 and
          best_m_err >= dec_err * 1.30 and
          dec_mirror_err >= dec_err * 3.0)
    verdict = "OK" if ok else "FAIL"
    print("%s: normal best %+.1f deg (%.3f), declared %+.1f (%.3f), mirror best %+.1f (%.3f)"
          % (verdict, best_n_off, math.degrees(best_n_err), args.declared,
             math.degrees(dec_err), best_m_off, math.degrees(best_m_err)))

    if args.profiles:
        shift = int(round(args.declared / 360.0 * W))
        shifted = np.roll(photo_el, -shift)  # shifted[i] = photo_el[i + shift]
        print("\nazimuth  dem_el  photo_el(declared %+.1f)  covered" % args.declared)
        for i in range(0, W, W // 24):
            print("  %6.1f   %6.2f   %6.2f%s"
                  % (math.degrees(az[i]), math.degrees(dem_el[i]),
                     math.degrees(shifted[i]), "" if covered[i] else "   (not covered)"))

    if not ok and not args.report_only:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
