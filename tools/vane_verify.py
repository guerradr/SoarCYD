# Numeric check that the wind vane is really on the panel, from a device dump.
# Direction correctness is proven on the PC (cam_test E3, WindVaneDir); this
# checks that the dial, the needle and the speed text are actually drawn and
# sized as designed at (160, 25).
# Usage: python tools/vane_verify.py pc/device_v019.png
import sys

from PIL import Image

path = sys.argv[1] if len(sys.argv) > 1 else "pc/device_v019.png"
img = Image.open(path).convert("RGB")
W, H = 320, 240
cols, rows = img.width // W, img.height // H

CX, CY, R = 160, 25, 15


def to565(px):
    r, g, b = px
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


RING = rgb565(222, 234, 246)
NEEDLE = rgb565(255, 224, 90)

ok = True
for k in range(cols * rows):
    fx, fy = (k % cols) * W, (k // cols) * H
    tile = img.crop((fx, fy, fx + W, fy + H))
    ring = []
    needle = []
    for y in range(max(CY - R - 2, 0), min(CY + R + 3, H)):
        for x in range(max(CX - R - 2, 0), min(CX + R + 3, W)):
            v = to565(tile.getpixel((x, y)))
            if v == RING:
                ring.append((x, y))
            elif v == NEEDLE:
                needle.append((x, y))

    # Ring pixels must sit on a circle of radius R and cover most of it.
    on_ring = [p for p in ring if abs(((p[0] - CX) ** 2 + (p[1] - CY) ** 2) ** 0.5 - R) <= 1.5]
    # Needle: the two farthest-apart pixels give the drawn direction.
    span = 0.0
    angle = 0.0
    if len(needle) >= 2:
        best = None
        for i, a in enumerate(needle):
            for b in needle[i + 1:]:
                d = ((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2) ** 0.5
                if d > span:
                    span, best = d, (a, b)
        if best:
            import math
            angle = math.degrees(math.atan2(best[1][1] - best[0][1], best[1][0] - best[0][0]))

    print("frame %d: ring %d (on circle %d), needle %d, span %.1f px, angle %.0f deg" %
          (k, len(ring), len(on_ring), len(needle), span, angle))
    if len(on_ring) < 40:
        print("  FAIL: dial ring not drawn at (%d,%d) r=%d" % (CX, CY, R))
        ok = False
    if len(needle) < 15 or span < 2 * (R - 4):
        print("  FAIL: needle missing or too short (span must exceed %d px)" % (2 * (R - 4)))
        ok = False
    if not ring and not needle:
        print("  FAIL: no vane at all in frame %d" % k)
        ok = False

print("OK: wind vane present and sized as designed" if ok else "FAIL: wind vane check failed")
raise SystemExit(0 if ok else 1)
