import os
"""Livery (4-2) bar renderer for the fused mock-ups: shapes 4x supersampled, type from the real livery
glyphs (misc/fr0g/livfont.py), laid out in 720p units like the firmware."""
import sys, math
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import livfont
from common import DATA as D, GTRACE, CTRACE, TRAIL_L, TRAIL_R

BLUE, ORG, INK, WHT, PALE, RED, GREY = (11, 13, 196), (254, 68, 1), (13, 13, 16), (255, 255, 255), (218, 221, 232), (228, 16, 42), (120, 124, 138)
EXO = os.environ.get('FR0G_EXO', 'Exo2-Italic[wght].ttf')   # Google Fonts, OFL
SS = 4
K = 1.5 * SS
FONTS = {   # name: (cap720, wide, wt, track720)
    'xl': (68, 0.78, 1.0, 0), 'tm': (56, 0.78, 1.0, 0), 'lg': (30, 1.25, 1.08, 0), 'md': (22, 1.2, 1.08, 0),
    'lab': (10.5, 1.35, 1.05, 2.6), 'logo': (36, 1.3, 1.1, 0), 'fpv': (44, 1.3, 1.1, 0), 'mode': (27, 1.2, 1.05, 0),
    'rot': (56, 0.75, 1.0, 0), 'pc': (41, 0.7, 1.1, 0), 'sm': (14, 1.25, 1.08, 0), 'labl': (12.5, 1.3, 1.05, 2.2),
}
_cache = {}


def glyph(cap, wide, wt, rot, ch):
    k = (cap, wide, wt, rot, ch)
    if k not in _cache:
        if ch in 'fgr' or (ch == 'O' and wide == 'wm'):
            _cache[k] = livfont.render_ttf(EXO, {'Weight': 900}, cap * 1.5, ch, 0.22)[0]
        else:
            _cache[k] = livfont.render(cap * 1.5, ch, 0.44, wt, wide, 0, vsk=rot)[0]
    return _cache[k]


class Bar:
    def __init__(s):
        s.big = Image.new('RGB', (int(160 * K), int(720 * K)), WHT)
        s.d = ImageDraw.Draw(s.big)
        s.texts = []   # drawn after the shapes are downsampled

    def poly(s, pts, c):
        s.d.polygon([(x * K, y * K) for x, y in pts], fill=c)

    def rect(s, x0, y0, x1, y1, c):
        s.d.rectangle([x0 * K, y0 * K, x1 * K - 1, y1 * K - 1], fill=c)

    def para(s, x, y, w, h, sl, c):
        s.poly([(x + sl, y), (x + sl + w, y), (x + w, y + h), (x, y + h)], c)

    def disc(s, cx, cy, r, c, outline=None, ow=0):
        s.d.ellipse([(cx - r) * K, (cy - r) * K, (cx + r) * K, (cy + r) * K], fill=c,
                    outline=outline, width=int(ow * K) if outline else 0)

    def line(s, pts, c, w):
        s.d.line([(x * K, y * K) for x, y in pts], fill=c, width=max(1, int(w * K)), joint='curve')

    def text(s, x, base, font, c, t, right=False, rot=0, track=None, cap=None):
        s.texts.append((x, base, font, c, t, right, rot, track, cap))

    def width(s, font, t, track=None, cap=None):
        cp, wide, wt, tr = FONTS[font]
        cp = cap or cp
        tr = tr if track is None else track
        return sum(glyph(cp, wide, wt, 0, ch)[4] + tr * 1.5 for ch in t) / 1.5

    def out(s):
        im = s.big.resize((240, 1080), Image.LANCZOS)
        for x, base, font, c, t, right, rot, track, cap in s.texts:
            cp, wide, wt, tr = FONTS[font]
            cp = cap or cp
            tr = tr if track is None else track
            if right:
                x -= s.width(font, t, track, cap)
            pen = 0.0
            a = math.radians(rot)
            for ch in t:
                _, img, ox, oy, adv = glyph(cp, wide, wt, rot, ch)
                px = x * 1.5 + pen * math.cos(a)
                py = base * 1.5 - pen * math.sin(a)
                if img is not None:
                    im.paste(c, (int(round(px + ox)), int(round(py - oy - img.height))), img)
                pen += adv + tr * 1.5
        return im


