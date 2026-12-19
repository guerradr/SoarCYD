from PIL import Image
img = Image.open("pc/shot_sun.png").convert("RGB")
print("row 18:", [img.getpixel((x,18)) for x in range(205,216)])
print("row 19:", [img.getpixel((x,19)) for x in range(205,216)])
print("row 20:", [img.getpixel((x,20)) for x in range(205,216)])
