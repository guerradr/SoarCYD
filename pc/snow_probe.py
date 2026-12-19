from PIL import Image
img = Image.open("pc/device_v019_alpine.png").convert("RGB")
snow = 0; bright = 0
for px in img.getdata():
    r,g,b = px
    if r >= 200 and g >= 210 and b >= 215:
        snow += 1
print("alpine near-white (snow) pixels:", snow, "of", img.width*img.height)
