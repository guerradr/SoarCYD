#!/usr/bin/env python3
"""Bakes PicaSim's Mountains panorama heightfield into a photo strip.

PicaSim stores its panoramas as a heightfield around the site
(SystemData/Panoramas/<name>/heightmap.raw + Panorama.xml). This reads that
heightfield, raycasts it from the panorama camera and writes the result as an
RGB565 image indexed by azimuth and elevation - a photograph of the valley and
the peaks, which is what the device then samples per pixel.

The strip covers +35 to -45 degrees by default: down to -8 (the old range) the
rows below it used to clamp to the bottom row, which smeared the horizon colour
vertically down the screen when looking down the hill.

Usage: python tools/bake_panorama.py [--w 1024] [--h 320] [--el-top 35]
       [--el-bottom -45] [--out ...] [--ns pica_mountains] [--preview out.png]
"""
import argparse
import math
import os

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "vendor", "picasim", "data", "SystemData", "Panoramas", "Mountains")

# From Panorama.xml.
NX = 513
DX = 5.0
MIN_Z = -25.0
MAX_Z = 141.75
CAM_X = 920.0
CAM_Y = 2100.0
CAM_Z = 122.73

# Lighting.xml: lightBearing 240, lightElevation 70. PicaSim offsets the bearing
# by -90 for a panorama skybox (Environment.cpp), so the light the photograph was
# taken under comes from 150 degrees.
LIGHT_BEARING_DEG = 150.0
LIGHT_ELEVATION_DEG = 70.0


def load_heights(src=SRC):
    raw = np.fromfile(os.path.join(src, "heightmap.raw"), dtype="<u2")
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


def mix(a, b, t):
    t = min(1.0, max(0.0, t))
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def terrain_colour(height, shade, dist, slope):
    """Alpine ramp (meadow, forest, rock, snow), rock on steep faces, lit and
    hazed with distance."""
    if height < 35.0:
        c = mix((104.0, 138.0, 78.0), (66.0, 108.0, 56.0), height / 35.0)
    elif height < 112.0:
        c = mix((66.0, 108.0, 56.0), (58.0, 86.0, 52.0), (height - 35.0) / 77.0)
    elif height < 128.0:
        c = mix((58.0, 86.0, 52.0), (118.0, 114.0, 108.0), (height - 112.0) / 16.0)
    elif height < 138.0:
        c = mix((118.0, 114.0, 108.0), (196.0, 196.0, 196.0), (height - 128.0) / 10.0)
    else:
        c = mix((196.0, 196.0, 196.0), (248.0, 250.0, 255.0), min(1.0, (height - 138.0) / 6.0))
    # Steep ground loses soil and trees: bare rock.
    rock = min(1.0, max(0.0, (slope - 0.5) / 0.6))
    c = mix(c, (112.0, 106.0, 100.0), rock * 0.75)
    # Snow: only high ground, and it does not hold on the steepest faces.
    if height > 126.0:
        snow = min(1.0, (height - 126.0) / 14.0) * (1.0 - 0.7 * rock)
        c = mix(c, (248.0, 250.0, 255.0), snow)
    r = min(255.0, c[0] * shade)
    g = min(255.0, c[1] * shade)
    b = min(255.0, c[2] * shade)
    # Haze: distant ground washes out toward the horizon colour.
    haze = (1.0 - math.exp(-dist / 2200.0)) * 0.65
    r = r + (196.0 - r) * haze
    g = g + (214.0 - g) * haze
    b = b + (238.0 - b) * haze
    return (r, g, b)


