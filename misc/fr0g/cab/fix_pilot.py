#!/usr/bin/env python3
"""fr0gOS 6.6d: fill the see-through patches in the pilot's frames (zero_sprites.inc).

The kit's frog frames had their darkest pixels keyed out with the background: the shadow under the goggles on
his forehead and much of the black jacket were transparent, so the scenery showed through him. Here the frame's
outline is closed (the body runs off the bottom edge), every transparent pixel inside it becomes near-black, and
the file is written back in place.

    python3 -I misc/fr0g/cab/fix_pilot.py src/core/zero_sprites.inc
"""
import re
import sys

import numpy as np
from scipy import ndimage

path = sys.argv[1]
s = open(path).read()
m = re.search(r'portrait_rgb\[\d*\]=\{(.*?)\};', s, re.S)
pal = [int(x, 0) for x in m.group(1).split(',') if x.strip()]
body = re.search(r'(static const uint8_t portraits\[\d+\]\[21600\]=\{)(.*?)(\};)', s, re.S)
frames = re.findall(r'\{([^{}]*)\}', body.group(2))
assert len(frames) >= 112
# the darkest opaque colour in the palette, nearest (16, 14, 20)


def rgb(c):
    return (c >> 16) & 255, (c >> 8) & 255, c & 255


dark = min((i for i in range(1, len(pal)) if pal[i] >> 24), key=lambda i: sum((a - b) ** 2 for a, b in zip(rgb(pal[i]), (16, 14, 20))))
out, total = [], 0
for fr in frames:
    v = np.array([int(x) for x in fr.split(',') if x.strip()], dtype=np.uint8).reshape(150, 144)
    op = v != 0
    pad = np.pad(op, ((0, 3), (0, 0)), constant_values=True)
    closed = ndimage.binary_closing(pad, structure=np.ones((3, 3)), iterations=2, border_value=0)
    holes = ndimage.binary_fill_holes(closed)[:150] & ~op
    v[holes] = dark
    total += int(holes.sum())
    out.append('{' + ','.join(str(int(x)) for x in v.flatten()) + '}')
s = s[:body.start(2)] + ','.join(out) + s[body.end(2):]
open(path, 'w').write(s)
print('filled', total, 'pixels with palette', dark, hex(pal[dark]))
