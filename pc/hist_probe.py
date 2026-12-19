from PIL import Image
from collections import Counter
for name in ["pc/device_v019.png","pc/device_v019_alpine.png"]:
    img = Image.open(name).convert("RGB")
    c = Counter(img.getdata())
    print(name)
    print("  top colours:", c.most_common(5))
    white = sum(1 for px in img.getdata() if px == (255,255,255))
    print("  pure white px:", white)
