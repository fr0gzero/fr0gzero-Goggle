#!/usr/bin/env python3
"""fr0gOS live AR: what is under the monsters' skin (drawn here from nothing: bone, meat, eye sockets), and the pieces they come apart in.
Both lie on the 48 x 48 grid of cubes. Written behind the art that art5.py and pack_rest.py put in art.bin:
"FRU4", uint32 sum of the bytes that follow, then for the eye, the maw, the skull, the guard, the zombie, the serpent and the boss 48 x 48 colours (247..255: see GORE in ar_game.c; 0 = the monster's own
colour shows, like its teeth) and 48 x 48 piece numbers (1..11; up to 7 are limbs, which come off altogether). Run after pack_rest.py and art6.py; running it again
replaces what it wrote.

    python3 -I misc/fr0g/art/under.py <art.bin> <art5.inc> <art6.inc> [preview.png]
"""
import re, struct, sys
import numpy as np

N = 48
blob = open(sys.argv[1], "rb").read()
inc = open(sys.argv[2]).read() + open(sys.argv[3]).read()
n = struct.unpack("<I", blob[4:8])[0]
art = np.frombuffer(blob, np.uint8, n, 12)
for tag, kinds in ((b"FRU1", 2), (b"FRU2", 4), (b"FRU3", 6), (b"FRU4", 7)):   # the guns of guns.py come after this: run that again as well
    i = blob.rfind(tag)
    if i > 0:
        blob = blob[:i]


def sprite(name):  # its first picture, 48 cubes tall, as colours
    body = inc[inc.index("ad_sprite %s[" % name):]
    first = body[body.index("{", body.index("=") + 1):body.index("},\n") if "},\n" in body else 4000]
    at = [(int(a), int(b)) for a, b in re.findall(r"\{\s*(\d+)\s*,\s*AR_ART\s*\+\s*(\d+)\s*\}", first)]
    off = dict(at)[N]
    pal = re.search(r"(\w*PAL\w*)", first).group(1)
    v = re.search(re.escape(pal) + r"\[\d*\]\s*=\s*\{([^}]*)\}", inc).group(1)
    pal = np.array([int(x, 0) for x in v.split(",") if x.strip()], np.uint32)
    px = art[off:off + N * N].reshape(N, N)
    return px, np.dstack([pal[px] >> 16 & 255, pal[px] >> 8 & 255, pal[px] & 255]).astype(int)


DEEP, DARK, RED, WET, SHADE, DULL, BONE, PALE, HOLE = range(247, 256)
rng = np.random.default_rng(5)
Y, X = np.mgrid[0:N, 0:N].astype(float)


