#!/usr/bin/env python3
"""Bakes PicaSim's Mountains panorama heightfield into a photo strip.

PicaSim stores its panoramas as a heightfield around the site
(SystemData/Panoramas/<name>/heightmap.raw + Panorama.xml). This reads that
heightfield, raycasts it from the panorama camera and writes the result as an
RGB565 image indexed by azimuth and elevation - a photograph of the valley and
the peaks, which is what the device then samples per pixel.

Usage: python tools/bake_panorama.py [--w 1024] [--h 160] [--preview out.png]
"""
import argparse
import math
import os

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "vendor", "picasim", "data", "SystemData", "Panoramas", "Mountains")
OUT = os.path.join(ROOT, "src", "data", "mountains_panorama.h")

# From Panorama.xml.
NX = 513
DX = 5.0
MIN_Z = -25.0
MAX_Z = 141.75
CAM_X = 920.0
CAM_Y = 2100.0
CAM_Z = 122.73

EL_TOP = math.radians(35.0)
EL_BOTTOM = math.radians(-8.0)


def load_heights():
    raw = np.fromfile(os.path.join(SRC, "heightmap.raw"), dtype="<u2")
    if raw.size != NX * NX:
        raise SystemExit("unexpected heightmap size %d" % raw.size)
    h = MIN_Z + raw.astype(np.float64) / 65535.0 * (MAX_Z - MIN_Z)
    return h.reshape(NX, NX)


def sample_bilinear(h, xs, ys):
    """Heights at world positions given in metres from the heightfield origin."""
    gx = np.clip(xs / DX, 0, NX - 1.001)
    gy = np.clip(ys / DX, 0, NX - 1.001)
    x0 = np.floor(gx).astype(np.int32)
    y0 = np.floor(gy).astype(np.int32)
    fx = gx - x0
    fy = gy - y0
    a = h[y0, x0]
    b = h[y0, x0 + 1]
    c = h[y0 + 1, x0]
    d = h[y0 + 1, x0 + 1]
    return (a * (1 - fx) * (1 - fy) + b * fx * (1 - fy) + c * (1 - fx) * fy + d * fx * fy)


def rgb(r, g, b):
    return (int(r) << 11) | (int(g) << 5) | int(b)


def terrain_colour(height, shade, dist):
    """Height ramp (field, forest, rock, snow), lit, then hazed with distance."""
    if height < 20.0:
        c = (96.0, 128.0, 78.0)
    elif height < 45.0:
        t = (height - 20.0) / 25.0
        c = (96.0 + (74.0 - 96.0) * t, 128.0 + (112.0 - 128.0) * t, 78.0 + (70.0 - 78.0) * t)
    elif height < 95.0:
        t = (height - 45.0) / 50.0
        c = (74.0 + (118.0 - 74.0) * t, 112.0 + (116.0 - 112.0) * t, 70.0 + (108.0 - 70.0) * t)
    elif height < 125.0:
        t = (height - 95.0) / 30.0
        c = (118.0 + (150.0 - 118.0) * t, 116.0 + (150.0 - 116.0) * t, 108.0 + (150.0 - 108.0) * t)
    else:
        t = min(1.0, (height - 125.0) / 12.0)
        c = (150.0 + (236.0 - 150.0) * t, 150.0 + (240.0 - 150.0) * t,
             150.0 + (246.0 - 150.0) * t)
    r = min(255.0, c[0] * shade)
    g = min(255.0, c[1] * shade)
    b = min(255.0, c[2] * shade)
    # Haze: distant ground washes out toward the sky colour.
    haze = 1.0 - math.exp(-dist / 1400.0)
    haze *= 0.85
    r = r + (205.0 - r) * haze
    g = g + (218.0 - g) * haze
    b = b + (238.0 - b) * haze
    return (r, g, b)


