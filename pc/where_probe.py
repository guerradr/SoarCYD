from PIL import Image
def to565(px):
    r,g,b = px
    return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)
RING = ((222>>3)<<11)|((234>>2)<<5)|(246>>3)
SUNCORE = ((255>>3)<<11)|((244>>2)<<5)|(190>>3)
for name in ["pc/device_v019.png","pc/device_v019_alpine.png"]:
    img = Image.open(name).convert("RGB")
    ring=[]; core=[]
    for y in range(img.height):
        for x in range(img.width):
            v=to565(img.getpixel((x,y)))
            if v==RING: ring.append((x,y))
            elif v==SUNCORE: core.append((x,y))
    print(name, "ring", len(ring), "core", len(core))
    if ring:
        xs=[p[0] for p in ring]; ys=[p[1] for p in ring]
        print("   ring bbox x %d..%d y %d..%d" % (min(xs),max(xs),min(ys),max(ys)))
    if core:
        xs=[p[0] for p in core]; ys=[p[1] for p in core]
        print("   core bbox x %d..%d y %d..%d" % (min(xs),max(xs),min(ys),max(ys)))