# ---------------------------------------------------------------- shared livery pieces
def slashes(b, x, y, n, w, h, sl, gap, c):
    for i in range(n):
        b.para(x + i * gap, y, w, h, sl, c)


def logo(b, y0, cap=36, fcap=44, lead=None):
    lead = lead or cap * 1.5
    b.text(10, y0 + cap, 'logo', BLUE, 'FROG', cap=cap)
    b.text(5, y0 + cap + lead, 'logo', BLUE, 'ZER', cap=cap)
    b.text(5 + b.width('logo', 'ZER', cap=cap), y0 + cap + lead, 'logo', ORG, 'O', cap=cap)
    b.text(2, y0 + cap + lead + fcap * 1.36, 'fpv', ORG, 'FPV', cap=fcap)
    return y0 + cap + lead + fcap * 1.36


def rules_chequer(b, y):
    slashes(b, 7, y, 3, 5, 14, 7, 9, BLUE)
    b.rect(40, y + 4, 160, y + 7, BLUE); b.rect(30, y + 13, 160, y + 15, BLUE)
    for r in range(2):
        for k in range(6):
            if (k + r) % 2 == 0:
                b.para(8 + k * 10 + (1 - r) * 5, y + 30 + r * 12, 10, 12, 5, ORG)
    b.rect(80, y + 35, 156, y + 38, BLUE); b.rect(74, y + 46, 152, y + 49, BLUE)


def arrow(b, x, y, sc=1.0, c=ORG):
    p = [(33, 1), (2, 17), (15, 19), (20, 34)]
    b.poly([(x + px * sc, y + py * sc) for px, py in p], c)


def chevron(b, x, y, sc, c):
    p = [(0, 0), (9, 0), (20, 15), (9, 30), (0, 30), (11, 15)]
    b.poly([(x + px * sc, y + py * sc) for px, py in p], c)


def throttle_panel(b, top_l, top_r, bot, cap=60, label=True):
    """the blue throttle panel: arrow on the top edge, chevrons, big %, THROTTLE"""
    b.poly([(0, top_l), (160, top_r), (160, bot - 40), (140, bot - 14), (0, bot)], BLUE)
    t = D['thr'] / 100
    ax = 4 + t * 118
    ay = top_l - (ax + 12) * ((top_l - top_r) / 160) + 8
    arrow(b, ax, ay)
    for i in range(2):
        chevron(b, 104 + i * 21, top_r + 62, 0.9, WHT if D['thr'] >= (35, 70)[i] else (90, 92, 220))
    base = bot - 52
    b.text(6, base, 'xl', WHT, '%d' % D['thr'], cap=cap)
    b.text(6 + b.width('xl', '%d' % D['thr'], cap=cap) + 10, base - cap + cap * 0.6 + 4, 'pc', WHT, '%', cap=cap * 0.6)
    if label:
        b.text(14, bot - 26, 'lab', WHT, 'THROTTLE')


def gee(b, base, cap=30, pk=True):
    b.text(12, base, 'lg', INK, '%.1f G' % D['g'], cap=cap)
    b.para(5, base + 10, 3.5, 13, 5, BLUE)
    b.rect(14, base + 14, 121, base + 17, BLUE)
    lit = 0 if D['g'] < 1.5 else 1 if D['g'] < 2.5 else 2 if D['g'] < 3.5 else 3
    for i in range(3):
        b.para(126 + i * 10, base + 4, 5, 14, 6, BLUE if i < lit else PALE)
    if pk:
        b.text(150, base - cap + 9, 'lab', GREY, 'PK', right=True, track=1.5)
        b.text(152, base - cap + 26, 'md', BLUE, '%.1f' % D['gpk'], right=True, cap=15)


