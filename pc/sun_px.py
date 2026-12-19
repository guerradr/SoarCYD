from PIL import Image
img = Image.open("pc/shot_sun.png").convert("RGB")
print("row13 x210..218:", [img.getpixel((x,13)) for x in range(210,219)])
print("row19 x210..218:", [img.getpixel((x,19)) for x in range(210,219)])
print("row14 x210..218:", [img.getpixel((x,14)) for x in range(210,219)])
