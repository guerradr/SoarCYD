from PIL import Image
def c565(r,g,b): return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)
CORE=c565(255,244,190); MID=c565(210,190,120); HALO=c565(96,130,190)
img = Image.open("pc/shot_sun.png").convert("RGB")
for y in range(2, 40):
    line = ""
    for x in range(185, 245):
        v = c565(*img.getpixel((x,y)))
        line += "." if v==HALO else ("o" if v==MID else ("@" if v==CORE else " "))
    print("%3d %s" % (y, line))
