# Numeric check that the attitude window is really on the panel, from a device
# dump: the flat background and the border must be present in the window's
# rectangle. Orientation correctness is proven on the PC (pc/pip_test.cpp).
# Usage: python tools/pip_verify.py pc/device_v020.png
import sys

from PIL import Image

path = sys.argv[1] if len(sys.argv) > 1 else "pc/device_v020.png"
img = Image.open(path).convert("RGB")
W, H = 320, 240
PW, PH = 80, 48
PX, PY = W - PW - 4, 12
BORDER = (205, 215, 225)
BG = (14, 18, 26)


def expand565(r, g, b):
    """What the dump tool writes for RGB565(r,g,b): 5/6/5 bits scaled to 0-255."""
    c = (((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3))
    return (((c >> 11) & 0x1F) * 255 // 31, ((c >> 5) & 0x3F) * 255 // 63, (c & 0x1F) * 255 // 31)


BG = expand565(*BG)
BORDER = expand565(*BORDER)


def close(px, want, tol=8):
    return all(abs(px[i] - want[i]) <= tol for i in range(3))


ok = True
cols, rows = img.width // W, img.height // H
for k in range(cols * rows):
    fx, fy = (k % cols) * W, (k // cols) * H
    tile = img.crop((fx, fy, fx + W, fy + H))

    border = 0
    for x in range(max(PX - 1, 0), min(PX + PW + 1, W)):
        for y in (PY - 1, PY + PH):
            if close(tile.getpixel((x, y)), BORDER):
                border += 1
    for y in range(max(PY - 1, 0), min(PY + PH + 1, H)):
        for x in (PX - 1, PX + PW):
            if close(tile.getpixel((x, y)), BORDER):
                border += 1

    flat = 0
    model = 0
    for y in range(PY, PY + PH):
        for x in range(PX, PX + PW):
            px = tile.getpixel((x, y))
            if close(px, BG, 4):
                flat += 1
            elif not close(px, BORDER):
                model += 1

    print("frame %d: border pixels %d, flat background %d, model %d" % (k, border, flat, model))
    if border < 100:
        print("  FAIL: window border not drawn")
        ok = False
    if flat < 2000:
        print("  FAIL: window background is not flat (found %d flat pixels)" % flat)
        ok = False

print("OK: attitude window present and flat" if ok else "FAIL: attitude window check failed")
raise SystemExit(0 if ok else 1)
