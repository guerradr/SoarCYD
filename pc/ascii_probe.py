from PIL import Image
img = Image.open("pc/device_v019_alpine.png").convert("RGB")
W,H = img.size
cols, rows = 64, 30
chars = " .:-=+*#%@"
for j in range(rows):
    line = ""
    for i in range(cols):
        x0,x1 = i*W//cols, (i+1)*W//cols
        y0,y1 = j*H//rows, (j+1)*H//rows
        tot=0; n=0
        for y in range(y0,y1):
            for x in range(x0,x1):
                r,g,b = img.getpixel((x,y))
                tot += (r+g+b)//3; n+=1
        lum = tot//max(n,1)
        line += chars[min(len(chars)-1, lum*len(chars)//256)]
    print("%3d %s" % (j*H//rows, line))
print("unique colours:", len(set(img.getdata())))
