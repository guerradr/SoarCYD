import math, sys
sys.path.insert(0, "tools")
import numpy as np
from bake_cubemap import FACES, load_faces

faces = load_faces("MountainsDynamicSoaring")

def sample(dirs, rot_up=0, rot_down=0):
    # rot: 0..7 = quarter turns, +4 means mirrored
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
        right = -right  # measured: u is flipped
        rot = rot_up if face == "up" else rot_down if face == "down" else 0
        mirror = rot >= 4
        if mirror: right = -right
        for _ in range(rot % 4):
            right, down = down, -right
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

# Around the ring where the up face meets the side faces, the two must agree.
def ring_score(rot_up, rot_down):
    total = 0.0; n = 0
    for k in range(72):
        az = -math.pi + k * 2 * math.pi / 72
        for el, rot_side in ((math.radians(44), 0), (math.radians(-44), 0)):
            d1 = np.array([[math.cos(el)*math.cos(az), math.cos(el)*math.sin(az), math.sin(el)]])
            el2 = math.radians(46) if el > 0 else math.radians(-46)
            d2 = np.array([[math.cos(el2)*math.cos(az), math.cos(el2)*math.sin(az), math.sin(el2)]])
            s = sample(d1, 0, 0)[0]
            # Score only the cap face sample against the side sample.
            cap = sample(d2, rot_up, rot_down)[0]
            total += np.abs(s - cap).mean(); n += 1
    return total / n

best = None
for ru in range(8):
    for rd in range(8):
        sc = ring_score(ru, rd)
        if best is None or sc < best[0]: best = (sc, ru, rd)
print("best up %d down %d score %.1f" % (best[1], best[2], best[0]))
for ru in range(8):
    print("up %d: %.1f" % (ru, ring_score(ru, best[2])))
for rd in range(8):
    print("down %d: %.1f" % (rd, ring_score(best[1], rd)))