def motors(b, y, h=23, labels=True):
    for k in range(4):
        x = 6 + k * 36
        if labels:
            b.text(x + 10, y - 9, 'lab', INK, 'M%d' % (k + 1))
        b.para(x, y, 27, h, 9, PALE)
        f = min(1, D['mot'][k] / 31500)
        hh = h * f
        # fill from the bottom, clipped to the slot's lean
        top = y + h - hh
        x_at = lambda yy: x + 9 * (1 - (yy - y) / h)
        b.poly([(x_at(top), top), (x_at(top) + 27, top), (x + 27, y + h), (x, y + h)], ORG)


def stick_box(b, x, y, n, sx, sy, trail, on_blue=False):
    """the stick: a framed square with a quiet grid; the stick an orange puck with a trail"""
    line_c = WHT if on_blue else BLUE
    grid_c = (70, 74, 214) if on_blue else PALE
    if not on_blue:
        b.rect(x, y, x + n, y + n, WHT)
    m = n / 2
    for q in (0.25, 0.75):
        b.rect(x + n * q - 0.5, y + 4, x + n * q + 0.5, y + n - 4, grid_c)
        b.rect(x + 4, y + n * q - 0.5, x + n - 4, y + n * q + 0.5, grid_c)
    b.rect(x + m - 0.75, y + 3, x + m + 0.75, y + n - 3, line_c if on_blue else (150, 154, 230))
    b.rect(x + 3, y + m - 0.75, x + n - 3, y + m + 0.75, line_c if on_blue else (150, 154, 230))
    w = 2.5
    b.rect(x, y, x + n, y + w, line_c); b.rect(x, y + n - w, x + n, y + n, line_c)
    b.rect(x, y, x + w, y + n, line_c); b.rect(x + n - w, y, x + n, y + n, line_c)
    for c in ((x, y), (x + n, y), (x, y + n), (x + n, y + n)):   # orange corner ticks
        cx, cy = c
        dx = 1 if cx == x else -1
        dy = 1 if cy == y else -1
        b.rect(min(cx, cx + dx * 12), min(cy, cy + dy * 3.5), max(cx, cx + dx * 12), max(cy, cy + dy * 3.5), ORG)
        b.rect(min(cx, cx + dx * 3.5), min(cy, cy + dy * 12), max(cx, cx + dx * 3.5), max(cy, cy + dy * 12), ORG)
    r = n / 2 - 10
    pts = [(x + m + tx * r, y + m - ty * r) for ty, tx in trail]
    for k in range(len(pts) - 1):
        a = 1 - k / len(pts)
        col = tuple(int(255 - (255 - o) * a * 0.55) for o in ORG) if not on_blue else tuple(int(o * a + bb * (1 - a)) for o, bb in zip(ORG, BLUE))
        b.line([pts[k], pts[k + 1]], col, 2.2 * a + 0.6)
    px, py = x + m + sx * r, y + m - sy * r
    b.disc(px, py, 7.5, WHT if not on_blue else BLUE)
    b.disc(px, py, 5.5, ORG)


def log(b, y, rows=5, step=22, head=True):
    if head:
        b.text(10, y + 12, 'labl', INK, 'LOG')
        slashes(b, 120, y + 1, 3, 5, 13, 6, 10, ORG)
        b.rect(44, y + 5, 116, y + 7, BLUE)
        y += 22
    for k, (t, ev, val, kind) in enumerate(D['log'][:rows]):
        base = y + 14 + k * step
        b.text(6, base, 'md', GREY, t, cap=11)
        b.para(45, base - 11, 3, 11, 4, ORG if kind in ('trick', 'pb') else BLUE)
        b.text(54, base, 'labl', RED if kind == 'crash' else (ORG if kind == 'pb' else INK), ev, track=1.6)
        if val:
            b.text(154, base, 'md', ORG if kind == 'pb' else BLUE, val, right=True, cap=12)


