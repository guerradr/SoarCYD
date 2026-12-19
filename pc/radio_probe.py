from PIL import Image
img = Image.open("pc/shot_radio.png").convert("RGB")
# The page's panel background is RGB565(10,14,20) -> (8,8,8); the sheet must be up.
panel = 0
for y in range(6, 234):
    for x in range(6, 314):
        r,g,b = img.getpixel((x,y))
        if r < 22 and g < 22 and b < 26: panel += 1
print("page background pixels:", panel, "of", 308*228)