def sky_colour(el):
    """Clear sky, deep blue overhead fading to haze at the horizon."""
    t = min(1.0, max(0.0, el / 0.55))
    t = t * t  # the horizon band is narrow
    r = 208.0 + (62.0 - 208.0) * t
    g = 221.0 + (116.0 - 221.0) * t
    b = 242.0 + (190.0 - 242.0) * t
    return (r, g, b)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--w", type=int, default=1024, help="azimuth bins over a full turn")
    ap.add_argument("--h", type=int, default=160, help="elevation rows")
    ap.add_argument("--preview", default="")
    args = ap.parse_args()

    h = load_heights()
    W, H = args.w, args.h

    # Ray steps: fine near the camera (the near ridge), coarse for the far peaks.
    steps = list(np.arange(4.0, 400.0, 3.0)) + list(
        np.geomspace(400.0, 2600.0, 90))
    steps = np.array(steps)

    rows_el = EL_TOP + (EL_BOTTOM - EL_TOP) * (np.arange(H) + 0.5) / H
    img = np.zeros((H, W, 3), dtype=np.float64)

    # Light: the same direction the CYD renderer uses for the hill mesh.
    light = np.array([0.5, -0.3, 0.8])
    light /= np.linalg.norm(light)

    for a in range(W):
        az = -math.pi + (a + 0.5) * 2.0 * math.pi / W
        ca, sa = math.cos(az), math.sin(az)
        xs = CAM_X + ca * steps
        ys = CAM_Y + sa * steps
        hs = sample_bilinear(h, xs, ys)
        # Surface normal from the heightfield gradient, so faces turned to the
        # light are bright and the shaded side is dark - that is what makes the
        # strip read as a photograph rather than a silhouette.
        hx = (sample_bilinear(h, xs + 6, ys) - sample_bilinear(h, xs - 6, ys)) / 12.0
        hy = (sample_bilinear(h, xs, ys + 6) - sample_bilinear(h, xs, ys - 6)) / 12.0
        nl = np.array([-hx, -hy, np.ones_like(hx)])
        nn = np.sqrt((nl ** 2).sum(axis=0))
        nx, ny, nz = nl[0] / nn, nl[1] / nn, nl[2] / nn
        lambert = nx * light[0] + ny * light[1] + nz * light[2]
        shade = np.clip(0.62 + 0.55 * np.maximum(0.0, lambert), 0.5, 1.25)

        el = np.arctan2(hs - CAM_Z, steps)
        # Visible surface at a given elevation: the *nearest* point along the ray
        # whose elevation reaches it - everything beyond is behind it.
        hit = (el[None, :] >= rows_el[:, None])
        idx = np.argmax(hit, axis=1)
        any_hit = hit.any(axis=1)

        for y in range(H):
            e = rows_el[y]
            if not any_hit[y]:
                img[y, a] = sky_colour(e)
                continue
            i = idx[y]
            img[y, a] = terrain_colour(hs[i], shade[i], steps[i])

    # Sky above everything else, computed per row once.
    for y in range(H):
        row = img[y]
        unset = np.all(np.abs(row - sky_colour(rows_el[y])) < 1e-6, axis=1)
        # rows fully out of terrain keep the sky colour already written
    # Fill any pixel that never got a hit (e.g. beyond the heightfield edge).
    # Quantise to 256 colours: the fill then costs one byte per pixel instead of
    # two. Measured on the device, the 16-bit texture was 10 ms a frame slower
    # than the same coverage from an index table, so the index table wins.
    from PIL import Image
    img = np.clip(img, 0, 255).astype(np.uint8)
    pil = Image.fromarray(img, "RGB")
    pal_img = pil.convert("P", palette=Image.ADAPTIVE, colors=256)
    idx = np.asarray(pal_img, dtype=np.uint8)
    pal = np.array(pal_img.getpalette()[:768], dtype=np.uint8).reshape(256, 3)
    pal16 = ((pal[:, 0].astype(np.uint16) >> 3) << 11) | \
            ((pal[:, 1].astype(np.uint16) >> 2) << 5) | \
            (pal[:, 2].astype(np.uint16) >> 3)
    if args.preview:
        try:
            from PIL import Image
            Image.fromarray(img, "RGB").save(args.preview)
            print("preview", args.preview)
        except ImportError:
            print("no PIL, no preview")

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="ascii") as f:
        f.write("// Generated by tools/bake_panorama.py from PicaSim's Mountains\n")
        f.write("// panorama heightfield (SystemData/Panoramas/Mountains). Do not edit.\n")
        f.write("#ifndef PICASIM_MOUNTAINS_PANORAMA_H\n#define PICASIM_MOUNTAINS_PANORAMA_H\n\n")
        f.write("#include <stdint.h>\n\n")
        f.write("namespace pica_mountains {\n")
        f.write("static const int kPanW = %d;  // azimuth bins over a full turn\n" % W)
        f.write("static const int kPanH = %d;  // elevation rows, top to bottom\n" % H)
        f.write("static constexpr float kElTop = %.6ff;\n" % EL_TOP)
        f.write("static constexpr float kElBottom = %.6ff;\n" % EL_BOTTOM)
        f.write("static const uint16_t kPalette[256] = {")
        for i, v in enumerate(pal16):
            f.write(("\n  " if i % 8 == 0 else " ") + "0x%04X," % v)
        f.write("\n};\n")
        f.write("static const uint8_t kCells[kPanH][kPanW] = {\n")
        for y in range(H):
            f.write("  {" + ",".join("%3d" % v for v in idx[y]) + "},\n")
        f.write("};\n}  // namespace pica_mountains\n\n#endif\n")
    print("wrote", OUT, os.path.getsize(OUT), "bytes, %dx%d" % (W, H))


if __name__ == "__main__":
    main()