def cell_block(b, ox, oy, cap=56, slash_xy=(97, 262), band=True, label_xy=None):
    a = math.radians(14)
    lx, ly = label_xy or (ox + 12, oy - cap - 26)
    b.text(lx, ly, 'labl', INK, 'CELL', rot=14, track=2.4)
    s = '%.2f' % D['cell']
    b.text(ox, oy, 'rot', INK, s, rot=14, cap=cap)
    w = b.width('rot', s, cap=cap) + 22
    b.text(ox + w * math.cos(a) - 30 * math.sin(a) * cap / 56, oy - w * math.sin(a) - 30 * math.cos(a) * cap / 56, 'rot', INK, 'V', rot=14, cap=cap * 0.46)
    sx, sy = slash_xy
    for i in range(2):
        x0, y0 = sx - i * 12, sy + i * 22
        b.poly([(x0 + 12, y0 + 28), (x0 + 62, y0 + 6), (x0 + 62, y0 + 20), (x0, y0 + 46)], ORG)


def row(b, base, lab, val, sub, frac, labx=60, rule=True, hot=False):
    b.text(labx, base - 2, 'lab', INK, lab)
    b.text(150, base, 'md', RED if hot else INK, val, right=True, cap=20)
    if sub:
        b.text(labx, base + 17, 'lab', GREY, sub, track=1.2, cap=7.5)
    if rule:
        y = base + 6
        b.rect(labx + 4, y, 150, y + 2.5, PALE)
        b.rect(labx + 4, y, labx + 4 + (146 - labx) * frac, y + 2.5, RED if hot else BLUE)
        b.para(labx - 10, y + 2, 4, 12, 5, BLUE)


def mode_row(b, base, cap=27):
    b.text(16, base, 'mode', INK, D['mode'] if not D['air'] else 'AIR', cap=cap)
    slashes(b, 104, base - 26, 3, 8, 26, 10, 16, ORG)


def footer(b, y, specs=True, gog=True):
    b.text(7, y + 16, 'sm', BLUE, 'fr0g', cap=15)   # placeholder replaced below
    b.texts.pop()
    # fr0gOS: Exo for 'fr0g' + squared OS like the firmware wordmark
    b.text(7, y + 16, 'sm', BLUE, 'fr', cap=15)
    b.text(7 + b.width('sm', 'fr', cap=15), y + 16, 'sm', BLUE, '0', cap=15)
    b.text(7 + b.width('sm', 'fr0', cap=15), y + 16, 'sm', BLUE, 'g', cap=15)
    b.text(7 + b.width('sm', 'fr0g', cap=15), y + 16, 'sm', ORG, 'OS', cap=15)
    slashes(b, 86, y + 3, 3, 3, 13, 5, 6, BLUE)
    b.disc(120, y + 9, 10, (227, 36, 43)); b.poly([(116.5, y + 3.5), (116.5, y + 14.5), (125.5, y + 9)], WHT)
    b.disc(145, y + 9, 10, INK)
    b.poly([(143, y + 4), (144.6, y + 5.2), (140.4, y + 9), (144.6, y + 12.8), (143, y + 14), (137.6, y + 9)], WHT)
    b.poly([(147, y + 4), (152.4, y + 9), (147, y + 14), (145.4, y + 12.8), (149.6, y + 9), (145.4, y + 5.2)], WHT)
    yy = y + 26
    if specs:
        b.rect(6, yy, 154, yy + 1.5, BLUE)
        b.text(8, yy + 18, 'lab', INK, 'MOBULA 6 HDZ', track=1.8)
        b.text(8, yy + 34, 'lab', GREY, 'F411  ELRS 2.4  ECO', track=0.6, cap=7.5)
        yy += 40
    if gog:
        b.text(8, yy + 14, 'lab', GREY, '%s HDZ' % D['ch'], track=1.4, cap=8.5)
        b.text(152, yy + 14, 'md', INK, '%s  %s' % (D['gog'], D['clock']), right=True, cap=11)
        yy += 20
    b.rect(6, yy + 4, 154, yy + 5.5, BLUE)


def timer_panel(b, top=37, bot_l=132, bot_r=100, cap=50, base=None):
    slashes(b, 12, 10, 3, 6, 18, 8, 11, BLUE)
    b.rect(132, 10, 150, 28, ORG)
    b.poly([(18, top), (160, top), (160, bot_r), (0, bot_l), (0, top + 21)], BLUE)
    base = base or top + cap + 14
    b.text(14, base, 'tm', WHT, D['tim'], cap=cap)
    b.text(14 + b.width('tm', D['tim'], cap=cap) + 6, base, 'md', (200, 205, 255), '.%d' % D['tenths'], cap=cap * 0.36)



