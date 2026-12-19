from PIL import Image
def c565(r,g,b): return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)
SUN = {c565(255,244,190), c565(210,190,120), c565(96,130,190)}
img = Image.open("pc/shot_fixed.png").convert("RGB")
core = c565(255,244,190)
xs=[]; ys=[]
for y in range(img.height):
    for x in range(img.width):
        if c565(*img.getpixel((x,y)))==core: xs.append(x); ys.append(y)
cx,cy = int(sum(xs)/len(xs)), int(sum(ys)/len(ys))
worst_v = 0; worst_x = cx
for dx in range(-16,17):
    run = 0
    for dy in range(-16,17):
        x,y = cx+dx, cy+dy
        if dx*dx+dy*dy > 256: continue
        v = c565(*img.getpixel((x,y)))
        if v in SUN: run = 0
        else:
            run += 1
            if run > worst_v: worst_v = run; worst_x = x
print("disc centre", cx, cy, "- longest vertical non-sun run inside the disc:", worst_v, "at x", worst_x)
