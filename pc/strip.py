from PIL import Image
im = Image.open("pc/fieldA.png").convert("RGB")
for y in range(8, 60, 2):
    print(y, im.getpixel((250, y)), im.getpixel((40, y)))
