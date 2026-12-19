import numpy as np
raw = np.fromfile(r"vendor/picasim/data/SystemData/Panoramas/Mountains/heightmap.raw", dtype="<u2").reshape(513,513)
h = -25.0 + raw/65535.0*(141.75+25.0)
print("min %.1f max %.1f  camera at (920,2100) z 122.7" % (h.min(), h.max()))
# coarse map: y index = i (north?), x = j
for i in range(0, 513, 24):
    row = ""
    for j in range(0, 513, 12):
        v = h[i, j]
        row += " " if v < 35 else ("." if v < 55 else ("+" if v < 80 else ("*" if v < 110 else "#")))
    print("%3d %s" % (i*5, row))
# camera cell
cx, cy = 920/5, 2100/5
print("camera cell", int(cy), int(cx), "height there", h[int(cy), int(cx)])
# highest point and its bearing/distance from camera
k = np.unravel_index(np.argmax(h), h.shape)
dy = k[0]*5 - 2100; dx = k[1]*5 - 920
import math
print("summit at", k[1]*5, k[0]*5, "dist %.0f bearing %.1f deg height %.1f" % (math.hypot(dx,dy), math.degrees(math.atan2(dy,dx)), h[k]))
