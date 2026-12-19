from PIL import Image
def c565(r,g,b): return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)
SUN = {c565(96,130,190), c565(210,190,120), c565(255,244,190)}
img = Image.open("pc/shot_sun.png").convert("RGB")
W,H = img.size
core = c565(255,244,190)
xs=[]; ys=[]
for y in range(H):
    for x in range(W):
        r,g,b = img.getpixel((x,y))
        if c565(r,g,b) == core: xs.append(x); ys.append(y)
if not xs:
    print("no sun core found"); raise SystemExit(1)
cx, cy = sum(xs)/len(xs), sum(ys)/len(ys)
inside = 0; holes = 0
for dy in range(-15,16):
    for dx in range(-15,16):
        if dx*dx+dy*dy > 225: continue
        x, y = int(cx)+dx, int(cy)+dy
        if x<0 or y<0 or x>=W or y>=H: continue
        r,g,b = img.getpixel((x,y))
        inside += 1
        if c565(r,g,b) not in SUN: holes += 1
print("sun centre (%.1f, %.1f): %d px inside r=15, %d not a sun colour" % (cx, cy, inside, holes))
