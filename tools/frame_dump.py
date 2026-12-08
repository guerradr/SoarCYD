# Reads one rendered frame from the CYD over serial and saves it as a PNG.
# Usage: python tools/frame_dump.py [COM5] [frame.png] [delay] [pre-commands]
# e.g. pre-commands "G" toggles the checker debug mode before dumping.
import sys
import time

import serial
from PIL import Image

port = sys.argv[1] if len(sys.argv) > 1 else "COM5"
out = sys.argv[2] if len(sys.argv) > 2 else "pc/device_frame.png"
delay = float(sys.argv[3]) if len(sys.argv) > 3 else 0.0
pre = sys.argv[4] if len(sys.argv) > 4 else ""
W, H = 320, 240
size = W * H * 2

ser = serial.Serial(port, 115200, timeout=30)
ser.dtr = False
ser.rts = False
time.sleep(1.5 + delay)  # let the board boot (and fly) if opening the port reset it
ser.reset_input_buffer()
if pre:
    ser.write(pre.encode())
    time.sleep(0.3)
ser.write(b"D")

data = bytearray()
while len(data) < size:
    chunk = ser.read(size - len(data))
    if not chunk:
        break
    data += chunk
ser.close()

if len(data) != size:
    print("got %d of %d bytes" % (len(data), size))
    sys.exit(1)

img = Image.new("RGB", (W, H))
px = img.load()
for i in range(W * H):
    c = data[2 * i] | (data[2 * i + 1] << 8)  # RGB565 little-endian
    px[i % W, i // W] = (((c >> 11) & 0x1F) * 255 // 31, ((c >> 5) & 0x3F) * 255 // 63,
                        (c & 0x1F) * 255 // 31)
img.save(out)
print("saved", out)
