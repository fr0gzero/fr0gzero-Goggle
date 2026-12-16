#!/usr/bin/env python3
"""fr0gOS 6.6 spray-paint HUD (4-1): turn the asset ZIP (glyph PNGs, strokes.json, textures, icons, wall bars) into
src/core/spray_assets.inc. Everything is stored as 4-bit coverage (two pixels a byte) at a reduced master size;
the goggle scales it per use and animates the spraying from the stroke paths.
usage: make_spray.py <asset dir> <out .inc>"""
import sys, json, re, math
import numpy as np
from PIL import Image

SRC, OUT = sys.argv[1], sys.argv[2]
# internal codes: ASCII for most, '@' = slashed zero, '~' = degree
CHARS = {**{c: c for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"},
         '.': 'period', ':': 'colon', '/': 'slash', '%': 'percent', '-': 'minus', '+': 'plus', '~': 'degree',
         '!': 'exclaim', '?': 'question', '@': 'slashzero'}
SKEY = {'~': '°', '@': 'Ø'}
GW, GH = 64, 80   # master glyph cell (half the 128 x 160 source); baseline 68, cap 52


def nib(a):   # float 0..1 array -> 4-bit packed bytes (two pixels a byte, low nibble first)
    q = np.clip(np.rint(a * 15), 0, 15).astype(np.uint8).ravel()
    if len(q) % 2:
        q = np.append(q, 0)
    return (q[0::2] | (q[1::2] << 4)).tobytes()


def alpha(path, size=None):
    im = Image.open(path).convert('RGBA')
    a = np.asarray(im).astype(np.float32)
    cov = a[..., 3] / 255.0 * (a[..., :3].mean(2) / 255.0)   # white paint: coverage = alpha x brightness
    img = Image.fromarray(np.uint8(np.clip(cov * 255, 0, 255)))
    if size:
        img = img.resize(size, Image.LANCZOS)
    return np.asarray(img).astype(np.float32) / 255.0


def bez(p0, p1, p2, p3=None, n=24):
    out = []
    for k in range(1, n + 1):
        t = k / n
        if p3 is None:
            x = (1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0]
            y = (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1]
        else:
            a, b, c, d = (1 - t) ** 3, 3 * (1 - t) ** 2 * t, 3 * (1 - t) * t * t, t ** 3
            x = a * p0[0] + b * p1[0] + c * p2[0] + d * p3[0]
            y = a * p0[1] + b * p1[1] + c * p2[1] + d * p3[1]
        out.append((x, y))
    return out


def path_pts(d):   # SVG path (absolute M L Q C) -> polyline in source px
    tok = re.findall(r'[MLQC]|-?\d+\.?\d*', d)
    pts, cur, cmd, i = [], (0, 0), None, 0
    while i < len(tok):
        t = tok[i]
        if t in 'MLQC':
            cmd = t
            i += 1
            continue
        v = [float(x) for x in tok[i:i + {'M': 2, 'L': 2, 'Q': 4, 'C': 6}[cmd]]]
        i += len(v)
        if cmd == 'M':
            cur = (v[0], v[1])
            pts.append(cur)
        elif cmd == 'L':
            n = max(2, int(math.hypot(v[0] - cur[0], v[1] - cur[1]) / 3))
            pts += [(cur[0] + (v[0] - cur[0]) * k / n, cur[1] + (v[1] - cur[1]) * k / n) for k in range(1, n + 1)]
            cur = (v[0], v[1])
        elif cmd == 'Q':
            pts += bez(cur, (v[0], v[1]), (v[2], v[3]))
            cur = (v[2], v[3])
        else:
            pts += bez(cur, (v[0], v[1]), (v[2], v[3]), (v[4], v[5]), 32)
            cur = (v[4], v[5])
    return pts


def resample(pts, step):   # even spacing along the line
    out = [pts[0]]
    acc = 0
    for a, b in zip(pts, pts[1:]):
        seg = math.hypot(b[0] - a[0], b[1] - a[1])
        while acc + seg >= step and seg > 0:
            t = (step - acc) / seg
            a = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
            out.append(a)
            seg = math.hypot(b[0] - a[0], b[1] - a[1])
            acc = 0
        acc += seg
    if math.hypot(out[-1][0] - pts[-1][0], out[-1][1] - pts[-1][1]) > step * 0.3:
        out.append(pts[-1])
    return out


strokes = json.load(open(f'{SRC}/strokes.json'))
codes = list(CHARS.keys())
glyph_bytes, meta, pts_all = [], [], []
for c in codes:
    a = alpha(f'{SRC}/char_{CHARS[c]}.png', (GW, GH))
    glyph_bytes.append(nib(a))
    cols = np.where(a.max(0) > 0.25)[0]
    lx, rx = (int(cols[0]), int(cols[-1]) + 1) if len(cols) else (24, 40)
    first = len(pts_all)
    for d in strokes[SKEY.get(c, c)]:
        p = resample(path_pts(d), 2.0)   # in source px (128 x 160), every 2 px = 1 master px
        for i, (x, y) in enumerate(p):
            pts_all.append((255 if i == 0 else 0, int(round(x)), int(round(y))))   # x, y in source px fit a byte
    meta.append((ord(c), lx, rx, first, len(pts_all) - first))

def stamp_set(names, size):
    return [nib(alpha(f'{SRC}/{n}', size)) for n in names]

ICONS = ['quad', 'radio', 'goggles', 'battery', 'signal', 'camera', 'thermometer', 'stopwatch', 'bolt', 'frog']
icons = stamp_set([f'icon_{n}.png' for n in ICONS], (32, 32))
mist = stamp_set([f'mist_{i}.png' for i in range(1, 7)], (32, 32))
splat = stamp_set([f'splatter_{i}.png' for i in range(1, 7)], (32, 32))
drip = stamp_set([f'drip_{i}.png' for i in range(1, 5)], (12, 48))
line = stamp_set([f'line_{i}.png' for i in range(1, 4)], (256, 24))
arrows = stamp_set([f'arrow_{n}.png' for n in ('up', 'down', 'left', 'right')], (32, 32))

walls = []
for f in ('bar_left.png', 'bar_right.png'):
    g = np.asarray(Image.open(f'{SRC}/{f}').convert('L')).astype(np.float32)
    lo, hi = 6.0, 48.0
    v = (g - lo) / (hi - lo)
    # a touch of ordered dither so 16 levels don't band
    bay = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0 - 0.5
    v = v + np.tile(bay, (g.shape[0] // 4 + 1, g.shape[1] // 4 + 1))[:g.shape[0], :g.shape[1]] / 15.0
    walls.append(nib(np.clip(v, 0, 1)))

pal = {}
for ln in open(f'{SRC}/palette.txt'):
    m = re.search(r'(.+?)\s+#([0-9A-Fa-f]{6})', ln)
    if m:
        pal[m.group(1).strip()] = m.group(2).upper()


def arr(name, blobs, per):
    s = f'static const uint8_t {name}[{len(blobs)}][{per}] = {{\n'
    for b in blobs:
        s += '  {' + ','.join(str(x) for x in b) + '},\n'
    return s + '};\n'


with open(OUT, 'w') as o:
    o.write('// fr0gOS 6.6 spray-paint HUD assets - generated by misc/fr0g/spray/make_spray.py from the FR0GZERO asset zip.\n')
    o.write('// 4-bit coverage, two pixels a byte, low nibble first. Do not edit by hand.\n')
    o.write(f'#define SPG_W {GW}\n#define SPG_H {GH}\n#define SPG_BASE 68\n#define SPG_CAP 52\n#define SPG_N {len(codes)}\n')
    o.write(f'#define SP_WALL_W 240\n#define SP_WALL_H 1080\n#define SP_WALL_LO 6\n#define SP_WALL_HI 48\n')
    o.write('// palette from the kit: ' + ', '.join(f'{k} #{v}' for k, v in pal.items()) + '\n')
    o.write('enum { ' + ', '.join(f'SPI_{n.upper()}' for n in ICONS) + ', SPI_N };\n')
    o.write(arr('SPG_A', glyph_bytes, GW * GH // 2))
    o.write('typedef struct { uint8_t ch, lx, rx; uint16_t p0, np; } spg_meta_t;   // ink columns in master px; stroke points\n')
    o.write('static const spg_meta_t SPG_M[SPG_N] = {' + ','.join('{%d,%d,%d,%d,%d}' % m for m in meta) + '};\n')
    o.write('// stroke points in source px (128 x 160; master = /2); first byte 255 = pen down on a new stroke\n')
    o.write(f'static const uint8_t SPG_P[{len(pts_all)}][3] = {{' + ','.join('{%d,%d,%d}' % p for p in pts_all) + '};\n')
    o.write(arr('SP_ICON', icons, 32 * 32 // 2))
    o.write(arr('SP_MIST', mist, 32 * 32 // 2))
    o.write(arr('SP_SPLAT', splat, 32 * 32 // 2))
    o.write(arr('SP_DRIP', drip, 12 * 48 // 2))
    o.write(arr('SP_LINE', line, 256 * 24 // 2))
    o.write(arr('SP_ARROW', arrows, 32 * 32 // 2))
    o.write(arr('SP_WALL', walls, 240 * 1080 // 2))
print('glyphs', len(codes), 'points', len(pts_all))
