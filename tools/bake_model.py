# Bakes a simplified mesh from PicaSim's AC3D aeroplane model into a C header,
# the same way the aerofoil tables were baked.
#
#   python tools/bake_model.py <plane.ac> <out.h> [--scale 0.75] [--weld 0.04]
#
# AC3D axes: x = span (right), y = up, z = forward. PicaSim's world is
# x = forward, y = left, z = up, so: world = (ac.z, -ac.x, ac.y) after each
# object's own rot/loc and the model scale from Aeroplane.xml.
#
# Decimation is a grid weld: vertices closer than `weld` metres collapse, then
# degenerate and duplicate triangles are dropped. That keeps the silhouette and
# cuts the triangle count enough for a software rasteriser.
import sys

import math


def parse_ac(path):
    mats = []
    objs = []
    with open(path) as f:
        lines = [ln.strip() for ln in f if ln.strip()]
    i = 0
    cur = None
    while i < len(lines):
        ln = lines[i]
        if ln.startswith("MATERIAL"):
            parts = ln.split()
            rgb = (1.0, 1.0, 1.0)
            for k, tok in enumerate(parts):
                if tok == "rgb":
                    rgb = tuple(float(x) for x in parts[k + 1:k + 4])
            mats.append(rgb)
        elif ln.startswith("OBJECT poly") or ln == "OBJECT poly":
            cur = {"verts": [], "polys": [], "loc": (0, 0, 0), "rot": None, "name": ""}
            objs.append(cur)
        elif ln.startswith("name") and cur is not None:
            cur["name"] = ln.split('"')[1] if '"' in ln else ln[5:].strip()
        elif ln.startswith("loc") and cur is not None:
            cur["loc"] = tuple(float(x) for x in ln.split()[1:4])
        elif ln.startswith("rot") and cur is not None:
            cur["rot"] = [float(x) for x in ln.split()[1:10]]
        elif ln.startswith("numvert") and cur is not None:
            n = int(ln.split()[1])
            for k in range(n):
                cur["verts"].append(tuple(float(x) for x in lines[i + 1 + k].split()[:3]))
            i += n
        elif ln.startswith("numsurf") and cur is not None:
            n = int(ln.split()[1])
            i += 1
            for _ in range(n):
                mat = 0
                refs = []
                # SURF line, then mat/refs, then that many "index u v" lines
                i += 1  # SURF flags
                while i < len(lines) and not lines[i].startswith("SURF"):
                    if lines[i].startswith("mat"):
                        mat = int(lines[i].split()[1])
                        i += 1
                    elif lines[i].startswith("refs"):
                        cnt = int(lines[i].split()[1])
                        i += 1
                        for _r in range(cnt):
                            refs.append(int(lines[i].split()[0]))
                            i += 1
                    elif lines[i].startswith("kids"):
                        break
                    else:
                        i += 1
                if len(refs) >= 3:
                    cur["polys"].append((mat, refs))
                if i < len(lines) and lines[i].startswith("kids"):
                    break
            continue
        i += 1
    return mats, objs


def rot_apply(rot, v):
    # AC3D stores a row-major 3x3 as 9 numbers.
    if not rot:
        return v
    return (rot[0] * v[0] + rot[1] * v[1] + rot[2] * v[2],
            rot[3] * v[0] + rot[4] * v[1] + rot[5] * v[2],
            rot[6] * v[0] + rot[7] * v[1] + rot[8] * v[2])


