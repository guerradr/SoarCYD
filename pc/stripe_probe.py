from PIL import Image
img = Image.open("pc/device_v024_nopip.png").convert("RGB")
black = 0
for y in range(0, 70):
    for x in range(200, 320):
        r,g,b = img.getpixel((x,y))
        if r < 25 and g < 25 and b < 25: black += 1
print("near-black pixels in the top-right 120x70 region:", black)
