# Numeric check that the attitude window is on the panel and TRANSPARENT:
#   - the border frame is drawn
#   - no magenta key colour leaked (the blit's transparency key)
#   - the interior is not a flat opaque box: it holds scene content, so it has
#     many distinct colours and is not dominated by one dark fill
# Orientation correctness is proven on the PC (pc/pip_test.cpp).
# Usage: python tools/pip_verify.py pc/device_v025.png
import sys

from PIL import Image

path = sys.argv[1] if len(sys.argv) > 1 else "pc/device_v025.png"
img = Image.open(path).convert("RGB")
W, H = 320, 240
PW, PH = 80, 48
PX, PY = W - PW - 4, 12
BORDER = (205, 215, 225)
# The old opaque background, and the transparency key, after RGB565 expansion.
OLD_BG = (8, 8, 8)
KEY = (255, 0, 248)


def close(px, want, tol=6):
    return all(abs(px[i] - want[i]) <= tol for i in range(3))


ok = True
cols, rows = img.width // W, img.height // H
for k in range(cols * rows):
    fx, fy = (k % cols) * W, (k // cols) * H
    tile = img.crop((fx, fy, fx + W, fy + H))

    border = 0
    for x in range(max(PX - 1, 0), min(PX + PW + 2, W)):
        for y in (PY - 1, PY + PH):
            if close(tile.getpixel((x, y)), BORDER):
                border += 1
    for y in range(max(PY - 1, 0), min(PY + PH + 2, H)):
        for x in (PX - 1, PX + PW):
            if close(tile.getpixel((x, y)), BORDER):
                border += 1

    interior = [tile.getpixel((x, y)) for y in range(PY, PY + PH) for x in range(PX, PX + PW)]
    distinct = len(set(interior))
    old_bg = sum(1 for px in interior if close(px, OLD_BG, 3))
    key = sum(1 for px in interior if close(px, KEY, 10))

    print("frame %d: border %d, distinct colours %d, old-opaque-bg %d, key leak %d" %
          (k, border, distinct, old_bg, key))
    if border < 100:
        print("  FAIL: window border not drawn")
        ok = False
    if key > 0:
        print("  FAIL: %d transparency-key pixels reached the panel" % key)
        ok = False
    # A transparent window shows the scene, so it is not a flat fill.
    if distinct < 12:
        print("  FAIL: interior looks like a flat fill (%d colours)" % distinct)
        ok = False
    if old_bg > 0.5 * len(interior):
        print("  FAIL: interior is still the old opaque background")
        ok = False

print("OK: attitude window present and transparent" if ok else "FAIL: attitude window check failed")
raise SystemExit(0 if ok else 1)
