from PIL import Image
im = Image.open("pc/alpine_now.png").convert("RGB")
for y in (60, 90, 120, 150, 180, 210, 235):
    print(y, [im.getpixel((x, y)) for x in (20, 80, 160, 240, 300)])
print("--- meadow ---")
im = Image.open("pc/meadow_now.png").convert("RGB")
for y in (60, 90, 120, 150, 180, 210, 235):
    print(y, [im.getpixel((x, y)) for x in (20, 80, 160, 240, 300)])
