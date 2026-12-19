from PIL import Image
im = Image.open("pc/mtn4.png").convert("RGB")
for y in range(0, 240, 20):
    print(y, im.getpixel((30, y)), im.getpixel((160, y)), im.getpixel((300, y)))
