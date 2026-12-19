from PIL import Image
img = Image.open("pc/shot_menu_pip.png").convert("RGB")
ch = " .:-=+*#%@"
for j in range(9, 24):
    y0, y1 = j*240//24, (j+1)*240//24
    line = ""
    for i in range(40):
        x0, x1 = i*320//40, (i+1)*320//40
        tot = 0; n = 0
        for y in range(y0,y1):
            for x in range(x0,x1):
                r,g,b = img.getpixel((x,y))
                tot += (r+g+b)//3; n += 1
        line += ch[min(9, (tot//max(n,1))*10//256)]
    print("%3d %s" % (y0, line))
