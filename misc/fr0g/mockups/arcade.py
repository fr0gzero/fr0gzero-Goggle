"""Arcade (5-1) bar renderer: a Python port of the kit's zero_arcade.c drawing primitives (logical 160x720,
5x7 pixel font, bevelled panels), plus the fused additions (sticks, combat log, histories, specs)."""
import re
from PIL import Image
from common import KIT, DATA, GTRACE, CTRACE, TRAIL_L, TRAIL_R

BG, INK, EDGE, DARK = 0x07080a, 0xfff1d5, 0x474951, 0x303138
GREEN, VIOLET, AMBER, RED, GREY = 0x25f438, 0xba32f9, 0xffba34, 0xff3030, 0x909098
FONT = {}
for code, rows in re.findall(r'\[(\d+)\]=\{([\d,]+)\}', open(KIT + '/src/core/zero_font.inc').read()):
    FONT[int(code)] = [int(v) for v in rows.split(',')]
FACE = Image.open(KIT + '/assets/portraits/frog_000.png').convert('RGBA')


def rgb(c):
    return ((c >> 16) & 255, (c >> 8) & 255, c & 255)


class Bar:
    def __init__(s):
        s.im = Image.new('RGB', (160, 720), rgb(BG))
        s.px = s.im.load()

    def rect(s, x, y, w, h, c):
        x, y, w, h = int(round(x)), int(round(y)), int(round(w)), int(round(h))
        col = rgb(c)
        for j in range(max(0, y), min(720, y + h)):
            for i in range(max(0, x), min(160, x + w)):
                s.px[i, j] = col

    def bevel(s, x, y, w, h, c, d):
        s.rect(x + 6, y, w - 12, h, c); s.rect(x + 3, y + 3, w - 6, h - 6, c); s.rect(x, y + 6, w, h - 12, c)
        s.rect(x + 6, y + d, w - 12, h - 2 * d, BG); s.rect(x + 3 + d, y + 3, w - 6 - 2 * d, h - 6, BG)
        s.rect(x + d, y + 6, w - 2 * d, h - 12, BG)

    def panel(s, y, h, c=EDGE):
        s.rect(0, y, 160, h, BG)
        s.bevel(3, y + 2, 154, h - 4, c, 3)

    def glyph(s, x, y, ch, sx, sy, c, draw=True):
        rows = FONT.get(ord(ch))
        if rows is None:
            return 3 * sx
        a, b = 5, 0
        for i in range(5):
            for r in range(7):
                if rows[r] & (16 >> i):
                    a, b = min(a, i), max(b, i)
        if a > b:
            return 3 * sx
        if draw:
            for i in range(a, b + 1):
                for r in range(7):
                    if rows[r] & (16 >> i):
                        s.rect(x + (i - a) * sx, y + r * sy, sx, sy, c)
        return (b - a + 2) * sx

    def length(s, t, sx):
        w = sum(s.glyph(0, 0, ch, sx, 1, 0, False) for ch in t)
        return w - sx if w else 0

    def label(s, cx, y, maxw, sx, sy, c, t):   # centred, shrinks to fit (the kit's label())
        while sx > 1 and s.length(t, sx) > maxw:
            sx -= 1
        x = cx - s.length(t, sx) // 2
        for ch in t:
            x += s.glyph(x, y, ch, sx, sy, c)

    def text(s, x, y, sx, sy, c, t, right=False):
        if right:
            x -= s.length(t, sx)
        for ch in t:
            x += s.glyph(x, y, ch, sx, sy, c)
        return x

    # ---- kit elements
    def portrait(s, y, crop=150):
        f = FACE.crop((0, 0, 144, crop))
        s.im.paste(f, (8, y + 18), f)

    def flag(s, x, y):
        for j in range(3):
            for i in range(5):
                if (i + j) % 2 == 0:
                    s.rect(x + i * 4 + (2 - j), y + j * 4, 4, 4, 0xb0b0b0)

    def cell(s, x, y, level, c):
        s.rect(x + 2, y, 32, 22, INK); s.rect(x, y + 2, 36, 18, INK); s.rect(x + 36, y + 7, 3, 8, INK)
        s.rect(x + 2, y + 2, 32, 18, BG)
        w = max(0, min(28, (level * 28 + 50) // 100))
        s.rect(x + 4, y + 4, w, 14, c)
        if w > 4:
            s.rect(x + 5, y + 5, 2, 3, INK)

    def cell_small(s, x, y, level, c):   # 3/4 size battery
        s.rect(x + 1, y, 24, 16, INK); s.rect(x, y + 1, 26, 14, INK); s.rect(x + 26, y + 5, 2, 6, INK)
        s.rect(x + 2, y + 2, 22, 12, BG)
        w = max(0, min(20, (level * 20 + 50) // 100))
        s.rect(x + 3, y + 3, w, 10, c)

    def cpu(s, x, y, n=28):
        s.rect(x, y, n, n, INK); s.rect(x + 3, y + 3, n - 6, n - 6, BG)
        for i in range(5, n, 6):
            s.rect(x + i, y - 4, 2, 5, INK); s.rect(x + i, y + n - 1, 2, 5, INK)
            s.rect(x - 4, y + i, 5, 2, INK); s.rect(x + n - 1, y + i, 5, 2, INK)

    def bars4(s, x, y, lq, c, h=32, w=5, gap=2):   # signal bars without the tower
        for i in range(4):
            bh = 8 + i * (h - 8) // 3
            s.rect(x + i * (w + gap), y + h - bh, w, bh, c if lq > i * 25 else DARK)

    def chip(s, x, y, w, h, c, t, sx=3, sy=3, on=True):
        s.bevel(x, y, w, h, c if on else EDGE, 2)
        s.label(x + w // 2, y + (h - 7 * sy) // 2, w - 8, sx, sy, c if on else 0x92939b, t)

    # ---- fused additions, drawn in the kit's language
    def gimbal(s, x, y, n, sx, sy, trail, c=GREEN):
        """a stick box: dark grid, centre cross, the stick as a lit pixel block with a fading trail"""
        s.rect(x, y, n, n, INK); s.rect(x + 2, y + 2, n - 4, n - 4, BG)
        m = n // 2
        for k in range(4, n - 4, 6):
            s.rect(x + k, y + m, 3, 1, DARK); s.rect(x + m, y + k, 1, 3, DARK)
        for q in (n // 4, 3 * n // 4):
            s.rect(x + q, y + 4, 1, 2, DARK); s.rect(x + q, y + n - 6, 1, 2, DARK)
            s.rect(x + 4, y + q, 2, 1, DARK); s.rect(x + n - 6, y + q, 2, 1, DARK)
        r = (n - 16) / 2
        for k, (ty, tx) in enumerate(reversed(trail)):
            a = (k + 1) / (len(trail) + 1)
            cc = tuple(int(BGc + (Cc - BGc) * a * 0.6) for BGc, Cc in zip(rgb(BG), rgb(c)))
            px, py = x + m + tx * r, y + m - ty * r
            s.rect(px - 1, py - 1, 3, 3, (cc[0] << 16) | (cc[1] << 8) | cc[2])
        px, py = x + m + sx * r, y + m - sy * r
        s.rect(px - 5, py - 5, 10, 10, c); s.rect(px - 3, py - 3, 6, 6, INK); s.rect(px - 2, py - 2, 4, 4, c)

    def trace(s, x, y, w, h, vals, lo, hi, c, fill=False):
        s.rect(x, y, w, h, 0x101116)
        for k in range(0, w, 8):
            s.rect(x + k, y + h // 2, 3, 1, DARK)
        n = len(vals)
        prev = None
        for i in range(w):
            v = vals[int(i * (n - 1) / max(1, w - 1))]
            yy = y + h - 2 - int((min(max(v, lo), hi) - lo) / (hi - lo) * (h - 4))
            if fill:
                s.rect(x + i, yy, 1, y + h - yy, 0x3a1450 if c == VIOLET else 0x0d3a14)
            if prev is not None:
                a, b = sorted((prev, yy))
                s.rect(x + i, a, 1, b - a + 1, c)
            else:
                s.rect(x + i, yy, 1, 1, c)
            prev = yy

    def out(s):
        return s.im.resize((240, 1080), Image.NEAREST)


D = DATA


def motors(b, y, h, rows=4):
    b.panel(y, h)
    b.text(14, y + 11, 1, 2, INK, 'MOTOR RPM'); b.flag(125, y + 11)
    step = (h - 36) // 4
    for i in range(4):
        cy = y + 32 + i * step
        b.text(14, cy, 1, 2, GREY, 'M%d' % (i + 1)); b.text(80, cy - 1, 1, 2, INK, '%d' % D['mot'][i], right=True)
        for j in range(8):
            b.rect(86 + j * 8, cy, 7, 13, GREEN if j * 45000 < D['mot'][i] * 8 else DARK)


def logline(b, x, y, w, e, sx=1, sy=2, t_sx=1):
    t, ev, val, kind = e
    b.text(x, y, t_sx, sy, GREY, t)
    c = VIOLET if kind == 'pb' else GREEN if kind == 'on' else INK
    x2 = x + 30
    x2 = b.text(x2, y, sx, sy, c, ev)
    if val:
        b.text(x + w, y, sx, sy, AMBER if kind == 'pb' else GREEN, val, right=True)


# ---------------------------------------------------------------- variant A: "Cabinet" (everything, balanced)
def arcade_A():
    L, R = Bar(), Bar()
    # left: face, compact labelled throttle, G, THR/YAW stick, motors 2x2, specs
    L.panel(0, 176, 0x33814b if not D['armed'] else EDGE); L.portrait(0)
    y = 176; L.panel(y, 78)
    L.text(14, y + 13, 1, 2, INK, 'THROTTLE'); L.text(147, y + 9, 3, 3, INK, '%d%%' % D['thr'], right=True)
    for i in range(12):
        L.rect(14 + i * 11, y + 40, 9, 22, GREEN if i * 100 + 50 < D['thr'] * 12 else DARK)
    y = 254; L.panel(y, 74)
    L.text(14, y + 14, 3, 3, VIOLET, 'G'); L.text(108, y + 14, 3, 3, INK, '%.1fG' % D['g'], right=True)
    L.text(145, y + 13, 1, 1, GREY, 'PK', right=True); L.text(145, y + 23, 1, 2, VIOLET, '%.1f' % D['gpk'], right=True)
    for i in range(10):
        L.rect(14 + 13 * i, y + 46, 11, 12, VIOLET if i * 5 + 2 < D['g'] * 10 else DARK)
    y = 328; L.panel(y, 172)
    L.text(14, y + 12, 1, 2, INK, 'STICK'); L.text(147, y + 12, 1, 2, GREY, 'THR/YAW', right=True)
    L.gimbal(30, y + 32, 100, D['yaw'], D['thr_st'], TRAIL_L)
    L.text(14, y + 142, 1, 2, GREY, 'THR'); L.text(72, y + 142, 2, 2, INK, '%d' % D['thr'], right=True)
    L.text(86, y + 142, 1, 2, GREY, 'YAW'); L.text(147, y + 142, 2, 2, INK, '%+d' % round(D['yaw'] * 100), right=True)
    motors(L, 500, 138)
    y = 638; L.panel(y, 82)
    L.flag(13, y + 14); L.label(92, y + 14, 96, 1, 2, INK, 'MOBULA 8 HDZ')
    L.label(80, y + 36, 136, 1, 2, GREY, 'F411  ELRS 2.4  ECO')
    L.label(80, y + 56, 136, 1, 2, GREY, '%s  GOG %s  %s' % (D['ch'], D['gog'], D['clock']))
    # right: brand+timer, pack (+draw), link (no tower), temps, ROLL/PITCH stick, log, mode
    y = 0; R.panel(y, 112)
    R.flag(13, y + 14); R.flag(125, y + 14); R.label(80, y + 11, 86, 2, 2, GREEN, 'fr0gOS')
    R.rect(18, y + 40, 10, 8, RED); R.rect(20, y + 38, 6, 12, RED); R.text(34, y + 38, 2, 2, RED, 'REC')
    R.text(146, y + 38, 1, 2, GREY, '.%d' % D['tenths'], right=True)
    R.label(80, y + 58, 136, 6, 6, INK, D['tim'])
    y = 112; R.panel(y, 108)
    for i in range(4):
        R.cell_small(13, y + 12 + i * 22, 100 if i else 40, GREEN)
    R.text(147, y + 13, 3, 3, INK, '%.2fV' % D['cell'], right=True)
    R.rect(50, y + 40, 97, 2, INK)
    R.text(147, y + 50, 2, 2, INK, '%.1fA' % D['amps'], right=True)
    R.text(110, y + 74, 2, 3, INK, '%d' % D['mah'], right=True); R.text(147, y + 80, 1, 2, INK, 'mAh', right=True)
    y = 220; R.panel(y, 86)
    R.bars4(14, y + 12, D['lq'], GREEN, h=30)
    R.text(147, y + 11, 2, 3, INK, 'LQ %d' % D['lq'], right=True)
    R.text(147, y + 35, 1, 2, GREY, '%ddBm' % D['dbm'], right=True)
    R.rect(14, y + 51, 133, 2, DARK)
    R.text(14, y + 60, 2, 2, INK, 'VIDEO'); R.text(147, y + 60, 2, 2, INK, '%d/8' % D['vid'], right=True)
    y = 306; R.panel(y, 50)
    R.cpu(17, y + 14, 22); R.text(48, y + 17, 2, 2, INK, 'FC %d' % D['fc']); R.text(147, y + 18, 1, 2, GREY, 'VTX %d' % D['vtxt'], right=True)
    y = 356; R.panel(y, 156)
    R.text(14, y + 12, 1, 2, INK, 'STICK'); R.text(147, y + 12, 1, 2, GREY, 'ROLL/PITCH', right=True)
    R.gimbal(36, y + 30, 88, D['roll'], D['pitch'], TRAIL_R)
    R.text(14, y + 126, 1, 2, GREY, 'ROL'); R.text(72, y + 126, 2, 2, INK, '%+d' % round(D['roll'] * 100), right=True)
    R.text(86, y + 126, 1, 2, GREY, 'PIT'); R.text(147, y + 126, 2, 2, INK, '%+d' % round(D['pitch'] * 100), right=True)
    y = 512; R.panel(y, 116)
    R.text(14, y + 12, 1, 2, INK, 'LOG'); R.flag(125, y + 12)
    for k, e in enumerate(D['log'][:4]):
        logline(R, 14, y + 32 + k * 18, 133, e)
    y = 628; R.panel(y, 92)
    R.chip(11, y + 12, 83, 44, GREEN, D['mode']); R.chip(99, y + 12, 50, 44, GREEN, 'AIR', 2, 3, D['air'])
    R.label(80, y + 64, 130, 2, 2, INK, 'FROG ZERO'); R.label(80, y + 81, 45, 1, 1, GREEN, 'FPV')
    return L.out(), R.out()


def head_timer(R, y, h, sy=6):
    R.panel(y, h)
    R.flag(13, y + 14); R.flag(125, y + 14); R.label(80, y + 11, 86, 2, 2, GREEN, 'fr0gOS')
    R.rect(18, y + 40, 10, 8, RED); R.rect(20, y + 38, 6, 12, RED); R.text(34, y + 38, 2, 2, RED, 'REC')
    R.text(146, y + 38, 1, 2, GREY, '.%d' % D['tenths'], right=True)
    R.label(80, y + 58, 136, 6, sy, INK, D['tim'])


def pack(R, y, h, trend=False):
    R.panel(y, h)
    for i in range(4):
        R.cell_small(13, y + 12 + i * 22, 100 if i else 40, GREEN)
    R.text(147, y + 13, 3, 3, INK, '%.2fV' % D['cell'], right=True)
    R.rect(50, y + 40, 97, 2, INK)
    R.text(147, y + 50, 2, 2, INK, '%.1fA' % D['amps'], right=True)
    R.text(110, y + 74, 2, 3, INK, '%d' % D['mah'], right=True); R.text(147, y + 80, 1, 2, INK, 'mAh', right=True)
    if trend:
        R.trace(13, y + 106, 134, 20, CTRACE, 3.6, 4.2, GREEN)


def link(R, y, h, temps=False, hist=False):
    R.panel(y, h)
    R.bars4(14, y + 12, D['lq'], GREEN, h=30)
    R.text(147, y + 11, 2, 3, INK, 'LQ %d' % D['lq'], right=True)
    R.text(147, y + 35, 1, 2, GREY, '%ddBm' % D['dbm'], right=True)
    R.rect(14, y + 51, 133, 2, DARK)
    R.text(14, y + 60, 2, 2, INK, 'VIDEO'); R.text(147, y + 60, 2, 2, INK, '%d/8' % D['vid'], right=True)
    yy = y + 82
    if hist:
        for k in range(32):
            v = 100 if k not in (19, 20) else 70
            R.rect(14 + k * 4 + 1, yy + 12 - v // 10, 3, v // 10, GREEN if v > 80 else AMBER)
        yy += 18
    if temps:
        R.rect(14, yy - 2, 133, 2, DARK)
        R.cpu(17, yy + 8, 18); R.text(46, yy + 9, 2, 2, INK, 'FC %d' % D['fc']); R.text(147, yy + 10, 1, 2, GREY, 'VTX %d' % D['vtxt'], right=True)


def stickp(b, y, h, n, which, thr_bar=False):
    b.panel(y, h)
    lab = 'THR/YAW' if which == 'L' else 'ROLL/PITCH'
    b.text(14, y + 12, 1, 2, INK, 'STICK'); b.text(147, y + 12, 1, 2, GREY, lab, right=True)
    gx = 30 if not thr_bar else 16
    if which == 'L':
        b.gimbal(gx if thr_bar else (160 - n) // 2, y + 32, n, D['yaw'], D['thr_st'], TRAIL_L)
        a, av, c, cv = 'THR', '%d' % D['thr'], 'YAW', '%+d' % round(D['yaw'] * 100)
    else:
        b.gimbal((160 - n) // 2, y + 32, n, D['roll'], D['pitch'], TRAIL_R)
        a, av, c, cv = 'ROL', '%+d' % round(D['roll'] * 100), 'PIT', '%+d' % round(D['pitch'] * 100)
    if thr_bar:   # the throttle stack rides beside the stick it belongs to
        x = gx + n + 10
        for i in range(12):
            b.rect(x, y + 32 + n - (i + 1) * n // 12 + 1, 147 - x, n // 12 - 2, GREEN if i * 100 + 50 < D['thr'] * 12 else DARK)
        b.label(80, y + 40 + n, 136, 5, 4, INK, '%d%%' % D['thr'])
        b.label(80, y + 72 + n, 136, 2, 2, GREY, 'THROTTLE')
        b.text(14, y + h - 22, 1, 2, GREY, 'YAW'); b.text(147, y + h - 22, 2, 2, INK, cv, right=True)
    else:
        yy = y + 42 + n
        b.text(14, yy, 1, 2, GREY, a); b.text(72, yy, 2, 2, INK, av, right=True)
        b.text(86, yy, 1, 2, GREY, c); b.text(147, yy, 2, 2, INK, cv, right=True)


def logp(R, y, h, n=4):
    R.panel(y, h)
    R.text(14, y + 12, 1, 2, INK, 'LOG'); R.flag(125, y + 12)
    for k, e in enumerate(D['log'][:n]):
        logline(R, 14, y + 32 + k * 18, 133, e)


def brand(R, y):
    # FR0GZERO as one word, the zero lit green so it reads as a zero; FPV after it
    parts = [('FR', INK, 2), ('0', GREEN, 2), ('GZERO', INK, 2), (' FPV', GREEN, 1)]
    w = sum(R.length(t, sx) + sx for t, c, sx in parts) - 1
    x = 80 - w // 2
    for t, c, sx in parts:
        x = R.text(x, y, sx, 2, c, t) + sx


def modep(R, y, h):
    R.panel(y, h)
    ch = 44 if h >= 88 else 38
    R.chip(11, y + 12, 83, ch, GREEN, D['mode']); R.chip(99, y + 12, 50, ch, GREEN, 'AIR', 2, 3, D['air'])
    if h >= 88:
        R.label(80, y + 64, 130, 2, 2, INK, 'FROG ZERO'); R.label(80, y + 81, 45, 1, 1, GREEN, 'FPV')
    else:
        brand(R, y + 55)


def gpanel(L, y, h, tr=False):
    L.panel(y, h)
    L.text(14, y + 14, 3, 3, VIOLET, 'G'); L.text(108, y + 14, 3, 3, INK, '%.1fG' % D['g'], right=True)
    L.text(145, y + 13, 1, 1, GREY, 'PK', right=True); L.text(145, y + 23, 1, 2, VIOLET, '%.1f' % D['gpk'], right=True)
    for i in range(10):
        L.rect(14 + 13 * i, y + 46, 11, 12, VIOLET if i * 5 + 2 < D['g'] * 10 else DARK)
    if tr:
        L.trace(14, y + 66, 132, h - 78, GTRACE, 0.5, 3.0, VIOLET, fill=True)


def specs(L, y, h, vtx=False):
    L.panel(y, h)
    L.flag(13, y + 14); L.label(92, y + 14, 96, 1, 2, INK, 'MOBULA 8 HDZ')
    L.label(80, y + 34, 136, 1, 2, GREY, 'F411  ELRS 2.4  ECO')
    if vtx:
        L.label(80, y + 52, 136, 1, 2, GREY, 'VTX %s  %s' % (D['vtx'], D['ch']))
        L.label(80, y + 70, 136, 1, 2, GREY, 'GOG %s   %s' % (D['gog'], D['clock']))
    else:
        L.label(80, y + 54, 136, 1, 2, GREY, '%s  GOG %s  %s' % (D['ch'], D['gog'], D['clock']))


def arcade_B():
    """'Pilot': the sticks are the hero; the throttle stack rides beside the throttle stick"""
    L, R = Bar(), Bar()
    L.panel(0, 176); L.portrait(0)
    stickp(L, 176, 256, 104, 'L', thr_bar=True)
    gpanel(L, 432, 72)
    motors(L, 504, 132)
    specs(L, 636, 84)
    head_timer(R, 0, 112)
    pack(R, 112, 108)
    link(R, 220, 118, temps=True)
    stickp(R, 338, 196, 126, 'R')
    logp(R, 534, 112, 4)
    modep(R, 646, 74)
    return L.out(), R.out()


def arcade_C():
    """'Max': everything, with the histories back (G trace, cell trend, link history)"""
    L, R = Bar(), Bar()
    L.panel(0, 150); L.portrait(-8, crop=140)
    L.rect(0, 0, 160, 3, BG); L.panel(0, 150)
    L.portrait(-6, crop=134)
    y = 150; L.panel(y, 70)
    L.text(14, y + 12, 1, 2, INK, 'THROTTLE'); L.text(147, y + 8, 3, 3, INK, '%d%%' % D['thr'], right=True)
    for i in range(12):
        L.rect(14 + i * 11, y + 38, 9, 18, GREEN if i * 100 + 50 < D['thr'] * 12 else DARK)
    gpanel(L, 220, 110, tr=True)
    stickp(L, 330, 150, 86, 'L')
    motors(L, 480, 132)
    specs(L, 612, 108, vtx=True)
    head_timer(R, 0, 110)
    pack(R, 110, 136, trend=True)
    link(R, 246, 136, temps=True, hist=True)
    stickp(R, 382, 150, 86, 'R')
    logp(R, 532, 112, 4)
    modep(R, 644, 76)
    return L.out(), R.out()