def stick_head(b, y, which):
    t = 'THR / YAW' if which == 'L' else 'ROLL / PITCH'
    if which == 'L':
        b.text(8, y, 'lab', INK, t, track=2.0)
        b.rect(10 + b.width('lab', t, track=2.0) + 4, y - 5, 154, y - 3, BLUE)
    else:
        b.text(154, y, 'lab', INK, t, right=True, track=2.0)
        b.rect(6, y - 5, 154 - b.width('lab', t, track=2.0) - 10, y - 3, BLUE)


def stick_vals(b, x, y, which, right_align):
    if which == 'L':
        a, av, c, cv = 'THR', '%d' % D['thr'], 'YAW', '%+d' % round(D['yaw'] * 100)
    else:
        a, av, c, cv = 'ROL', '%+d' % round(D['roll'] * 100), 'PIT', '%+d' % round(D['pitch'] * 100)
    b.text(x, y + 14, 'lab', GREY, a)
    b.text(right_align, y + 38, 'md', INK, av, right=True, cap=18)
    b.text(x, y + 62, 'lab', GREY, c)
    b.text(right_align, y + 86, 'md', INK, cv, right=True, cap=18)


# ---------------------------------------------------------------- variant A: "Race Stack" (everything, the 6.0 look kept)
def livery_A():
    L, R = Bar(), Bar()
    yb = logo(L, 2, cap=26, fcap=30, lead=34)
    rules_chequer(L, yb + 8)
    throttle_panel(L, 262, 180, 404, cap=56)
    gee(L, 446, cap=26)
    stick_head(L, 486, 'L')
    stick_box(L, 8, 494, 100, D['yaw'], D['thr_st'], TRAIL_L)
    stick_vals(L, 116, 494, 'L', 154)
    motors(L, 622, h=16)
    footer(L, 650, specs=False, gog=True)
    timer_panel(R, top=34, bot_l=118, bot_r=88, cap=46)
    R.poly([(0, 132), (100, 104), (76, 130), (0, 150)], BLUE)
    cell_block(R, 12, 236, cap=50, slash_xy=(100, 200), label_xy=(22, 176))
    R.poly([(0, 254), (86, 228), (58, 260), (0, 274)], BLUE)
    R.poly([(0, 282), (24, 276), (10, 330), (28, 324), (0, 386)], BLUE)
    row(R, 300, 'LQ', '%d' % D['lq'], '%d DBM' % D['dbm'], D['lq'] / 100, labx=46)
    row(R, 338, 'VID', '%d/8' % D['vid'], D['ch'] + ' HDZ', D['vid'] / 8, labx=46)
    row(R, 376, 'FC', '%d°C' % D['fc'], 'VTX %d°C' % D['vtxt'], D['fc'] / 100, labx=46)
    stick_head(R, 424, 'R')
    stick_box(R, 52, 432, 100, D['roll'], D['pitch'], TRAIL_R)
    stick_vals(R, 6, 432, 'R', 44)
    log(R, 548, rows=4, step=21)
    mode_row(R, 702, cap=26)
    return L.out(), R.out()


def spark(b, x, y, w, h, vals, lo, hi, c, fill=None, peak=None):
    n = len(vals)
    pts = [(x + i * w / (n - 1), y + h - (min(max(v, lo), hi) - lo) / (hi - lo) * h) for i, v in enumerate(vals)]
    if fill:
        b.poly(pts + [(x + w, y + h), (x, y + h)], fill)
    b.line(pts, c, 1.6)
    if peak is not None:
        i = max(range(n), key=lambda k: vals[k])
        b.disc(pts[i][0], pts[i][1], 3.2, ORG)


