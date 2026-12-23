#!/usr/bin/env python3
"""fr0gOS live AR: the frog in the light of the muzzle flash, cut from Tom's own sheet (muzzle_sheet.png): three faces (scowl, grin, smirk), in
four columns: no light, faint, half, full. The first column is frames 0, 86 and 92 of zero_sprites.inc, so only the lit ones go on the card.
faces.bin: "FRF2", uint32 sum of the bytes that follow, 3 x 256 colours (0xffRRGGBB, one set for each light, 0 = clear), then scowl faint, half,
full, grin faint ... smirk full, 150 rows of 144 each.

    python3 -I misc/fr0g/pilot/muzzle_faces.py misc/fr0g/pilot/muzzle_sheet.png misc/fr0g/ar/faces.bin
"""
import struct, sys
import numpy as np
from PIL import Image

im = np.array(Image.open(sys.argv[1]).convert("RGB"))
BACK = im[0, 0].astype(int)
cell = lambda r, c: im[10 + 170 * r:160 + 170 * r, 10 + 164 * c:154 + 164 * c]


def outside(a):  # the sheet's background, joined up from the edges: dark pixels inside him stay his
    same = np.abs(a.astype(int) - BACK).sum(2) <= 6
    out = np.zeros_like(same)
    out[0], out[:, 0], out[:, -1] = same[0], same[:, 0], same[:, -1]
    while True:
        n = out.copy()
        n[1:] |= out[:-1]; n[:-1] |= out[1:]; n[:, 1:] |= out[:, :-1]; n[:, :-1] |= out[:, 1:]
        n &= same
        if (n == out).all():
            return out
        out = n


pals, art = [], [[None] * 3 for _ in range(3)]
for l in range(3):
    f = [cell(r, l + 1) for r in range(3)]
    mask = np.concatenate([outside(a) for a in f])
    px = np.concatenate(f)
    q = Image.fromarray(px[~mask][None]).quantize(255, Image.MEDIANCUT, kmeans=3, dither=Image.NONE)
    pal = np.zeros((255, 3), int)
    p = np.array(q.getpalette()[:255 * 3]).reshape(-1, 3)
    pal[:len(p)] = p
    for c in pal:  # the screen shows the video wherever it finds a middle grey: step round it
        if (abs(c - 0x7f) <= 12).all():
            c += 0x8c - c.min() if c.sum() >= 3 * 0x7f else 0x72 - c.max()
    idx = np.zeros(mask.shape, np.uint8)
    idx[~mask] = np.array(q)[0] + 1
    pals.append(np.r_[0, 0xff000000 | pal[:, 0] << 16 | pal[:, 1] << 8 | pal[:, 2]].astype("<u4"))
    for r in range(3):
        art[r][l] = idx[r * 150:r * 150 + 150]
    err = np.abs(pal[idx[~mask].astype(int) - 1] - px[~mask]).mean()
    print("light %d: %d colours in, average miss %.1f of 255" % (l + 1, len(np.unique(px[~mask], axis=0)), err))
body = np.concatenate(pals).tobytes() + b"".join(art[r][l].tobytes() for r in range(3) for l in range(3))
assert len(body) == 3 * 1024 + 9 * 144 * 150
open(sys.argv[2], "wb").write(b"FRF2" + struct.pack("<I", sum(body) & 0xffffffff) + body)
