import numpy as np
d = np.fromfile(r"vendor/picasim/data/SystemData/Panoramas/Mountains/heightmap.raw", dtype="<u2")
print(d.size, 513*513, d.min(), d.max())
h = -25.0 + d/65535.0*(141.75+25.0)
print(h.reshape(513,513)[::128, ::128])
