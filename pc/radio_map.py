from PIL import Image
ch = " .:-=+*#%@"
img = Image.open("pc/shot_radio.png").convert("RGB")
W,H = img.size
for j in range(30):
    line = ""
    for i in range(50):
        x0,x1 = i*W//50, (i+1)*W//50
        y0,y1 = j*H//30, (j+1)*H//30
        tot = 0; n = 0
        for y in range(y0,y1):
            for x in range(x0,x1):
                r,g,b = img.getpixel((x,y))
                tot += (r+g+b)//3; n += 1
        line += ch[min(9, (tot//max(n,1))*10//256)]
    print("%3d %s" % (j*H//30, line))