# ---------------------------------------------------------------- variant B: "Pit Board" (the sticks are the hero)
def livery_B():
    L, R = Bar(), Bar()
    yb = logo(L, 2, cap=28, fcap=34, lead=38)
    rules_chequer(L, yb + 6)
    top_l, top_r, bot = 244, 206, 560
    L.poly([(0, top_l), (160, top_r), (160, bot - 26), (138, bot - 6), (0, bot)], BLUE)
    stick_box(L, 8, 252, 112, D['yaw'], D['thr_st'], TRAIL_L, on_blue=True)
    # the throttle rail rides beside the throttle stick; the arrow points at the stick's height
    x0 = 130
    for i in range(13):
        yy = 252 + i * 112 / 12
        L.rect(x0 + (0 if i % 3 == 0 else 6), yy - 0.8, 150, yy + 0.8, WHT if i % 3 == 0 else (120, 124, 230))
    ty = 252 + 112 * (1 - D['thr'] / 100)
    L.rect(150 - 3, ty, 150, 364, ORG)
    L.poly([(128, ty), (140, ty - 7), (140, ty + 7)], ORG)
    L.text(8, 432, 'xl', WHT, '%d' % D['thr'], cap=54)
    L.text(8 + L.width('xl', '%d' % D['thr'], cap=54) + 10, 432 - 54 + 32 + 4, 'pc', WHT, '%', cap=32)
    for i in range(2):
        chevron(L, 120 + i * 17, 452, 0.7, WHT if D['thr'] >= (35, 70)[i] else (90, 92, 220))
    L.text(12, 458, 'lab', WHT, 'THROTTLE', track=1.8)
    L.text(12, 490, 'lab', (170, 175, 245), 'YAW', track=1.6)
    L.text(90, 492, 'md', WHT, '%+d' % round(D['yaw'] * 100), right=True, cap=15)
    gee(L, 598, cap=26)
    motors(L, 652, h=14, labels=False)
    for k in range(4):
        L.text(8 + k * 36, 646, 'lab', INK, 'M%d' % (k + 1), cap=8)
    footer(L, 676, specs=False, gog=False)
    # right
    timer_panel(R, top=34, bot_l=118, bot_r=88, cap=46)
    R.poly([(0, 132), (100, 104), (76, 130), (0, 150)], BLUE)
    cell_block(R, 12, 236, cap=50, slash_xy=(100, 200), label_xy=(22, 176))
    top_l, top_r, bot = 300, 262, 470
    R.poly([(0, top_l), (160, top_r), (160, bot - 20), (0, bot)], BLUE)
    stick_box(R, 44, 286 + 16, 110, D['roll'], D['pitch'], TRAIL_R, on_blue=True)
    R.text(3, 330, 'lab', (170, 175, 245), 'ROL', track=1.2); R.text(38, 352, 'md', WHT, '%+d' % round(D['roll'] * 100), right=True, cap=15)
    R.text(3, 380, 'lab', (170, 175, 245), 'PIT', track=1.2); R.text(38, 402, 'md', WHT, '%+d' % round(D['pitch'] * 100), right=True, cap=15)
    R.text(154, 444, 'lab', WHT, 'ROLL / PITCH', right=True, track=1.8, cap=8.5)
    row(R, 500, 'LQ', '%d' % D['lq'], '%d DBM' % D['dbm'], D['lq'] / 100, labx=30)
    row(R, 536, 'VID', '%d/8' % D['vid'], D['ch'] + ' HDZ', D['vid'] / 8, labx=30)
    row(R, 572, 'FC', '%d°C' % D['fc'], 'VTX %d°C' % D['vtxt'], D['fc'] / 100, labx=30)
    log(R, 596, rows=3, step=20, head=False)
    mode_row(R, 702, cap=26)
    return L.out(), R.out()


# ---------------------------------------------------------------- variant C: "Telemetry" (everything, histories back)
def chequer(b, x, y, cols, cell, c=ORG):
    for r in range(2):
        for k in range(cols):
            if (k + r) % 2 == 0:
                b.para(x + k * cell + (1 - r) * cell * 0.45, y + r * cell, cell, cell, cell * 0.45, c)


