from PIL import Image
im = Image.open("pc/fieldE.png").convert("RGB")
im.crop((0, 0, 320, 70)).resize((1280, 280), Image.NEAREST).save("pc/fieldE_top.png")
