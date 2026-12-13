#!/usr/bin/env python3
"""fr0gOS 5.0 Fortu (4-2): dragon + royal banner sprites, two sizes (_s for the 720p goggle mode, _l for 1080p).
They live on the SD card, not in the firmware (the app partition is 8 MB): fr0g/fortu/<kind>_<name>_<s|l>.bin,
each "FR0G" + uint16 w + uint16 h (little endian) + w*h pixels of B, G, R, A (LVGL TRUE_COLOR_ALPHA, 32-bit).
usage: fortugen.py <fortu_dir> <out_dir>"""
import os, struct
import sys
from PIL import Image
D, OUT = sys.argv[1:3]
DRAGON = ["full1", "full2", "full3", "full_sparks", "med1", "med2", "med3", "med_small",
          "low", "sputter", "smoke", "wisp", "yawn", "sleep", "crash", "arm"]
BANNER = ["sig0", "sig1", "sig2", "sig3", "sig4", "wave1", "wave2", "wave3", "wave4", "lost"]
SIZES = {"dragon": (160, 240), "banner": (124, 186)}   # width at 720p, 1080p
os.makedirs(OUT, exist_ok=True)
def emit(name, im):
    w, h = im.size; px = im.load(); data = bytearray()
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a == 0: r = g = b = 0
            data += bytes((b, g, r, a))
    open(os.path.join(OUT, name + ".bin"), "wb").write(b"FR0G" + struct.pack("<HH", w, h) + bytes(data))
def group(kind, names):
    ims = [Image.open(f"{D}/{kind}_{n}.png").convert("RGBA") for n in names]
    box = None
    for i in ims:
        bb = i.getbbox(); box = bb if box is None else (min(box[0], bb[0]), min(box[1], bb[1]), max(box[2], bb[2]), max(box[3], bb[3]))
    for n, i in zip(names, ims):
        c = i.crop(box)
        if kind == "dragon":   # the sheet cut the biggest flames off flat at the cell edge: fade the last 14 %
            a = c.getchannel("A"); w = c.width; ap = a.load()
            for x in range(int(w * 0.86), w):
                k = (w - 1 - x) / (w * 0.14)
                for y in range(c.height):
                    ap[x, y] = int(ap[x, y] * k)
            c.putalpha(a)
        for suf, W in zip(("s", "l"), SIZES[kind]):
            emit(f"{kind}_{n}_{suf}", c.resize((W, round(c.height * W / c.width)), Image.LANCZOS))
    return box
for k, n in (("dragon", DRAGON), ("banner", BANNER)):
    b = group(k, n); print(k, b)
