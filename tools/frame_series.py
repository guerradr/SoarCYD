# Dumps a series of frames from the CYD over one serial session and tiles them
# into a contact sheet. Usage: python tools/frame_series.py [COM5] [count] [interval_s]
import sys
import time

import serial
from PIL import Image, ImageDraw

port = sys.argv[1] if len(sys.argv) > 1 else "COM5"
count = int(sys.argv[2]) if len(sys.argv) > 2 else 8
interval = float(sys.argv[3]) if len(sys.argv) > 3 else 2.0
out = sys.argv[4] if len(sys.argv) > 4 else "pc/device_series.png"
W, H = 320, 240
size = W * H * 2

ser = serial.Serial(port, 115200, timeout=30)
ser.dtr = False
ser.rts = False
time.sleep(1.5)
ser.reset_input_buffer()

frames = []
MAGIC = b"\xde\xad\xbe\xef"
for k in range(count):
    ser.write(b"D")
    # Skip to the frame marker: log lines share the port and would otherwise
    # shift the image by half a word.
    head = bytearray()
    while not head.endswith(MAGIC):
        b = ser.read(1)
        if not b:
            break
        head += b
        if len(head) > 64:
            head = head[-4:]
    if not head.endswith(MAGIC):
        print("frame %d: no marker" % k)
        break
    data = bytearray()
    while len(data) < size:
        chunk = ser.read(size - len(data))
        if not chunk:
            break
        data += chunk
    if len(data) != size:
        print("frame %d: got %d of %d" % (k, len(data), size))
        break
    # Bands arrive bottom-to-top; reassemble in screen order.
    BAND_ROWS = 16
    bands = H // BAND_ROWS
    ordered = bytearray(size)
    for b in range(bands):
        ordered[(bands - 1 - b) * W * BAND_ROWS * 2:(bands - b) * W * BAND_ROWS * 2] = \
            data[b * W * BAND_ROWS * 2:(b + 1) * W * BAND_ROWS * 2]
    img = Image.new("RGB", (W, H))
    px = img.load()
    for i in range(W * H):
        c = ordered[2 * i] | (ordered[2 * i + 1] << 8)
        px[i % W, i // W] = (((c >> 11) & 0x1F) * 255 // 31, ((c >> 5) & 0x3F) * 255 // 63,
                            (c & 0x1F) * 255 // 31)
    frames.append(img)
    print("frame", k)
    time.sleep(interval)
ser.close()

if not frames:
    sys.exit(1)
cols = 2
rows = (len(frames) + cols - 1) // cols
sheet = Image.new("RGB", (cols * W, rows * H), (40, 40, 40))
d = ImageDraw.Draw(sheet)
for k, img in enumerate(frames):
    x, y = (k % cols) * W, (k // cols) * H
    sheet.paste(img, (x, y))
    d.text((x + 4, y + 4), str(k), fill=(255, 255, 0))
sheet.save(out)
print("saved", out)
