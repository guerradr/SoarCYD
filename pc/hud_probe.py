from PIL import Image
img = Image.open("pc/device_v021.png").convert("RGB")
# Timer line: black box (0,40)-(120,49) with white glyphs.
white = 0
for y in range(40, 49):
    for x in range(0, 120):
        r,g,b = img.getpixel((x,y))
        if r>200 and g>200 and b>200: white += 1
print("white pixels in the timer line:", white)
# Vario/CORE row at y 30..39
core = 0
for y in range(30, 39):
    for x in range(66, 96):
        r,g,b = img.getpixel((x,y))
        if g>200 and r<80 and b<80: core += 1
print("green CORE pixels:", core)
