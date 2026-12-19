from PIL import Image
import os
d = r"vendor/picasim/data/SystemData/Panoramas/MountainsDynamicSoaring/1"
faces = ["front", "back", "left", "right", "up", "down"]
sheet = Image.new("RGB", (6 * 128, 128))
for i, f in enumerate(faces):
    im = Image.open(os.path.join(d, f + "1.jpg")).convert("RGB").resize((128, 128), Image.LANCZOS)
    sheet.paste(im, (i * 128, 0))
sheet.save("pc/ds_faces.png")
print("front, back, left, right, up, down")
