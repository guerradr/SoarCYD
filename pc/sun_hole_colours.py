from PIL import Image
from collections import Counter
def c565(r,g,b): return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)
SUN = {c565(96,130,190), c565(210,190,120), c565(255,244,190)}
img = Image.open("pc/shot_sun.png").convert("RGB")
core = c565(255,244,190)
xs=[]; ys=[]
for y in range(img.height):
    for x in range(img.width):
        r,g,b = img.getpixel((x,y))
        if c565(r,g,b) == core: xs.append(x); ys.append(y)
cx, cy = int(sum(xs)/len(xs)), int(sum(ys)/len(ys))
others = Counter()
for dy in range(-15,16):
    for dx in range(-15,16):
        if dx*dx+dy*dy > 225: continue
        x, y = cx+dx, cy+dy
        if x<0 or y<0 or x>=img.width or y>=img.height: continue
        px = img.getpixel((x,y))
        if c565(*px) not in SUN: others[px] += 1
print("centre", cx, cy, "- non-sun colours inside the disc:", others.most_common(5))
