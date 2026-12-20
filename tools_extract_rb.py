# /// script
# dependencies = ["pillow"]
# ///
"""Extract original sprites locally from a user-supplied Lemonade.RB archive."""
import argparse
import struct
import zlib
from pathlib import Path

from PIL import Image

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("archive", type=Path, help="path to your own Lemonade.RB")
parser.add_argument("--output", type=Path, default=Path("assets/sprites"))
args = parser.parse_args()
data = args.archive.read_bytes()
magic = bytes.fromhex("27127419")
records = []
pos = 0
while True:
    j = data.find(magic, pos)
    if j < 0:
        break
    pos = j + 1
    if j < 14 or j + 4 >= len(data) or data[j + 4] != 0x78:
        continue
    w, h, bpp, compressed, uncompressed = struct.unpack("<HHHII", data[j-14:j])
    try:
        raw = zlib.decompress(data[j+4:j+4+compressed])
    except zlib.error:
        continue
    records.append((j-14, w, h, bpp, raw))
if len(records) != 506:
    raise SystemExit(f"Unsupported or corrupt archive: expected 506 records, found {len(records)}")
args.output.mkdir(parents=True, exist_ok=True)
count = 0
for i, (offset, w, h, bpp, raw) in enumerate(records):
    image = None
    if w and h and bpp == 2 and len(raw) >= w*h*2:
        pixels = bytearray(w*h*3)
        for k in range(w*h):
            v = raw[2*k] | (raw[2*k+1] << 8)
            pixels[3*k:3*k+3] = bytes(((v >> 11 & 31)*255//31, (v >> 5 & 63)*255//63, (v & 31)*255//31))
        image = Image.frombytes("RGB", (w, h), bytes(pixels))
    elif w and h and bpp == 3 and len(raw) >= w*h*3:
        image = Image.frombytes("RGB", (w, h), raw[:w*h*3])
    elif w and h and bpp == 4 and len(raw) >= w*h:
        image = Image.frombytes("L", (w, h), raw[:w*h])
    if image:
        image.save(args.output / f"{i:03d}_{offset:06x}_{w}x{h}_b{bpp}.png")
        count += 1
print(f"Extracted {count} sprites from {len(records)} records into {args.output}")
