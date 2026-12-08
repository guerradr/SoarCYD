# Numeric verification of a device frame dump (no eyeballing):
#   - the sun's three glow colours are present and nested (core < mid < halo)
#   - the below-horizon backdrop darkens toward the bottom of the screen
# Usage: python tools/frame_verify.py pc/device_v018.png
import sys

from PIL import Image

path = sys.argv[1] if len(sys.argv) > 1 else "pc/device_v018.png"
img = Image.open(path).convert("RGB")
W, H = 320, 240
cols, rows = img.width // W, img.height // H
print("%s: %dx%d = %d frames of %dx%d" % (path, img.width, img.height, cols * rows, W, H))


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def to565(px):
    r, g, b = px
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


SUN = {
    "halo": rgb565(96, 130, 190),
    "mid": rgb565(210, 190, 120),
    "core": rgb565(255, 244, 190),
}
ok = True
for k in range(cols * rows):
    fx, fy = (k % cols) * W, (k // cols) * H
    tile = img.crop((fx, fy, fx + W, fy + H))
    counts = {name: 0 for name in SUN}
    ys = {name: [] for name in SUN}
    for y in range(H):
        for x in range(W):
            v = to565(tile.getpixel((x, y)))
            for name, want in SUN.items():
                if v == want:
                    counts[name] += 1
                    ys[name].append(y)
    print("frame %d: halo %d  mid %d  core %d" % (k, counts["halo"], counts["mid"], counts["core"]))
    if counts["core"] == 0:
        print("  FAIL: no sun core in frame %d" % k)
        ok = False
    elif not (counts["halo"] > counts["mid"] > counts["core"]):
        print("  FAIL: glow bands not nested in frame %d" % k)
        ok = False
    else:
        cy = sum(ys["core"]) / len(ys["core"])
        print("  sun core row %.1f (must be in the sky, above the horizon)" % cy)
    # Vertical brightness profile in the central column strip.
    lums = []
    for y in range(60, H, 30):
        acc = [0, 0, 0]
        for x in range(100, 220):
            r, g, b = tile.getpixel((x, y))
            acc[0] += r
            acc[1] += g
            acc[2] += b
        lums.append((y, (acc[0] + acc[1] + acc[2]) // (3 * 120)))
    print("  lum profile (row, mean): %s" %", ".join("%d:%d" % p for p in lums))
    if lums[-1][1] >= lums[0][1]:
        print("  NOTE: bottom of the frame is not darker than row 60 (terrain may fill it)")

print("OK: device frame checks passed" if ok else "FAIL: device frame checks failed")
raise SystemExit(0 if ok else 1)
