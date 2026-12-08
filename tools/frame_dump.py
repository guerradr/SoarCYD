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
    time.sleep(0.6)  # a scene/plane change logs a couple of lines over serial
    # Those log lines must not be read as pixel data: one stray byte shifts
    # every pixel by half a word, which looks like catastrophic colour
    # corruption in the dump (it is not the renderer).
    ser.reset_input_buffer()
ser.write(b"D")

# The firmware prefixes the pixel stream with a 4-byte marker, so a log line
# arriving just before the dump cannot shift the image by half a word.
MAGIC = b"\xde\xad\xbe\xef"
head = bytearray()
while not head.endswith(MAGIC):
    b = ser.read(1)
    if not b:
        break
    head += b
    if len(head) > 64:
        head = head[-4:]
if not head.endswith(MAGIC):
    print("no frame marker from the device")
    sys.exit(1)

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

# Bands arrive bottom-to-top (the firmware renders that way for the column
# raycaster); put them back in screen order.
BAND_ROWS = 16
bands = H // BAND_ROWS
ordered = bytearray(size)
for k in range(bands):
    ordered[(bands - 1 - k) * W * BAND_ROWS * 2:(bands - k) * W * BAND_ROWS * 2] = \
        data[k * W * BAND_ROWS * 2:(k + 1) * W * BAND_ROWS * 2]

img = Image.new("RGB", (W, H))
px = img.load()
for i in range(W * H):
    c = ordered[2 * i] | (ordered[2 * i + 1] << 8)  # RGB565 little-endian
    px[i % W, i // W] = (((c >> 11) & 0x1F) * 255 // 31, ((c >> 5) & 0x3F) * 255 // 63,
                        (c & 0x1F) * 255 // 31)
img.save(out)
print("saved", out)
