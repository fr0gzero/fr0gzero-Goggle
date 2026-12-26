"""Five more guns, their shots and the cells, put at the end of art.bin on the card: "FRG2", how many, then for each int16 w h x y, then all pixels (0xffRRGGBB, 0 = clear).
Super shotgun, plasma rifle, BFG, shots, cells: Freedoom (BSD). Lightning gun and its light: Xonotic v_arc and lgbeam (GPL v2 or later). Railgun: Xonotic v_minstanex, the same.
usage: guns.py <freedoom> <v_arc.md3> <arc.tga> <arc_gloss.tga> <arc_glow.tga> <lgbeam.tga> <v_minstanex.md3> <mnex.tga> <mnex_glow.tga> <art.bin>"""
import re, struct, sys, numpy as np
from PIL import Image
import gun_view as gv
F, L, LT, LS, LG, LB, R, RT, RG, blob = sys.argv[1:]
off = {}
for l in open(F + '/buildcfg.txt', errors='ignore'):
    m = re.match(r'^((?:SHT2|PLS|BFG|BFS|BFE|CELP)\w+)\s+(-?\d+)\s+(-?\d+)', l)
    if m: off[m[1].lower()] = (int(m[2]), int(m[3]))
def safe(a):   # the screen takes mid grey for "show the video here"
    a = a.copy(); g = a[..., :3].astype(int); k = (abs(g - 0x7f) <= 11).all(-1); a[k, :3] = np.where(g[k].sum(-1, keepdims=True) < 3 * 0x7f, 0x70, 0x8e); return a
def ld(n):
    a = np.asarray(Image.open(f'{F}/sprites/{n}.png').convert('RGBA'))
    if n[:3] in ('bfs', 'bfe') or n[:4] == 'bfgf':
        lo, hi = np.minimum(a[..., 1], a[..., 2]), np.maximum(a[..., 1], a[..., 2]); a = np.dstack([np.minimum(a[..., 0], hi), hi, lo, a[..., 3]])
    return safe(a)   # the BFG's fire in green: blue is the plasma rifle's
P = []
ARC_X, ARC_Y = 66, 30
def add(a, x, y): P.append((a.shape[1], a.shape[0], x, y, a))
def crop(a):
    ys, xs = np.nonzero(a[..., 3]); return a[ys.min():ys.max() + 1, xs.min():xs.max() + 1], int(xs.min()), int(ys.min())
gun = lambda n: add(ld(n), -off[n][0] - 160, -off[n][1] - 168)
for n in ['sht2%s0' % c for c in 'abcdefghij'] + ['plsga0', 'plsgb0', 'plsfa0', 'plsfb0', 'bfgga0', 'bfggb0', 'bfgfa0', 'bfgfb0']: gun(n)
def lift(a, k): a = a.astype(np.float32); a[..., :3] = 255 * (a[..., :3] / 255) ** k; return safe(a.clip(0, 255).astype(np.uint8))   # they are dark, and he flies in the dark
def arc():   # its paint is nearly black: some of its shine goes into the colour
    b = open(L, 'rb').read(); o = struct.unpack_from('<8i', b, 76)[6]; nv, nt, ot, _, os_, ov = struct.unpack_from('<6i', b, o + 80)
    t = np.frombuffer(b, '<i4', nt * 3, o + ot).reshape(-1, 3); uv = np.frombuffer(b, '<f4', nv * 2, o + os_).reshape(-1, 2).astype(float)
    v = np.frombuffer(b, '<i2', nv * 4, o + ov).reshape(-1, 4)[:, :3] / 64.
    im = lambda f, m: np.asarray(Image.open(f).convert(m).resize((1024, 1024), Image.BOX)).astype(float)
    T = im(LT, 'RGB') * 1.15 + im(LS, 'L')[..., None] * .25 + (13, 17, 27)
    return v * (1, 1.45, 1.2), t, uv[t], T.clip(0, 255).astype(np.uint8), im(LG, 'L') > 50
# held at the side, so that you see its light all the way from the gun to the middle
a, x, y = crop(lift(gv.view(arc(), (8, -7, -11.5), 230, light=1.55, gcol=(120, 215, 255), rot=.34), .92)); add(a, x - 160 + ARC_X, y - 240 + ARC_Y); print('arc', a.shape, x - 160 + ARC_X, y - 240 + ARC_Y)
a, x, y = crop(lift(gv.view(gv.inter(R, RT, RG), (14, 0, -12), 190, light=1.5), .75)); add(a, x - 160, y - 240)
for n in ['celpa0', 'plssa0', 'plssb0', 'plsea0', 'plseb0', 'plsec0', 'plsed0', 'plsee0', 'bfs1a0', 'bfs1b0'] + ['bfe1%s0' % c for c in 'abcdef']: a = ld(n); add(a, -a.shape[1] // 2, -a.shape[0] // 2)
b = Image.open(LB).convert('RGBA'); add(np.asarray(b), 0, 0)   # how strong it is stays in the top byte
d = b'FRG2' + struct.pack('<I', len(P)) + b''.join(struct.pack('<4h', *p[:4]) for p in P)
px = b''.join(np.where((a[..., 3] > 127) | (a.shape[1] == 256), np.where(a.shape[1] == 256, a[..., 3].astype(np.uint32) << 24, 0xff000000) | a[..., 0].astype(np.uint32) << 16 | a[..., 1].astype(np.uint32) << 8 | a[..., 2], 0).astype('<u4').tobytes() for *_, a in P)
b = open(blob, 'rb').read(); k = b.rfind(b'FRG2'); b = b[:k] if k > 0 else b
open(blob, 'wb').write(b + d + struct.pack('<II', len(px) // 4, sum(px) & 0xffffffff) + px)
print(len(P), 'pictures', len(px) // 4, 'pixels, the file is now', len(b) + len(d) + 8 + len(px))
S = Image.new('RGB', (1500, 700), (70, 90, 80)); x = y = h = 0
for p in P[:-1]:
    i = Image.fromarray(p[4]); x, y, h = (0, y + h + 4, 0) if x + i.width > 1500 else (x, y, h); S.paste(i, (x, y), i); x += i.width + 4; h = max(h, i.height)
S.save('/tmp/guns/pack.png')
