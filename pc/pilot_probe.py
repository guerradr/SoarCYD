from PIL import Image
img = Image.open("pc/device_v020_pilot.png").convert("RGB")
W,H = img.size
# Horizon: the row where the left-third average changes fastest from blue to green/haze.
def rowmean(y):
    acc=[0,0,0]
    for x in range(0, W//3):
        r,g,b = img.getpixel((x,y))
        acc[0]+=r; acc[1]+=g; acc[2]+=b
    n=W//3
    return (acc[0]//n, acc[1]//n, acc[2]//n)
means=[(y,rowmean(y)) for y in range(H)]
# "skyish" = blue >= green; count rows that are sky at the left third
sky=[y for y,m in means if m[2] > m[1]]
print("rows that look like sky at the left edge:", len(sky), "of", H)
if sky:
    print("sky rows span %d..%d" % (min(sky), max(sky)))
# glider: bright near-white pixels
white=0
for y in range(H):
    for x in range(W):
        r,g,b = img.getpixel((x,y))
        if r>200 and g>200 and b>200: white+=1
print("bright pixels (glider):", white)
print("row 0 mean %s, row %d mean %s, row %d mean %s" % (means[0][1], H//2, means[H//2][1], H-1, means[H-1][1]))
