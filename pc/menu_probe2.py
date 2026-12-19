from PIL import Image
img = Image.open("pc/shot_menu.png").convert("RGB")
# The panel background is RGB565(10,14,20) -> (8,8,8) expanded; count it to prove the panel is up.
panel = 0
for y in range(12, 234):
    for x in range(46, 274):
        r,g,b = img.getpixel((x,y))
        if r < 20 and g < 20 and b < 24: panel += 1
print("panel-background pixels:", panel, "of", 188*222)
