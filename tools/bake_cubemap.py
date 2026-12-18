#!/usr/bin/env python3
"""Bakes PicaSim's cubemap panoramas into an equirectangular palette strip.

PicaSim stores a photofield as a cubemap skybox - six JPEG faces per detail
level (SystemData/Panoramas/<name>/<detail>/{front,back,left,right,up,down}N.jpg)
- drawn around the camera. The CYD samples one palette-index table per pixel, so
this resamples the cube into the same azimuth/elevation layout the renderer
already uses, covering the whole sphere: the pole rows converge on the up and
down face centres, so the sky closes at the zenith instead of being smeared
from the edge row.

Usage: python tools/bake_cubemap.py [--name MountainsDynamicSoaring]
                                   [--w 512] [--h 256] [--preview out.png]
"""
import argparse
import math
import os

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Our world: X and Y horizontal, Z up; azimuth is atan2(y, x), elevation is
# above the horizon. Each cube face is described by its outward normal and the
# world directions its image's right edge (u = +1) and bottom edge (v = +1) point
# along, so a direction d maps to u = dot(d, right)/dot(d, normal).
# Taken exactly from PicaSim's Skybox::RenderUpdate: the base quad is the front
# face with vertices (x, +-s, +-s) at UVs (0,0) (1,0) (1,1) (0,1), so u runs
# toward -Y and v toward -Z ("x is forward", z up). The other faces are that quad
# rotated: right by 270 about Z, back by 180, left by 90, up by 270 about Y and
# down by 90 about Y. Applying those rotations gives the table below - note
# "right" is the viewer's right (-Y when facing +X), and the caps have v along
# +-X, not +-Y.
FACES = {
    "front": ((1, 0, 0), (0, -1, 0), (0, 0, -1)),
    "back": ((-1, 0, 0), (0, 1, 0), (0, 0, -1)),
    "right": ((0, -1, 0), (-1, 0, 0), (0, 0, -1)),
    "left": ((0, 1, 0), (1, 0, 0), (0, 0, -1)),
    "up": ((0, 0, 1), (0, -1, 0), (1, 0, 0)),
    "down": ((0, 0, -1), (0, -1, 0), (-1, 0, 0)),
}


def load_faces(name, detail=1):
    d = os.path.join(ROOT, "vendor", "picasim", "data", "SystemData", "Panoramas", name, str(detail))
    faces = {}
    for face in FACES:
        img = Image.open(os.path.join(d, face + "1.jpg")).convert("RGB")
        faces[face] = np.asarray(img, dtype=np.float32)
    return faces


def sample_direction(faces, dirs):
    """Colour of the cube in direction dirs (..., 3), bilinear inside a face."""
    shape = dirs.shape[:-1]
    d = dirs.reshape(-1, 3)
    out = np.zeros((d.shape[0], 3), dtype=np.float32)
    keys = list(FACES)
    normals = np.array([FACES[k][0] for k in keys], dtype=np.float32)  # (6,3)
    dots = d @ normals.T  # (N,6)
    which = np.argmax(dots, axis=1)
    for fi, face in enumerate(keys):
        sel = which == fi
        if not np.any(sel):
            continue
        dd = d[sel]
        n, right, down = (np.array(FACES[face], dtype=np.float32))
        denom = dd @ n
        denom = np.where(np.abs(denom) < 1e-6, 1e-6, denom)
        u = dd @ right / denom
        v = dd @ down / denom
        img = faces[face]
        H, W = img.shape[:2]
        # Pixel centres: u = -1..1 maps to x = 0..W-1.
        px = np.clip((u + 1.0) * 0.5 * (W - 1), 0, W - 1.001)
        py = np.clip((v + 1.0) * 0.5 * (H - 1), 0, H - 1.001)
        x0 = px.astype(np.int32)
        y0 = py.astype(np.int32)
        fx = (px - x0)[:, None]
        fy = (py - y0)[:, None]
        a = img[y0, x0]
        b = img[y0, x0 + 1]
        c = img[y0 + 1, x0]
        e = img[y0 + 1, x0 + 1]
        out[sel] = a * (1 - fx) * (1 - fy) + b * fx * (1 - fy) + c * (1 - fx) * fy + e * fx * fy
    return out.reshape(shape + (3,))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", default="MountainsDynamicSoaring")
    ap.add_argument("--w", type=int, default=512)
    ap.add_argument("--h", type=int, default=256)
    ap.add_argument("--el-top", type=float, default=math.pi / 2)
    ap.add_argument("--el-bottom", type=float, default=-math.pi / 2)
    ap.add_argument("--out", default=os.path.join(ROOT, "src", "data", "ds_panorama.h"))
    ap.add_argument("--ns", default="pica_ds_photo")
    ap.add_argument("--preview", default="")
    args = ap.parse_args()

    faces = load_faces(args.name)
    W, H = args.w, args.h
    el = args.el_top + (args.el_bottom - args.el_top) * (np.arange(H) + 0.5) / H
    az = -math.pi + (np.arange(W) + 0.5) * 2.0 * math.pi / W
    AZ, EL = np.meshgrid(az, el)
    dirs = np.stack([np.cos(EL) * np.cos(AZ), np.cos(EL) * np.sin(AZ), np.sin(EL)], axis=-1)
    img = sample_direction(faces, dirs)

    # 256 adaptive colours, no dithering: the strip is displayed at two to four
    # screen pixels per texel, where dither noise would read as grain.
    img8 = np.clip(img, 0, 255).astype(np.uint8)
    pil = Image.fromarray(img8, "RGB")
    pal_img = pil.convert("P", palette=Image.ADAPTIVE, colors=256)
    idx = np.asarray(pal_img, dtype=np.uint8)
    pal = np.array(pal_img.getpalette()[:768], dtype=np.uint8).reshape(256, 3)
    pal16 = ((pal[:, 0].astype(np.uint16) >> 3) << 11) | \
            ((pal[:, 1].astype(np.uint16) >> 2) << 5) | \
            (pal[:, 2].astype(np.uint16) >> 3)

    if args.preview:
        r = (pal16 >> 11) & 31
        g = (pal16 >> 5) & 63
        b = pal16 & 31
        rgb = np.stack([r * 255 // 31, g * 255 // 63, b * 255 // 31], axis=1).astype(np.uint8)
        Image.fromarray(rgb[idx], "RGB").save(args.preview)
        print("preview", args.preview)

    guard = "PICASIM_" + os.path.splitext(os.path.basename(args.out))[0].upper() + "_H"
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "w", encoding="ascii") as f:
        f.write("// Generated by tools/bake_cubemap.py from PicaSim's %s cubemap\n" % args.name)
        f.write("// (SystemData/Panoramas/%s/1/*.jpg). Do not edit.\n" % args.name)
        f.write("#ifndef %s\n#define %s\n\n#include <stdint.h>\n\n" % (guard, guard))
        f.write("namespace %s {\n" % args.ns)
        f.write("static const int kPanW = %d;  // azimuth bins over a full turn\n" % W)
        f.write("static const int kPanH = %d;  // elevation rows, zenith to nadir\n" % H)
        f.write("static constexpr float kElTop = %.6ff;\n" % args.el_top)
        f.write("static constexpr float kElBottom = %.6ff;\n" % args.el_bottom)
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