def main():
    src = sys.argv[1]
    out = sys.argv[2]
    scale = 0.75
    weld = 0.04
    if "--scale" in sys.argv:
        scale = float(sys.argv[sys.argv.index("--scale") + 1])
    if "--weld" in sys.argv:
        weld = float(sys.argv[sys.argv.index("--weld") + 1])

    mats, objs = parse_ac(src)
    print("materials:", ["%.2f,%.2f,%.2f" % m for m in mats])
    tris = []   # (i0, i1, i2, material)
    verts = []
    for o in objs:
        if not o["verts"]:
            continue
        # Weld within this object on a grid, so parts never merge into each other.
        index = {}
        local = []
        for v in o["verts"]:
            w = rot_apply(o["rot"], v)
            w = (w[0] + o["loc"][0], w[1] + o["loc"][1], w[2] + o["loc"][2])
            key = (round(w[0] / weld), round(w[1] / weld), round(w[2] / weld))
            if key not in index:
                index[key] = len(local)
                local.append(w)
        # Map original verts to welded ones.
        remap = []
        for v in o["verts"]:
            w = rot_apply(o["rot"], v)
            w = (w[0] + o["loc"][0], w[1] + o["loc"][1], w[2] + o["loc"][2])
            remap.append(index[(round(w[0] / weld), round(w[1] / weld), round(w[2] / weld))])
        base = len(verts)
        verts.extend(local)
        seen = set()
        for mat, refs in o["polys"]:
            ids = []
            for r in refs:
                k = base + remap[r]
                if not ids or ids[-1] != k:
                    ids.append(k)
            if len(ids) >= 2 and ids[0] == ids[-1]:
                ids.pop()
            if len(ids) < 3:
                continue
            for k in range(1, len(ids) - 1):
                tri = (ids[0], ids[k], ids[k + 1])
                key = tuple(sorted(tri)) + (mat,)
                if key in seen:
                    continue
                seen.add(key)
                # Skip slivers: a triangle with no area adds nothing.
                a, b, c = (verts[tri[0]], verts[tri[1]], verts[tri[2]])
                u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
                v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
                n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2],
                     u[0] * v[1] - u[1] * v[0])
                if math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2) * 0.5 < 1e-5:
                    continue
                tris.append((tri[0], tri[1], tri[2], mat))
        print("  %-14s %3d verts -> %3d welded, %3d polys" %
              (o["name"], len(o["verts"]), len(local), len(o["polys"])))

    # AC -> PicaSim world, scaled. The vertical axis is then exaggerated: a real
    # wing is about a centimetre thick, so from a pilot's shallow angle it is a
    # one-pixel sliver. This keeps the planform and span true and thickens only
    # the silhouette, the same deliberate deviation as the old slab model.
    height = 2.2
    if "--height" in sys.argv:
        height = float(sys.argv[sys.argv.index("--height") + 1])
    prefix = "kModel"
    if "--prefix" in sys.argv:
        prefix = sys.argv[sys.argv.index("--prefix") + 1]
    offset = (0.0, 0.0, 0.0)
    if "--offset" in sys.argv:
        i = sys.argv.index("--offset")
        offset = tuple(float(x) for x in sys.argv[i + 1:i + 4])
    world = [(v[2] * scale + offset[0], -v[0] * scale + offset[1],
              v[1] * scale * height + offset[2]) for v in verts]

    # Orientation check: the fin is the tall part of the airframe, and the tail
    # has to be behind the centre of mass (x is forward), so the tallest
    # vertices must sit at negative x. If they do not, the model is drawn flying
    # backwards - which is exactly what the ASW15 did until this was added.
    zs = sorted(v[2] for v in world)
    zcut = zs[int(len(zs) * 0.85)] if zs else 0.0
    tall = [v for v in world if v[2] >= zcut]
    fin_x = sum(v[0] for v in tall) / max(1, len(tall))
    flipx = "--flipx" in sys.argv
    print("fin centroid x %.3f m (negative is correct: x is forward)%s" %
          (fin_x, ", flipping" if flipx else ""))
    if flipx:
        world = [(-v[0], v[1], v[2]) for v in world]
    xs = [v[0] for v in world]
    ys = [v[1] for v in world]
    zs = [v[2] for v in world]
    print("mesh: %d verts, %d tris" % (len(world), len(tris)))
    print("bbox  x %.3f..%.3f (len %.3f)  y %.3f..%.3f (span %.3f)  z %.3f..%.3f (h %.3f)" %
          (min(xs), max(xs), max(xs) - min(xs), min(ys), max(ys), max(ys) - min(ys),
           min(zs), max(zs), max(zs) - min(zs)))

    # Bake: mm positions, per-triangle packed colour from the material.
    def c565(rgb):
        r = max(0, min(255, int(rgb[0] * 255)))
        g = max(0, min(255, int(rgb[1] * 255)))
        b = max(0, min(255, int(rgb[2] * 255)))
        return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)

    # Which side of the airframe each triangle is on: the winding and normals of
    # the AC3D mesh are not consistent enough to shade by normal, so bake it.
    zmid = sum(v[2] for v in world) / len(world)
    ups = []
    for t in tris:
        zc = (world[t[0]][2] + world[t[1]][2] + world[t[2]][2]) / 3.0
        ups.append(1 if zc >= zmid else 0)

    with open(out, "w") as f:
        f.write("// Baked from %s - a simplified PicaSim aeroplane mesh.\n" % src)
        f.write("// Generated by tools/bake_model.py; do not edit.\n")
        guard = "PICASIM_" + prefix.upper() + "_DATA_H"
        f.write("#ifndef " + guard + "\n#define " + guard + "\n\n")
        f.write("#include <stdint.h>\n\n")
        f.write("// Positions in millimetres, body frame (x forward, y left, z up).\n")
        f.write("static const int16_t %sVerts[][3] = {\n" % prefix)
        for v in world:
            f.write("  {%d, %d, %d},\n" % (round(v[0] * 1000), round(v[1] * 1000),
                                            round(v[2] * 1000)))
        f.write("};\n\n")
        f.write("// Each triangle: three vertex indices, its material colour, and 1 if it\n")
        f.write("// faces up (baked from geometry, since the mesh winding is inconsistent).\n")
        f.write("static const uint16_t %sTris[][5] = {\n" % prefix)
        for i, t in enumerate(tris):
            f.write("  {%d, %d, %d, 0x%04X, %d},\n" % (t[0], t[1], t[2],
                    c565(mats[t[3]]) if t[3] < len(mats) else 0xFFFF, ups[i]))
        f.write("};\n\n")
        f.write("static const int %sVertCount = %d;\n" % (prefix, len(world)))
        f.write("static const int %sTriCount = %d;\n\n" % (prefix, len(tris)))
        f.write("#endif\n")
    print("wrote", out)


main()
