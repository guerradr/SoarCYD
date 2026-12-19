from PIL import Image
im = Image.open("pc/field5.png").convert("RGB")
crop = im.crop((0, 45, 320, 115)).resize((960, 210), Image.NEAREST)
crop.save("pc/field5_horizon.png")
for y in range(60, 92, 2):
    print(y, [im.getpixel((x, y)) for x in (20, 90, 160, 230, 300)])