def sky_colour(el):
    """Clear sky, deep blue overhead fading to haze at the horizon."""
    t = min(1.0, max(0.0, el / 0.55))
    t = t * t  # the horizon band is narrow
    r = 208.0 + (58.0 - 208.0) * t
    g = 221.0 + (110.0 - 221.0) * t
    b = 242.0 + (188.0 - 242.0) * t
    return (r, g, b)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--w", type=int, default=1024, help="azimuth bins over a full turn")
    ap.add_argument("--h", type=int, default=320, help="elevation rows")
    ap.add_argument("--el-top", type=float, default=35.0, help="degrees")
    ap.add_argument("--el-bottom", type=float, default=-45.0, help="degrees")
    ap.add_argument("--out", default=os.path.join(ROOT, "src", "data", "mountains_panorama.h"))
    ap.add_argument("--ns", default="pica_mountains")
    ap.add_argument("--preview", default="")
    args = ap.parse_args()

    el_top = math.radians(args.el_top)
    el_bottom = math.radians(args.el_bottom)

    h = load_heights()
    W, H = args.w, args.h

    # Ray steps: fine near the camera (the near ridge), coarse for the far peaks.
    steps = np.array(list(np.arange(4.0, 400.0, 3.0)) + list(np.geomspace(400.0, 2600.0, 90)))

    rows_el = el_top + (el_bottom - el_top) * (np.arange(H) + 0.5) / H
    img = np.zeros((H, W, 3), dtype=np.float64)

    lb = math.radians(LIGHT_BEARING_DEG)
    le = math.radians(LIGHT_ELEVATION_DEG)
    light = np.array([math.cos(lb) * math.cos(le), math.sin(lb) * math.cos(le), math.sin(le)])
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
        slope = np.sqrt(hx * hx + hy * hy)

        el = np.arctan2(hs - CAM_Z, steps)
        # Visible surface at a given elevation: the *nearest* point along the ray
        # whose elevation reaches it - everything beyond is behind it.
        hit = (el[None, :] >= rows_el[:, None])
        idx = np.argmax(hit, axis=1)
        any_hit = hit.any(axis=1)

        for y in range(H):
            e = rows_el[y]
            if not any_hit[y]:
                # Below the horizon with no terrain caught: the valley floor in
                # haze, never sky-blue ground.
                img[y, a] = sky_colour(e) if e >= 0.0 else (96.0, 122.0, 92.0)
                continue
            i = idx[y]
            img[y, a] = terrain_colour(hs[i], shade[i], steps[i], slope[i])

    # Quantise to 256 colours: the fill then costs one byte per pixel instead of
    # two. Measured on the device, the 16-bit texture was 10 ms a frame slower
    # than the same coverage from an index table, so the index table wins.
    from PIL import Image
    img8 = np.clip(img, 0, 255).astype(np.uint8)
    pil = Image.fromarray(img8, "RGB")
    pal_img = pil.convert("P", palette=Image.ADAPTIVE, colors=256)
    idx = np.asarray(pal_img, dtype=np.uint8)
    pal = np.array(pal_img.getpalette()[:768], dtype=np.uint8).reshape(256, 3)
    pal16 = ((pal[:, 0].astype(np.uint16) >> 3) << 11) | \
            ((pal[:, 1].astype(np.uint16) >> 2) << 5) | \
            (pal[:, 2].astype(np.uint16) >> 3)
    if args.preview:
        Image.fromarray(img8, "RGB").save(args.preview)
        print("preview", args.preview)

    guard = "PICASIM_" + os.path.splitext(os.path.basename(args.out))[0].upper() + "_H"
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "w", encoding="ascii") as f:
        f.write("// Generated by tools/bake_panorama.py from PicaSim's Mountains\n")
        f.write("// panorama heightfield (SystemData/Panoramas/Mountains). Do not edit.\n")
        f.write("#ifndef %s\n#define %s\n\n" % (guard, guard))
        f.write("#include <stdint.h>\n\n")
        f.write("namespace %s {\n" % args.ns)
        f.write("static const int kPanW = %d;  // azimuth bins over a full turn\n" % W)
        f.write("static const int kPanH = %d;  // elevation rows, top to bottom\n" % H)
        f.write("static constexpr float kElTop = %.6ff;\n" % el_top)
        f.write("static constexpr float kElBottom = %.6ff;\n" % el_bottom)
        f.write("static const uint16_t kPalette[256] = {")
        for i, v in enumerate(pal16):
            f.write(("\n  " if i % 8 == 0 else " ") + "0x%04X," % v)
        f.write("\n};\n")
        f.write("static const uint8_t kCells[kPanH][kPanW] = {\n")
        for y in range(H):
            f.write("  {" + ",".join("%3d" % v for v in idx[y]) + "},\n")
        f.write("};\n}  // namespace %s\n\n#endif\n" % args.ns)
    print("wrote", args.out, os.path.getsize(args.out), "bytes, %dx%d" % (W, H))


if __name__ == "__main__":
    main()
