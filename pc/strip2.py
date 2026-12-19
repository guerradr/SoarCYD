from PIL import Image
im = Image.open("pc/fieldC.png").convert("RGB")
prev = None
for y in range(0, 120):
    c = im.getpixel((240, y))
    if c != prev:
        print(y, c)
        prev = c
