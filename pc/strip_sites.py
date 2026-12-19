from PIL import Image
for name in ("pc/meadow_now.png", "pc/alpine_now.png"):
    im = Image.open(name).convert("RGB")
    print(name)
    prev = None
    for y in range(0, 240):
        c = im.getpixel((160, y))
        if prev is None or max(abs(c[i] - prev[i]) for i in range(3)) > 6:
            print("  y %3d  %s" % (y, c))
            prev = c
