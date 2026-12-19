from PIL import Image
im = Image.open("pc/fieldF.png").convert("RGB")
prev=None
for y in range(0, 90):
    c = im.getpixel((250, y))
    if c != prev:
        print(y, c); prev = c
