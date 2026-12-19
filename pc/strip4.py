from PIL import Image
for name in ("pc/field_v32.png", "pc/fieldE.png"):
    im = Image.open(name).convert("RGB")
    print(name)
    prev = None
    for y in range(0, 90):
        c = im.getpixel((250, y))
        if c != prev:
            print("  ", y, c)
            prev = c
