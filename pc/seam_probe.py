import math, os, sys
sys.path.insert(0, "tools")
import numpy as np
from PIL import Image
from bake_cubemap import FACES, load_faces

faces = load_faces("MountainsDynamicSoaring")

def sample(dirs, flipu, flipv):
    d = dirs.reshape(-1, 3)
    out = np.zeros((d.shape[0], 3))
    keys = list(FACES)
    normals = np.array([FACES[k][0] for k in keys], dtype=np.float64)
    which = np.argmax(d @ normals.T, axis=1)
    for fi, face in enumerate(keys):
        sel = which == fi
        if not np.any(sel): continue
        dd = d[sel]
        n, right, down = (np.array(FACES[face], dtype=np.float64))
        if flipu: right = -right
        if flipv: down = -down
        den = dd @ n
        u = dd @ right / den
        v = dd @ down / den
        img = faces[face]; H, W = img.shape[:2]
        px = np.clip((u + 1) * 0.5 * (W - 1), 0, W - 1.001)
        py = np.clip((v + 1) * 0.5 * (H - 1), 0, H - 1.001)
        x0 = px.astype(int); y0 = py.astype(int)
        fx = (px - x0)[:, None]; fy = (py - y0)[:, None]
        a = img[y0, x0]; b = img[y0, x0+1]; c = img[y0+1, x0]; e = img[y0+1, x0+1]
        out[sel] = a*(1-fx)*(1-fy) + b*fx*(1-fy) + c*(1-fx)*fy + e*fx*fy
    return out.reshape(dirs.shape[:-1] + (3,))

# Seam score: sample pairs of directions 0.5 degrees either side of each
# boundary, at several elevations, and sum the colour difference.
EPS = math.radians(0.5)
def seam_score(flipu, flipv):
    total = 0.0
    for k in range(4):
        az = -math.pi + k * math.pi / 2  # boundaries at -180,-90,0,90 (face edges at 45)
        az = az + math.pi / 4
        for el in (-0.2, -0.05, 0.0, 0.05, 0.2):
            d1 = np.array([[math.cos(el)*math.cos(az-EPS), math.cos(el)*math.sin(az-EPS), math.sin(el)]])
            d2 = np.array([[math.cos(el)*math.cos(az+EPS), math.cos(el)*math.sin(az+EPS), math.sin(el)]])
            c1 = sample(d1, flipu, flipv)[0]; c2 = sample(d2, flipu, flipv)[0]
            total += np.abs(c1 - c2).mean()
    return total / 20

for fu in (False, True):
    for fv in (False, True):
        print("flipu %d flipv %d: seam score %.1f" % (fu, fv, seam_score(fu, fv)))
