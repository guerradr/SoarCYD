from PIL import Image
def c565(r,g,b): return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)
CORE=c565(255,244,190); MID=c565(210,190,120); HALO=c565(96,130,190)
img = Image.open("pc/shot_sun.png").convert("RGB")
core=c565(255,244,190)
xs=[];ys=[]
for y in range(img.height):
    for x in range(img.width):
        if c565(*img.getpixel((x,y)))==core: xs.append(x); ys.append(y)
cx,cy = int(sum(xs)/len(xs)), int(sum(ys)/len(ys))
# longest vertical run of non-sun pixels fully inside the disc (r=4)
worst = 0
for dx in range(-4,5):
    run = 0
    for dy in range(-4,5):
        x,y = cx+dx, cy+dy
        if dx*dx+dy*dy > 16: continue
        v = c565(*img.getpixel((x,y)))
        if v in (CORE,MID,HALO): run = 0
        else: run += 1; worst = max(worst, run)
print("sun centre", cx, cy, "- longest vertical run of non-sun pixels inside r=4:", worst)
print("non-core pixels inside r=4:", sum(1 for dyy in range(-4,5) for dxx in range(-4,5)
      if dxx*dxx+dyy*dyy<=16 and c565(*img.getpixel((cx+dxx,cy+dyy)))!=CORE))
