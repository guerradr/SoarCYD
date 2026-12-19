from PIL import Image
def to565(px):
    r,g,b = px
    return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)
RING = ((222>>3)<<11)|((234>>2)<<5)|(246>>3)
img = Image.open("pc/device_spi80.png").convert("RGB")
ring=[]
for y in range(img.height):
    for x in range(img.width):
        if to565(img.getpixel((x,y)))==RING: ring.append((x,y))
print("ring px:", len(ring))
if ring:
    xs=[p[0] for p in ring]; ys=[p[1] for p in ring]
    print("bbox x %d..%d y %d..%d" % (min(xs),max(xs),min(ys),max(ys)))