def logo_C(L, v):
    """the top-left mark for the Telemetry layout; it has about 110 units before the throttle panel"""
    if v == 1:   # Stack: FROG / ZERO with an orange FPV tab on the ZERO line
        L.text(10, 34, 'logo', BLUE, 'FROG', cap=30)
        L.text(5, 72, 'logo', BLUE, 'ZER', cap=24)
        zw = L.width('logo', 'ZER', cap=24)
        L.text(5 + zw, 72, 'logo', ORG, 'O', cap=24)
        tx = 5 + zw + L.width('logo', 'O', cap=24) + 4
        L.para(tx, 48, 154 - tx - 8, 24, 8, ORG)
        L.text(tx + 6, 66, 'lab', WHT, 'FPV', cap=11, track=1.2)
        slashes(L, 7, 84, 3, 4, 12, 6, 8, BLUE)
        L.rect(36, 88, 156, 90.5, BLUE)
        chequer(L, 90, 96, 6, 9)
        L.rect(8, 99, 84, 101, BLUE); L.rect(8, 106, 80, 108, BLUE)
    elif v == 2:   # Plate: a blue race plate with FROG ZERO, the FPV strip under it
        L.poly([(10, 6), (160, 6), (150, 56), (0, 56)], BLUE)
        L.text(14, 40, 'logo', WHT, 'FROG ZER', cap=17)
        L.text(14 + L.width('logo', 'FROG ZER', cap=17), 40, 'logo', ORG, 'O', cap=17)
        L.poly([(58, 62), (160, 62), (156, 82), (54, 82)], ORG)
        L.text(68, 79, 'logo', WHT, 'FPV', cap=14)
        slashes(L, 116, 66, 3, 4, 12, 5, 9, WHT)
        chequer(L, 6, 62, 5, 10)
        L.rect(6, 92, 156, 94, BLUE); L.rect(6, 99, 110, 100.5, BLUE)
    elif v == 3:   # Wordmark: FROG big across the bar, ZERO FPV under it
        L.text(6, 48, 'logo', BLUE, 'FROG', cap=37)
        L.text(8, 80, 'logo', BLUE, 'ZER', cap=19)
        zw = L.width('logo', 'ZER', cap=19)
        L.text(8 + zw, 80, 'logo', ORG, 'O', cap=19)
        L.text(8 + zw + L.width('logo', 'O', cap=19) + 10, 80, 'logo', ORG, 'FPV', cap=19)
        slashes(L, 7, 90, 3, 4, 12, 6, 8, BLUE)
        L.rect(36, 94, 156, 96.5, BLUE)
        chequer(L, 100, 102, 5, 9)
    else:   # Original: the 6.0 mark, three lines, smaller
        yb = logo(L, 0, cap=22, fcap=26, lead=29)
        slashes(L, 108, 16, 3, 4, 12, 6, 8, BLUE)
        chequer(L, 104, 40, 5, 9)
        L.rect(100, 68, 156, 70, BLUE); L.rect(96, 76, 156, 78, BLUE)


def brand_top(L):
    """FR0GZERO as one word (the zero slashed and orange), FPV, then the channel handles"""
    x = 6
    for part, c in (('FR', BLUE), ('Ø', ORG), ('GZERO', BLUE)):
        L.text(x, 32, 'logo', c, part, cap=19)
        x += L.width('logo', part, cap=19)
    L.text(8, 56, 'logo', ORG, 'FPV', cap=14)
    fx = 8 + L.width('logo', 'FPV', cap=14) + 8
    slashes(L, fx, 43, 3, 4, 13, 6, 8, BLUE)
    L.rect(fx + 30, 47, 156, 49.5, BLUE); L.rect(fx + 24, 55, 156, 56.5, BLUE)
    # handles: a play mark for the channel, a code mark for the repo
    L.disc(15, 74, 8, (227, 36, 43)); L.poly([(12.2, 69.5), (12.2, 78.5), (19.5, 74)], WHT)
    L.text(29, 79, 'lab', INK, 'FRØGZEROFPV', cap=9.5, track=1.3)
    L.disc(15, 95, 8, INK)
    L.poly([(13.4, 90.8), (14.7, 91.8), (11.2, 95), (14.7, 98.2), (13.4, 99.2), (8.9, 95)], WHT)
    L.poly([(16.6, 90.8), (21.1, 95), (16.6, 99.2), (15.3, 98.2), (18.8, 95), (15.3, 91.8)], WHT)
    L.text(29, 100, 'lab', INK, 'FRØGZERO', cap=9.5, track=1.3)
    chequer(L, 8, 110, 5, 8)


