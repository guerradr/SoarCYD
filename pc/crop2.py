from PIL import Image
im = Image.open("pc/field7.png").convert("RGB")
im.crop((0, 30, 320, 90)).resize((1280, 240), Image.NEAREST).save("pc/field7_horizon.png")
for y in range(40, 72, 3):
    row = [im.getpixel((x, y)) for x in range(0, 320, 20)]
    print(y, row)
