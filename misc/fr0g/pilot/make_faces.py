#!/usr/bin/env python3
"""fr0gOS live AR: the pilot's faces for the game, made from Tom's own frames in src/core/zero_sprites.inc by opening his mouth and
putting teeth in it: gritted while he shoots, a wide grin for a kill, beaming for ammo. The app has no room for them, so they go on
the card as faces.bin: "FRF1", int32 frames, int32 checksum (sum of the bytes), then frames x 150 rows x 144 palette numbers.

    python3 -I misc/fr0g/pilot/make_faces.py src/core/zero_sprites.inc misc/fr0g/ar/faces.bin
"""
import re, struct, sys
import numpy as np

t = open(sys.argv[1]).read()
i, j = t.index('portraits['), t.index('portrait_rgb')
nums = lambda s: [int(x, 0) for x in re.findall(r'0x[0-9a-fA-F]+|\d+', s)]
p = np.array(nums(t[t.index('{', i):j if i < j else len(t)])[:165 * 144 * 150], np.uint8).reshape(165, 150, 144)
rgb = np.array(nums(t[t.index('{', j):t.index('}', j)]))
R = np.c_[(rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255].astype(int)
near = lambda *c: int(((R[1:] - c) ** 2).sum(1).argmin()) + 1
BLK, TL, TM, TS, SEP = near(12, 10, 10), near(250, 244, 214), near(226, 214, 170), near(188, 170, 120), near(70, 52, 34)
lum = lambda a: (R[a] * [.3, .59, .11]).sum(-1)


def line(f, x0, y0, x1, y1, mid):  # the mouth: the darkest unbroken path from corner to corner
    lo, hi, n = min(y0, y1) - 12, max(y0, y1) + 12, x1 - x0 + 1
    row = np.arange(lo, hi + 1)
    guess = np.array([y0 * (1 - u) + y1 * u + mid * 4 * u * (1 - u) for u in np.linspace(0, 1, n)])
    L = lum(f[lo:hi + 1, x0:x1 + 1]) + np.abs(row[:, None] - guess[None]) * 1.5
    C, B = np.full(L.shape, 1e9), np.zeros(L.shape, int)
    C[:, 0] = L[:, 0] + np.abs(row - y0) * 30
    for k in range(1, n):
        for y in range(len(row)):
            for d in (-1, 0, 1):
                if 0 <= y + d < len(row) and C[y + d, k - 1] + L[y, k] + 8 * abs(d) < C[y, k]:
                    C[y, k], B[y, k] = C[y + d, k - 1] + L[y, k] + 8 * abs(d), y + d
    y, v = int((C[:, -1] + np.abs(row - y1) * 30).argmin()), [0] * n
    for k in range(n - 1, -1, -1):
        v[k], y = y + lo, B[y, k]
    return v


def teeth(k, x0, y0, x1, y1, mid, G, lip, rows, tooth=8, T=34):  # G: how far open. rows: 2 = clenched, 1 = a grin
    f, o = p[k], p[k].copy()
    v, was = line(f, x0, y0, x1, y1, mid), -1
    for i, x in enumerate(range(x0, x1 + 1)):
        u = i / (x1 - x0)
        sh = min(1, (u / .1) ** .8, ((1 - u) / .1) ** .8) if 0 < u < 1 else 0
        g, yb = int(round(G * sh * (1 - .25 * abs(2 * u - 1)))), v[i]
        cell = int(i * (1 + .35 * u) / tooth)   # narrower towards the far side
        cut, was = cell != was and was >= 0, cell
        if g < 3:
            continue
        while yb < 148 and lum(f[yb + 1, x]) < 70:
            yb += 1
        for y in range(yb + 1, 150):
            d = y - yb
            if d <= g:
                a = (d - .5) / g
                c = TL if a < .34 else TM if a < .8 else TS
                if rows == 2 and abs(d - (g + 1) / 2) < .6 or cut:
                    c = SEP
                if d == g:
                    c = BLK
                if d == 1 and rows == 2:
                    c = TM
                o[y, x] = c
            elif d <= g + lip:
                o[y, x] = f[y - g, x]
            else:   # the chin makes room
                q = d - g - lip
                o[y, x] = f[min(149, int(yb + lip + q * T / (T - g) if q < T - g else y)), x]
    return o


FACES = [teeth(35, 50, 108, 121, 120, 1, 5, 7, 2), teeth(35, 50, 108, 121, 120, 1, 10, 7, 2),   # flinch, half and full
         teeth(51, 50, 112, 123, 120, 1, 10, 7, 2), teeth(34, 52, 100, 130, 100, -3, 11, 8, 2),  # glaring, squinting
         teeth(109, 57, 97, 131, 102, 2, 8, 8, 1), teeth(119, 57, 97, 131, 101, 1, 7, 8, 1), teeth(119, 57, 97, 131, 101, 1, 12, 8, 1),   # the grin
         teeth(110, 57, 95, 131, 103, 4, 9, 8, 1), teeth(110, 57, 95, 131, 103, 4, 12, 8, 1), teeth(145, 57, 97, 131, 102, 3, 12, 8, 1),   # beaming
         teeth(111, 57, 95, 132, 103, 4, 12, 8, 1)]
b = np.stack(FACES).astype(np.uint8).tobytes()
open(sys.argv[2], 'wb').write(b'FRF1' + struct.pack('<II', len(FACES), sum(b) & 0xffffffff) + b)
print(len(FACES), 'faces,', len(b), 'bytes')