def specs_foot(b, y):
    b.rect(6, y, 154, y + 1.5, BLUE)
    b.text(8, y + 18, 'lab', INK, 'MOBULA 6 HDZ', track=1.8)
    b.text(8, y + 34, 'lab', GREY, 'F411  ELRS 2.4  ECO', track=0.6, cap=7.5)
    b.text(8, y + 52, 'lab', GREY, '%s  GOG' % D['ch'], track=1.4, cap=8.5)
    b.text(152, y + 52, 'md', INK, '%s  %s' % (D['gog'], D['clock']), right=True, cap=11)
    b.rect(6, y + 62, 154, y + 63.5, BLUE)


def livery_C(logo_v=0):
    L, R = Bar(), Bar()
    if logo_v:
        logo_C(L, logo_v)
    else:
        brand_top(L)
    throttle_panel(L, 196, 120, 318, cap=48)
    gee(L, 356, cap=24)
    L.rect(8, 372, 152, 420, (243, 244, 250))
    spark(L, 10, 376, 140, 40, [min(v, 4.6) for v in __import__('common').GTRACE], 0.4, 4.6, BLUE, fill=(214, 217, 247), peak=True)
    L.text(150, 434, 'lab', GREY, 'G TRACE  60S', right=True, track=1.3, cap=7.5)
    stick_head(L, 456, 'L')
    stick_box(L, 8, 464, 96, D['yaw'], D['thr_st'], TRAIL_L)
    stick_vals(L, 112, 462, 'L', 154)
    for k in range(4):
        x, y = 6 + (k % 2) * 78, 576 + (k // 2) * 30
        L.text(x + 2, y + 12, 'lab', GREY, 'M%d' % (k + 1), cap=7)
        L.text(x + 70, y + 13, 'md', INK, '%.1fK' % (D['mot'][k] / 1000), right=True, cap=11)
        L.rect(x + 2, y + 18, x + 70, y + 21, PALE); L.rect(x + 2, y + 18, x + 2 + 68 * D['mot'][k] / 31500, y + 21, ORG)
    specs_foot(L, 644)
    # right
    timer_panel(R, top=30, bot_l=108, bot_r=80, cap=42)
    cell_block(R, 12, 206, cap=44, slash_xy=(104, 168), label_xy=(22, 152))
    R.rect(8, 236, 152, 262, (243, 244, 250))
    spark(R, 10, 238, 140, 22, __import__('common').CTRACE, 3.6, 4.2, BLUE)
    R.text(8, 278, 'lab', GREY, 'DRAW', cap=7.5)
    R.text(8, 298, 'md', INK, '%.1fA' % D['amps'], cap=17)
    R.text(130, 298, 'md', INK, '%d' % D['mah'], right=True, cap=13)
    R.text(154, 298, 'lab', GREY, 'MAH', right=True, cap=7, track=0.8)
    R.poly([(0, 312), (24, 306), (10, 356), (26, 350), (0, 408)], BLUE)
    row(R, 332, 'LQ', '%d' % D['lq'], '%d DBM' % D['dbm'], D['lq'] / 100, labx=38)
    row(R, 368, 'VID', '%d/8' % D['vid'], D['ch'] + ' HDZ', D['vid'] / 8, labx=38)
    row(R, 404, 'FC', '%d°C' % D['fc'], 'VTX %d°C' % D['vtxt'], D['fc'] / 100, labx=38)
    stick_head(R, 446, 'R')
    stick_box(R, 56, 454, 96, D['roll'], D['pitch'], TRAIL_R)
    stick_vals(R, 6, 452, 'R', 46)
    log(R, 562, rows=4, step=20)
    mode_row(R, 704, cap=24)
    return L.out(), R.out()