def soft(k):  # clumpy noise 0..1
    a = rng.random((N // k + 3, N // k + 3))
    x, y = X / k, Y / k
    ix, iy = x.astype(int), y.astype(int)
    fx, fy = x - ix, y - iy
    v = (a[iy, ix] * (1 - fx) + a[iy, ix + 1] * fx) * (1 - fy) + (a[iy + 1, ix] * (1 - fx) + a[iy + 1, ix + 1] * fx) * fy
    return v


def meat(cx, cy):  # strands that run round the middle, wet here and there
    r, t = np.hypot(X - cx, Y - cy), np.arctan2(Y - cy, X - cx)
    s = np.sin(r * 2.1 + 2.2 * soft(6) + t * 2) * .5 + .5
    v = .55 * s + .45 * soft(3)
    o = np.full((N, N), RED)
    o[v < .42] = DARK
    o[v < .26] = DEEP
    o[v > .74] = WET
    return o


def bone(o, mask, light):  # light: -1..1, how far up and left on its own bulge
    v = light + (soft(3) - .5) * .5
    o[mask] = np.where(v > .35, PALE, np.where(v > -.15, BONE, np.where(v > -.55, DULL, SHADE)))[mask]


def ell(cx, cy, rx, ry):
    return ((X + .5 - cx) / rx) ** 2 + ((Y + .5 - cy) / ry) ** 2


def crack(o, x, y, steps, dx, dy):
    for _ in range(steps):
        if 0 <= int(y) < N and 0 <= int(x) < N and o[int(y), int(x)] >= SHADE and o[int(y), int(x)] != HOLE:
            o[int(y), int(x)] = SHADE
        x += dx + rng.normal(0, .55)
        y += dy + rng.normal(0, .3)


def nearest(z):  # every cell gets the number of the piece it is closest to: the other pictures of the monster lean over a little
    q = np.argwhere(z > 0)
    d = (Y[..., None] - q[:, 0]) ** 2 + (X[..., None] - q[:, 1]) ** 2
    k = q[d.argmin(2)]
    return z[k[..., 0], k[..., 1]]


def eye():
    px, c = sprite("AR_EYE")
    R, G, B = c[..., 0], c[..., 1], c[..., 2]
    on = px > 0
    blue, pink = on & (B > R + 25), on & (R > G * 1.75 + 8) & (R > 60) & (Y > 32)
    z = np.zeros((N, N), int)
    z[on & (Y < 24)] = 10
    z[on & (Y >= 24)] = 11
    z[on & (X < 17) & (Y >= 18) & (Y < 33)] = 8
    z[on & (X >= 31) & (Y >= 18) & (Y < 33)] = 9
    z[on & (Y >= 34) & (abs(X - 23.5) < 6)] = 7
    z[blue & (Y < 24) & (X < 24)] = 1
    z[blue & (Y < 24) & (X >= 24)] = 2
    z[blue & (Y >= 31) & (X < 24)] = 3
    z[blue & (Y >= 31) & (X >= 24)] = 4
    z[pink & (X < 23)] = 5
    z[pink & (X >= 25)] = 6
    o = meat(24, 28)
    e = ell(24, 23.5, 11.5, 9.5)
    bone(o, e < 1, .9 - 1.5 * e ** .5 + .35 * (24 - Y) / 9)                 # the dome
    for s in (-1, 1):                                                        # cheekbones, and a ring round each blue spot
        bone(o, (abs(ell(24 + s * 10.5, 27, 5.2, 5) - .8) < .42), .5 - .12 * (Y - 24))
        o[ell(24 + s * 10.5, 27, 3.3, 3.2) < 1] = HOLE
    o[ell(24, 28, 6.2, 5) < 1] = HOLE                                        # the socket, with the eye still in it
    o[(ell(24, 28, 6.2, 5) >= 1) & (ell(24, 28, 7.6, 6.2) < 1)] = PALE
    o[ell(24, 28, 3.6, 3.1) < 1] = 0
    j = (Y >= 32) & (Y < 36) & (abs(X - 23.5) < 8.5)                         # upper jaw and its teeth
    bone(o, j, .6 - .3 * (Y - 32))
    o[j & (Y >= 33) & (X.astype(int) % 3 == 1)] = HOLE
    for k in range(9):                                                       # a spine down the tail
        r = (Y >= 36 + k) & (Y < 37 + k) & (abs(X - 23.5) < (2.6 if k % 2 == 0 else 1.2))
        o[r] = BONE if k % 2 == 0 else DULL
    crack(o, 21, 15, 9, -.2, 1), crack(o, 28, 16, 8, .5, 1), crack(o, 33, 21, 6, -.7, .6)
    return px, c, o, nearest(z)


def maw():
    px, c = sprite("AR_MAW")
    R, G, B = c[..., 0], c[..., 1], c[..., 2]
    on = px > 0
    red, grey = on & (R > G * 2.2 + 10) & (R > 70), on & (abs(R - B) < 14) & (Y > 31)
    z = np.zeros((N, N), int)
    z[on & (Y < 24)] = 10
    z[on & (Y >= 24)] = 11
    z[on & (X < 16) & (Y >= 18) & (Y < 33)] = 8
    z[on & (X >= 32) & (Y >= 18) & (Y < 33)] = 9
    z[red & (Y < 24) & (X < 24)] = 1
    z[red & (Y < 24) & (X >= 24)] = 2
    z[red & (Y >= 31) & (X < 16)] = 3
    z[red & (Y >= 31) & (X >= 32)] = 4
    z[grey & (X < 23)] = 5
    z[grey & (X >= 24)] = 6
    z[red & (Y >= 33) & (abs(X - 23.5) < 6)] = 7
    o = meat(24, 27)
    e = ell(24, 20, 9.5, 6.5)
    bone(o, (e < 1) & (Y < 25), .9 - 1.5 * e ** .5 + .3 * (20 - Y) / 6)       # forehead
    for s in (-1, 1):                                                         # sockets where the red patches are, cheekbones round them
        r = ell(24 + s * 11.5, 26.5, 5, 5)
        bone(o, r < 1, .75 - r + .1 * (26 - Y))
        o[ell(24 + s * 11.3, 26.5, 2.9, 3) < 1] = HOLE
        o[ell(24 + s * 11.3, 26.8, 1.2, 1.2) < 1] = WET
    o[(ell(24, 20.5, 1.9, 2.2) < 1) & (abs(X - 23.5) > .6)] = HOLE            # nose
    m = (Y >= 23) & (Y < 32) & (abs(X - 23.5) < 9.5 - .25 * abs(Y - 27))       # the mouth keeps its own teeth
    gum = m & ((Y < 24.5) | (Y >= 30.5))
    o[m] = 0
    bone(o, gum, .5 - .1 * abs(X - 24) / 3)
    o[gum & (X.astype(int) % 3 == 0)] = DARK
    a = ell(24, 25.5, 12.5, 8.2)
    bone(o, (abs(a - 1) < .2) & (Y > 28), .7 - .1 * (Y - 28))                  # the jawbone, an arc below it
    crack(o, 20, 14, 8, .3, 1), crack(o, 29, 15, 7, -.6, .8), crack(o, 24, 31, 5, 1, .5)
    return px, c, o, nearest(z)


def skull():   # it is one already: a dome over a burning mouth, and claws below
    px, c = sprite("AR_SKULL")
    on = px > 0
    z = np.zeros((N, N), int)
    z[on & (Y < 17)] = 10
    z[on & (Y >= 17)] = 11
    z[on & (X < 17) & (Y >= 13) & (Y < 32)] = 8
    z[on & (X >= 31) & (Y >= 13) & (Y < 32)] = 9
    z[on & (Y < 13) & (X < 19)] = 1
    z[on & (Y < 13) & (X >= 29)] = 2
    claw = on & (Y >= 32)
    for k, (a, b) in enumerate(((0, 18), (18, 24), (24, 30), (30, 48))):
        z[claw & (X >= a) & (X < b)] = 3 + k
    o = meat(24, 22)
    e = ell(24, 18, 13.5, 12)
    bone(o, e < 1, .95 - 1.5 * e ** .5 + .35 * (18 - Y) / 12)
    for s in (-1, 1):
        o[ell(24 + s * 5.5, 20, 3.4, 3) < 1] = HOLE
        bone(o, abs(ell(24 + s * 5.5, 20, 4.6, 4.2) - 1) < .25, .5 - .1 * (Y - 18))
        o[ell(24 + s * 5.5, 20.4, 1.3, 1.2) < 1] = WET
    o[(ell(24, 24, 1.8, 2) < 1) & (abs(X - 23.5) > .6)] = HOLE
    j = (Y >= 27) & (Y < 32) & (abs(X - 23.5) < 7.5)
    bone(o, j, .6 - .2 * (Y - 27))
    o[j & (X.astype(int) % 3 == 1)] = HOLE
    crack(o, 20, 8, 9, .2, 1), crack(o, 31, 11, 8, -.6, .8)
    return px, c, o, nearest(z)


def guard():   # a skeleton in armour: skull, ribs, spine, hips, and a bone in every limb
    px, c = sprite("AR_GUARD")
    on = px > 0
    x0, x1 = np.argwhere(on)[:, 1].min(), np.argwhere(on)[:, 1].max()
    mid = (x0 + x1 + 1) / 2
    top, low = np.argwhere(on)[:, 0].min(), np.argwhere(on)[:, 0].max() + 1
    h = low - top
    y = lambda f: top + f * h
    z = np.zeros((N, N), int)
    z[on & (X < mid)] = 8
    z[on & (X >= mid)] = 9
    z[on & (Y < y(.22)) & (abs(X - mid + .5) < 6)] = 10
    z[on & (Y >= y(.52)) & (Y < y(.68))] = 11
    z[on & (Y < y(.55)) & (X < mid - 9)] = 1                                   # arms, with the shoulder plates
    z[on & (Y < y(.55)) & (X >= mid + 9)] = 2
    z[on & (Y >= y(.68)) & (X < mid)] = 3                                      # shins and feet
    z[on & (Y >= y(.68)) & (X >= mid)] = 4
    z[on & (Y < y(.055)) & (X < mid)] = 5                                      # horns
    z[on & (Y < y(.055)) & (X >= mid)] = 6
    z[on & (Y >= y(.16)) & (Y < y(.24)) & (abs(X - mid + .5) < 3)] = 7         # jaw
    o = meat(mid, y(.35))
    e = ell(mid, y(.11), 5.6, h * .10)
    bone(o, e < 1, .95 - 1.3 * e ** .5)
    for s in (-1, 1):
        o[ell(mid + s * 2.6, y(.11), 1.5, 1.6) < 1] = HOLE
        for a, b, w in (((3, .27), (11.5, .24), 1.5), ((11.5, .24), (12.5, .42), 1.4), ((12.5, .42), (10, .55), 1.2), ((3.5, .60), (7, .76), 1.8), ((7, .76), (6, .97), 1.5)):   # collar, arm, forearm, thigh, shin
            p, q = np.array((mid + s * a[0], y(a[1]))), np.array((mid + s * b[0], y(b[1])))
            d = q - p
            t = np.clip(((X + .5 - p[0]) * d[0] + (Y + .5 - p[1]) * d[1]) / (d @ d), 0, 1)
            r = np.hypot(X + .5 - p[0] - t * d[0], Y + .5 - p[1] - t * d[1])
            bone(o, r < w * (1 + .45 * (abs(t - .5) > .4)), .8 - r / w)
    for k in range(5):                                                         # ribs
        a = ell(mid, y(.27 + .055 * k), 8.5 - .5 * k, 3)
        bone(o, (abs(a - 1) < .30) & (Y + .5 > y(.27 + .055 * k)), .7 - .07 * abs(X - mid))
    v = (abs(X + .5 - mid) < 1.3) & (Y >= y(.22)) & (Y < y(.60))
    bone(o, v, .3 + .5 * (Y.astype(int) % 2))
    a = ell(mid, y(.60), 6.5, 2.6)
    bone(o, a < 1, .7 - a)
    crack(o, mid - 1, y(.03), 5, .2, 1)
    return px, c, o, nearest(z)


def limbs(o, z, on, mid, y, parts):   # a bone from a to b, w thick, in piece k: (k, (x, y), (x, y), w), x from the middle, y in heights
    near = np.full((N, N), 9e9)
    for k, a, b, w in parts:
        p, q = np.array((mid + a[0], y(a[1]))), np.array((mid + b[0], y(b[1])))
        d = q - p
        t = np.clip(((X + .5 - p[0]) * d[0] + (Y + .5 - p[1]) * d[1]) / (d @ d), 0, 1)
        r = np.hypot(X + .5 - p[0] - t * d[0], Y + .5 - p[1] - t * d[1])
        bone(o, r < w * (1 + .45 * (abs(t - .5) > .4)), .8 - r / w)
        if k:
            m = on & (r < near) & (r < 5.5)
            z[m], near[m] = k, r[m]


def zombie():   # a man: skull, ribs, hips, long bones. Arms, shins, helmet and jaw come off
    px, c = sprite("AR_ZOMBIE")
    on = px > 0
    top, low = np.argwhere(on)[:, 0].min(), np.argwhere(on)[:, 0].max() + 1
    h = low - top
    y = lambda f: top + f * h
    head = np.argwhere(on & (Y < y(.10)))[:, 1]
    mid = (head.min() + head.max() + 1) / 2
    z = np.zeros((N, N), int)
    o = meat(mid, y(.33))
    wide = lambda a, b, s: (lambda x: (x.min() if s < 0 else x.max() + 1) - mid)(np.argwhere(on & (Y >= y(a)) & (Y < y(b)))[:, 1])
    la, ra = wide(.16, .45, -1), wide(.16, .45, 1)   # as far as each arm goes
    ay = lambda s: np.argwhere(on & ((X < mid + la + 3) if s < 0 else (X >= mid + ra - 3)) & (Y < y(.6)))[:, 0].mean()
    lh, rh = (ay(-1) - top) / h, (ay(1) - top) / h
    limbs(o, z, on, mid, y, [(1, (-4.5, .19), (la * .62, (.19 + lh) / 2 + .05), 1.3), (1, (la * .62, (.19 + lh) / 2 + .05), (la + 1.5, lh), 1.1),
                             (2, (4.5, .19), (ra * .62, (.19 + rh) / 2 + .05), 1.3), (2, (ra * .62, (.19 + rh) / 2 + .05), (ra - 1.5, rh), 1.1)])
    z[on & (abs(X + .5 - mid) < 4.6) & (Y >= y(.16)) & (Y < y(.55))] = 0
    z[on & (Y < y(.17)) & (abs(X + .5 - mid) < 7)] = 0
    leg = on & (Y >= y(.50))
    feet = np.argwhere(on & (Y >= y(.9)))[:, 1]
    fm = (feet.min() + feet.max() + 1) / 2 - mid
    limbs(o, np.zeros((N, N), int), on, mid, y, [(0, (-2.6, .52), (fm - 3.6, .74), 1.5), (0, (fm - 3.6, .74), (fm - 4, .97), 1.3), (0, (2.6, .52), (fm + 3.6, .74), 1.5), (0, (fm + 3.6, .74), (fm + 4, .97), 1.3)])
    z[leg & (Y >= y(.72)) & (X < mid + fm)] = 3
    z[leg & (Y >= y(.72)) & (X >= mid + fm)] = 4
    z[on & (z == 0) & (Y < y(.055))] = 5                                       # the helmet's top
    z[on & (z == 0) & (Y >= y(.105)) & (Y < y(.16)) & (abs(X + .5 - mid) < 3)] = 7
    z[on & (z == 0) & (Y < y(.18)) & (abs(X + .5 - mid) < 5)] = 10
    z[on & (z == 0) & (Y >= y(.42))] = 11
    z[on & (z == 0) & (X < mid)] = 8
    z[on & (z == 0) & (X >= mid)] = 9
    e = ell(mid, y(.08), 3.6, h * .075)
    bone(o, e < 1, .95 - 1.3 * e ** .5)
    for s in (-1, 1):
        o[ell(mid + s * 1.7, y(.08), 1.1, 1.2) < 1] = HOLE
    for k in range(5):
        a = ell(mid, y(.22 + .042 * k), 5.6 - .3 * k, 2.2)
        bone(o, (abs(a - 1) < .34) & (Y + .5 > y(.22 + .042 * k)), .7 - .08 * abs(X - mid))
    bone(o, (abs(X + .5 - mid) < 1.1) & (Y >= y(.16)) & (Y < y(.50)), .3 + .5 * (Y.astype(int) % 2))
    a = ell(mid, y(.50), 4.6, 2)
    bone(o, a < 1, .7 - a)
    return px, c, o, nearest(z)


def serpent():   # a long spine with ribs all the way down, two feelers a side, plates on its head
    px, c = sprite("AR_SERPENT")
    on = px > 0
    top, low = np.argwhere(on)[:, 0].min(), np.argwhere(on)[:, 0].max() + 1
    h = low - top
    y = lambda f: top + f * h
    body = np.argwhere(on & (Y >= y(.6)))[:, 1]
    mid = (body.min() + body.max() + 1) / 2
    z = np.zeros((N, N), int)
    out = on & (Y >= y(.24)) & (abs(X + .5 - mid) >= 7)
    z[out & (X < mid) & (Y < y(.5))] = 1
    z[out & (X >= mid) & (Y < y(.5))] = 2
    z[out & (X < mid) & (Y >= y(.5))] = 3
    z[out & (X >= mid) & (Y >= y(.5))] = 4
    z[on & (Y < y(.10)) & (X < mid)] = 5
    z[on & (Y < y(.10)) & (X >= mid)] = 6
    z[on & (z == 0) & (Y >= y(.80))] = 7                                       # its tail
    z[on & (z == 0) & (Y < y(.26)) & (X < mid)] = 8
    z[on & (z == 0) & (Y < y(.26)) & (X >= mid)] = 9
    z[on & (z == 0) & (Y < y(.55))] = 10
    z[on & (z == 0)] = 11
    o = meat(mid, y(.4))
    e = ell(mid, y(.13), 8.5, h * .115)
    bone(o, e < 1, .95 - 1.3 * e ** .5)
    for s in (-1, 1):
        o[ell(mid + s * 3.8, y(.15), 2, 1.7) < 1] = HOLE
        o[ell(mid + s * 3.8, y(.15), .9, .8) < 1] = WET
    for k in range(9):
        f = .30 + .07 * k
        a = ell(mid, y(f), 6.2 - .15 * k, 2.4)
        bone(o, (abs(a - 1) < .32) & (Y + .5 > y(f)), .7 - .07 * abs(X - mid))
    bone(o, (abs(X + .5 - mid) < 1.3) & (Y >= y(.24)) & (Y < y(.95)), .3 + .5 * (Y.astype(int) % 2))
    crack(o, mid - 2, y(.05), 6, .3, 1)
    return px, c, o, nearest(z)


def boss():   # a skull in a hood of bone, a barrel of ribs, a spike for a tail, and four legs with a bone in each joint
    px, c = sprite("AR_BOSS")
    on = px > 0
    top, low = np.argwhere(on)[:, 0].min(), np.argwhere(on)[:, 0].max() + 1
    h = low - top
    y = lambda f: top + f * h
    head = np.argwhere(on & (Y < y(.12)))[:, 1]
    mid = (head.min() + head.max() + 1) / 2
    x0, x1 = np.argwhere(on)[:, 1].min() - mid, np.argwhere(on)[:, 1].max() + 1 - mid
    z = np.zeros((N, N), int)
    dx = X + .5 - mid
    leg = on & (Y >= y(.40)) & (abs(dx) > 9.5)
    z[leg & (dx < 0) & (Y < y(.66))] = 1
    z[leg & (dx > 0) & (Y < y(.66))] = 2
    z[leg & (dx < 0) & (Y >= y(.66))] = 3
    z[leg & (dx > 0) & (Y >= y(.66))] = 4
    z[on & (z == 0) & (Y < y(.16))] = 5                                        # the spike on its hood
    z[on & (z == 0) & (Y >= y(.74))] = 6                                       # the tail
    z[on & (z == 0) & (abs(dx) > 8) & (Y < y(.46))] = 7                        # the small arms
    z[on & (z == 0) & (Y < y(.52)) & (dx < 0)] = 8
    z[on & (z == 0) & (Y < y(.52))] = 9
    z[on & (z == 0) & (dx < 0)] = 10
    z[on & (z == 0)] = 11
    o = meat(mid, y(.4))
    limbs(o, z * 0, on, mid, y, [(0, (-7, .50), (x0 * .72, .46), 1.6), (0, (x0 * .72, .46), (x0 + 1.5, .95), 1.4), (0, (7, .50), (x1 * .72, .46), 1.6), (0, (x1 * .72, .46), (x1 - 1.5, .95), 1.4),
                                 (0, (-5, .33), (-11, .42), 1), (0, (5, .33), (11, .42), 1)])
    e = ell(mid, y(.30), 6.4, h * .15)
    bone(o, e < 1, .95 - 1.3 * e ** .5)
    for s in (-1, 1):
        o[ell(mid + s * 2.6, y(.27), 1.5, 1.6) < 1] = HOLE
        o[ell(mid + s * 2.6, y(.27), .6, .6) < 1] = WET
    j = (abs(dx) < 4) & (Y >= y(.38)) & (Y < y(.44))
    bone(o, j, .6)
    o[j & (X.astype(int) % 2 == 1)] = HOLE
    for k in range(4):
        a = ell(mid, y(.50 + .06 * k), 7.2 - 1.1 * k, 2.2)
        bone(o, (abs(a - 1) < .34) & (Y + .5 > y(.50 + .06 * k)), .7 - .07 * abs(dx))
    bone(o, (abs(dx) < 1.4) & (Y >= y(.46)) & (Y < y(.99)), .3 + .5 * (Y.astype(int) % 2))
    crack(o, mid - 2, y(.18), 6, .3, 1)
    return px, c, o, nearest(z)


data, shots = b"", []
for px, c, o, z in (eye(), maw(), skull(), guard(), zombie(), serpent(), boss()):
    assert z.min() > 0 and set(np.unique(o)) <= {0, *range(247, 256)}
    data += o.astype(np.uint8).tobytes() + z.astype(np.uint8).tobytes()
    shots.append((px, c, o, z))
open(sys.argv[1], "wb").write(blob + b"FRU4" + struct.pack("<I", sum(data) & 0xffffffff) + data)
print("under the skin:", len(data), "bytes")
if len(sys.argv) > 4:
    import cv2
    G = {247: (0x3a, 4, 4), 248: (0x6e, 10, 10), 249: (0xa3, 0x14, 0x14), 250: (0xd8, 0x36, 0x2a), 251: (0x5a, 0x40, 0x30), 252: (0x9a, 0x7a, 0x56), 253: (0xd2, 0xb8, 0x8c), 254: (0xf2, 0xe4, 0xc0), 255: (0x12, 8, 8)}
    out = []
    for px, c, o, z in shots:
        a, u, w = c.copy(), c.copy(), np.zeros_like(c)
        for k, v in G.items():
            u[(o == k) & (px > 0)] = v
        for k in range(1, 12):
            w[z == k] = (k * 97 % 200 + 40, k * 57 % 200 + 40, k * 151 % 200 + 40)
        w[px == 0] //= 3
        for t in (a, u):
            t[px == 0] = (90, 90, 90)
        out.append(np.hstack([a, u, w]))
    cv2.imwrite(sys.argv[4], cv2.resize(np.vstack(out)[..., ::-1].astype(np.uint8), None, fx=12, fy=12, interpolation=cv2.INTER_NEAREST))
