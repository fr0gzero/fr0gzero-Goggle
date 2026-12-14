#!/usr/bin/env python3
"""fr0gOS 6.0 "Livery" type (4-2): a squared racing italic drawn from Tom's mock-up, glyph by glyph.

Every glyph is built from straight strokes with rounded outer corners on a 16-unit cap height, sheared to the
mock-up's lean, rendered 8x oversampled and written out as an LVGL 8 bitmap font (bpp 4, sparse cmap).

usage: livfont.py <cap_px> <name> <out.c|out.png> --chars "0123456789" [--sh 0.36] [--wt 1.0] [--track 1.2]
                  [--rot 8] [--wide 1.0]
  wt    stroke weight multiplier (1 = the mock-up's big numerals)
  wide  width multiplier (the small readouts are a little more extended)
  rot   degrees anticlockwise, for the CELL readout that climbs to the right
"""
import argparse, math
from PIL import Image, ImageDraw

H = 16.0   # cap height in design units


def rrect(x0, y0, x1, y1, r):
    """rounded rectangle polygon; r is one radius or (tl, tr, br, bl)"""
    if not isinstance(r, (tuple, list)):
        r = (r, r, r, r)
    tl, tr, br, bl = [max(0.0, min(v, (x1 - x0) / 2, (y1 - y0) / 2)) for v in r]
    pts = []

    def arc(cx, cy, rad, a0, a1):
        if rad <= 0.01:
            pts.append((cx, cy)); return
        for i in range(9):
            a = math.radians(a0 + (a1 - a0) * i / 8)
            pts.append((cx + rad * math.cos(a), cy + rad * math.sin(a)))
    arc(x0 + tl, y0 + tl, tl, 180, 270) if tl > 0.01 else pts.append((x0, y0))
    arc(x1 - tr, y0 + tr, tr, 270, 360) if tr > 0.01 else pts.append((x1, y0))
    arc(x1 - br, y1 - br, br, 0, 90) if br > 0.01 else pts.append((x1, y1))
    arc(x0 + bl, y1 - bl, bl, 90, 180) if bl > 0.01 else pts.append((x0, y1))
    return pts


class G:
    """a glyph: paint (+) and erase (-) operations on polygons, in design units (y down, baseline at H)"""
    def __init__(s, w, adv=None):
        s.w, s.ops, s.adv = w, [], adv if adv is not None else w + 1.3

    def add(s, pts):
        s.ops.append((1, pts)); return s

    def cut(s, pts):
        s.ops.append((0, pts)); return s


def glyphs(wt, wide):
    T = 3.1 * wt          # vertical stem
    h = 2.8 * wt          # horizontal bar
    R = 2.6               # outer corner
    r = 0.45              # inner corner
    W = 10.6 * wide       # digit width
    m = H / 2
    g = {}

    def box(w=W):
        return rrect(0, 0, w, H, R)

    # ---- digits
    g['0'] = G(W).add(box()).cut(rrect(T, h, W - T, H - h, r))
    g['8'] = G(W).add(box()).cut(rrect(T + 0.15, h, W - T - 0.15, m - h / 2, r)).cut(rrect(T, m + h / 2, W - T, H - h, r))
    g['6'] = (G(W).add(rrect(0, 0, W, H, (R, 0.5, R, R))).cut(rrect(T, m + h / 2 - 0.3, W - T, H - h, r))
              .cut([(T, h), (W + 1, h), (W + 1, m + h / 2 - 0.3 - h), (T, m + h / 2 - 0.3 - h)]))
    g['9'] = (G(W).add(rrect(0, 0, W, H, (R, R, R, 0.5))).cut(rrect(T, h, W - T, m - h / 2 + 0.3, r))
              .cut([(-1, m - h / 2 + 0.3 + h), (W - T, m - h / 2 + 0.3 + h), (W - T, H - h), (-1, H - h)]))
    g['3'] = (G(W).add(rrect(0, 0, W, H, (0.5, R, R, 0.5))).cut([(-1, h), (W - T, h), (W - T, m - h / 2), (-1, m - h / 2)])
              .cut([(-1, m + h / 2), (W - T, m + h / 2), (W - T, H - h), (-1, H - h)])
              .cut([(-1, m - h / 2 - 0.1), (W * 0.30, m - h / 2 - 0.1), (W * 0.30, m + h / 2 + 0.1), (-1, m + h / 2 + 0.1)]))
    g['5'] = (G(W).add(rrect(0, 0, W, H, (R, 0.5, R, 0.5))).cut([(T, h), (W + 1, h), (W + 1, m - h / 2), (T, m - h / 2)])
              .cut([(-1, m + h / 2), (W - T, m + h / 2), (W - T, H - h), (-1, H - h)]))
    g['2'] = (G(W).add(rrect(0, 0, W, h, (0.5, R, 0, 0.5))).add(rrect(W - T, 0, W, H * 0.42, (0, R, R, 0)))
              .add([(W - T, H * 0.30), (W, H * 0.40), (T * 1.25, H - h + 0.05), (0, H - h + 0.05)])
              .add(rrect(0, H - h, W, H, (0.3, 0, 0.5, 0.5))))
    g['7'] = (G(W).add(rrect(0, 0, W, h, (0.5, R, 0.0, 0.5)))
              .add([(W - T * 1.05, h - 0.2), (W, h - 0.2), (W, h + 1.2), (W * 0.18 + T * 1.05, H), (W * 0.18, H)]))
    g['4'] = (G(W).add(rrect(W * 0.52, 0, W * 0.52 + T, H, 0.5))
              .add([(W * 0.40, 0), (W * 0.40 + T * 1.1, 0), (T * 0.95, H * 0.62), (0, H * 0.62)])
              .add(rrect(0, H * 0.62, W, H * 0.62 + h, (0.5, 0.5, 0.5, 0.5))))
    w1 = W * 0.82
    g['1'] = (G(w1).add(rrect(w1 * 0.40, 0, w1 * 0.40 + T, H, (0.5, 0.5, 0, 0)))
              .add([(w1 * 0.40 + 0.2, 0), (w1 * 0.40 + 0.2, h * 1.35), (0.2, h * 1.75), (0.6, h * 0.55)])
              .add(rrect(w1 * 0.05, H - h * 0.85, w1 * 0.95, H, 0.45)))
    # ---- marks
    g[':'] = G(h * 1.15 + 1.2, h * 1.15 + 2.6).add(rrect(0.6, H * 0.22, 0.6 + h * 1.15, H * 0.22 + h * 1.05, 0.5)) \
        .add(rrect(0.6, H - h * 1.05, 0.6 + h * 1.15, H, 0.5))
    g['.'] = G(h * 1.15 + 1.2, h * 1.15 + 2.2).add(rrect(0.4, H - h * 1.05, 0.4 + h * 1.15, H, 0.5))
    pw, ph, pt = W * 0.40, H * 0.30, T * 0.75
    pc = G(W * 0.98)
    pc.add(rrect(0, 0, pw, ph, 1.0)).cut(rrect(pt, ph * 0.28, pw - pt, ph * 0.72, 0.3))
    pc.add(rrect(W * 0.98 - pw, H - ph, W * 0.98, H, 1.0)).cut(rrect(W * 0.98 - pw + pt, H - ph * 0.72, W * 0.98 - pt, H - ph * 0.28, 0.3))
    pc.add([(W * 0.98 - T * 0.8, 0), (W * 0.98, 0), (T * 0.8, H), (0, H)])
    g['%'] = pc
    g['/'] = G(W * 0.62).add([(W * 0.62 - T * 0.9, 0), (W * 0.62, 0), (T * 0.9, H), (0, H)])
    dw = W * 0.42
    g['°'] = G(dw, dw + 0.8).add(rrect(0, 0, dw, dw * 1.05, 1.2)).cut(rrect(T * 0.62, h * 0.62, dw - T * 0.62, dw * 1.05 - h * 0.62, 0.3))
    g['-'] = G(W * 0.62).add(rrect(0, m - h / 2, W * 0.62, m + h / 2, 0.4))
    g[' '] = G(W * 0.42)
    # ---- letters (same strokes; a little wider)
    L = W * 1.06
    g['C'] = G(L).add(rrect(0, 0, L, H, (R, 0.5, 0.5, R))).cut(rrect(T, h, L + 1, H - h, (r, 0, 0, r)))
    g['O'] = G(L).add(rrect(0, 0, L, H, R)).cut(rrect(T, h, L - T, H - h, r))
    g['G'] = (G(L).add(rrect(0, 0, L, H, (R, 0.5, R, R))).cut(rrect(T, h, L - T, H - h, r))
              .cut([(L - T - 0.2, h), (L + 1, h), (L + 1, m - h * 0.2), (L - T - 0.2, m - h * 0.2)])
              .add(rrect(L * 0.48, m - h * 0.2, L, m - h * 0.2 + h * 0.9, 0.3)))
    g['E'] = (G(L * 0.92).add(rrect(0, 0, T, H, (R, 0, 0, R))).add(rrect(0, 0, L * 0.92, h, (R, 0.5, 0.5, 0)))
              .add(rrect(0, m - h / 2, L * 0.80, m + h / 2, (0, 0.5, 0.5, 0))).add(rrect(0, H - h, L * 0.92, H, (0, 0.5, 0.5, R))))
    g['F'] = (G(L * 0.92).add(rrect(0, 0, T, H, (R, 0, 0.5, 0.5))).add(rrect(0, 0, L * 0.92, h, (R, 0.5, 0.5, 0)))
              .add(rrect(0, m - h / 2, L * 0.80, m + h / 2, (0, 0.5, 0.5, 0))))
    pb = H * 0.60
    g['P'] = (G(L).add(rrect(0, 0, L, pb, (R, R, R, 0))).cut(rrect(T, h, L - T, pb - h, r)).add(rrect(0, 0, T, H, (R, 0, 0.5, 0.5))))
    g['R'] = (G(L).add(rrect(0, 0, L, pb, (R, R, R, 0))).cut(rrect(T, h, L - T, pb - h, r)).add(rrect(0, 0, T, H, (R, 0, 0.5, 0.5)))
              .cut([(L * 0.40, pb - 0.01), (L + 1, pb - 0.01), (L + 1, H + 1), (L * 0.40, H + 1)])
              .add([(L * 0.36, pb - h), (L * 0.36 + T * 1.15, pb - h), (L, H), (L - T * 1.15, H)]))
    g['Z'] = (G(L).add(rrect(0, 0, L, h, (0.5, 0.5, 0, 0.5))).add(rrect(0, H - h, L, H, (0, 0.5, 0.5, 0.5)))
              .add([(L - T * 1.25, h - 0.1), (L, h - 0.1), (T * 1.25, H - h + 0.1), (0, H - h + 0.1)]))
    g['V'] = (G(L).add([(0, 0), (T * 1.05, 0), (L / 2 + T * 0.15, H - h * 1.6), (L - T * 1.05, 0), (L, 0), (L / 2 + T * 0.75, H), (L / 2 - T * 0.75, H)]))
    g['A'] = (G(L).add(rrect(0, 0, L, H, (R, R, 0.5, 0.5))).cut(rrect(T, h, L - T, m - h / 2, r))
              .cut([(T, m + h / 2), (L - T, m + h / 2), (L - T, H + 1), (T, H + 1)]))
    g['H'] = (G(L).add(rrect(0, 0, T, H, 0.5)).add(rrect(L - T, 0, L, H, 0.5)).add(rrect(0, m - h / 2, L, m + h / 2, 0)))
    g['I'] = G(T + 0.4).add(rrect(0.2, 0, T + 0.2, H, 0.5))
    g['L'] = G(L * 0.88).add(rrect(0, 0, T, H, (0.5, 0.5, 0, R))).add(rrect(0, H - h, L * 0.88, H, (0, 0.5, 0.5, R)))
    g['N'] = (G(L).add(rrect(0, 0, L, H, (R, R, 0.5, 0.5))).cut([(T, h), (L - T, h), (L - T, H + 1), (T, H + 1)]))
    g['S'] = g['5'].__class__(L)
    for op, pts in g['5'].ops:
        g['S'].ops.append((op, [(x * L / W, y) for x, y in pts]))
    g['T'] = G(L).add(rrect(0, 0, L, h, (0.5, 0.5, 0.5, 0.5))).add(rrect(L / 2 - T / 2, 0, L / 2 + T / 2, H, 0.5))
    g['D'] = G(L).add(rrect(0, 0, L, H, (0.5, R, R, 0.5))).cut(rrect(T, h, L - T, H - h, r))
    g['K'] = (G(L).add(rrect(0, 0, T, H, (0.6, 0.5, 0.5, 0.6)))
              .add([(T * 0.7, m - h * 0.55), (L - T * 1.2, 0), (L, 0), (T * 0.7 + T * 1.2, m + h * 0.45)])
              .add([(T * 0.7 + 0.3, m - h * 0.45), (T * 0.7 + T * 1.2, m - h * 0.45), (L, H), (L - T * 1.2, H)]))
    M = L * 1.25
    g['M'] = (G(M).add(rrect(0, 0, T, H, (0.6, 0, 0.5, 0.5))).add(rrect(M - T, 0, M, H, (0, 0.6, 0.5, 0.5)))
              .add([(0, 0), (T * 1.1, 0), (M / 2 + T * 0.45, H * 0.62), (M / 2 - T * 0.45, H * 0.62 + h * 0.2)])
              .add([(M - T * 1.1, 0), (M, 0), (M / 2 + T * 0.45, H * 0.62 + h * 0.2), (M / 2 - T * 0.45, H * 0.62)]))
    g['U'] = G(L).add(rrect(0, 0, L, H, (0.5, 0.5, R, R))).cut([(T, -1), (L - T, -1), (L - T, H - h), (T, H - h)])
    g['W'] = (G(L * 1.25).add(rrect(0, 0, L * 1.25, H, (0.5, 0.5, R, R))).cut([(T, -1), (L * 0.625 - T * 0.4, -1), (L * 0.625 - T * 0.4, H - h), (T, H - h)])
              .cut([(L * 0.625 + T * 0.4, -1), (L * 1.25 - T, -1), (L * 1.25 - T, H - h), (L * 0.625 + T * 0.4, H - h)]))
    g['B'] = (G(L).add(rrect(0, 0, L, H, (0.5, R, R, 0.5))).cut(rrect(T, h, L - T, m - h / 2, r)).cut(rrect(T, m + h / 2, L - T, H - h, r)))
    g['Y'] = (G(L).add(rrect(0, 0, L, m + h / 2, (0.5, 0.5, R, R))).cut([(T, -1), (L - T, -1), (L - T, m - h / 2), (T, m - h / 2)])
              .add(rrect(L / 2 - T / 2, m, L / 2 + T / 2, H, 0.5)))
    g['Q'] = G(L).add(rrect(0, 0, L, H, R)).cut(rrect(T, h, L - T, H - h, r)).add([(L * 0.55, H * 0.68), (L * 0.75, H * 0.68), (L, H), (L * 0.7, H)])
    # the FR0GZERO mark's zero: the letter O's width with a slash, so it reads as a zero beside the O
    g['Ø'] = G(L).add(rrect(0, 0, L, H, R)).cut(rrect(T, h, L - T, H - h, r)).add([(L - T - 0.2, h - 0.2), (L - T + 0.9, h + 1.0), (T + 0.2, H - h + 0.2), (T - 0.9, H - h - 1.0)])
    # decode-pool extras (the glyph-in effect flicks through these)
    g['J'] = G(L).add(rrect(L - T, 0, L, H, (0.5, 0.5, R, 0))).add(rrect(0, H - h, L, H, (0, 0, R, R))).add(rrect(0, m, T, H, (0.5, 0.5, 0, R)))
    g['X'] = G(L).add([(0, 0), (T * 1.2, 0), (L, H), (L - T * 1.2, H)]).add([(L - T * 1.2, 0), (L, 0), (T * 1.2, H), (0, H)])
    g['<'] = G(L * 0.8).add([(L * 0.8, H * 0.15), (L * 0.8, H * 0.15 + h * 1.2), (T * 1.4, m), (L * 0.8, H * 0.85 - h * 1.2), (L * 0.8, H * 0.85), (0, m + h * 0.5), (0, m - h * 0.5)])
    g['>'] = G(L * 0.8).add([(0, H * 0.15), (L * 0.8, m - h * 0.5), (L * 0.8, m + h * 0.5), (0, H * 0.85), (0, H * 0.85 - h * 1.2), (L * 0.8 - T * 1.4, m), (0, H * 0.15 + h * 1.2)])
    g['='] = G(L * 0.8).add(rrect(0, m - h * 1.6, L * 0.8, m - h * 0.6, 0.4)).add(rrect(0, m + h * 0.6, L * 0.8, m + h * 1.6, 0.4))
    g['+'] = G(L * 0.8).add(rrect(0, m - h / 2, L * 0.8, m + h / 2, 0.4)).add(rrect(L * 0.4 - T / 2, m - L * 0.4, L * 0.4 + T / 2, m + L * 0.4, 0.4))
    g['*'] = G(L * 0.8).add(rrect(0, m - h / 2, L * 0.8, m + h / 2, 0.4)).add([(0.4, m - L * 0.35), (T, m - L * 0.35), (L * 0.8 - 0.4, m + L * 0.35), (L * 0.8 - T, m + L * 0.35)]) \
        .add([(L * 0.8 - T, m - L * 0.35), (L * 0.8 - 0.4, m - L * 0.35), (T, m + L * 0.35), (0.4, m + L * 0.35)])
    g['$'] = G(L).add(rrect(L / 2 - T * 0.35, -1.2, L / 2 + T * 0.35, H + 1.2, 0.3))
    for op, pts in g['S'].ops:
        g['$'].ops.append((op, pts))
    g['&'] = G(L)
    for op, pts in g['8'].ops:
        g['&'].ops.append((op, pts))
    g['&'].add([(L * 0.6, m), (L, m), (L, H), (L * 0.8, H)])
    g['@'] = G(L).add(rrect(0, 0, L, H, R)).cut(rrect(T * 0.7, h * 0.7, L - T * 0.7, H - h * 0.7, r)).add(rrect(T * 1.5, h * 1.6, L - T * 0.7, H - h * 1.6, 0.6)).cut(rrect(T * 2.1, h * 2.3, L - T * 1.3, H - h * 2.3, 0.2))
    g['|'] = G(T + 0.6).add(rrect(0.3, -1, T + 0.3, H + 1, 0.4))
    return g


def render_ttf(ttf, axes, cap, chars, sh, ss=4):
    """letters the squared alphabet doesn't have (the fr0gOS mark): a TTF, sheared to the same lean"""
    from PIL import ImageFont
    probe = ImageFont.truetype(ttf, 200)
    if axes:
        names = [x['name'] for x in probe.get_variation_axes()]
        probe.set_variation_by_axes([axes.get(n.decode() if isinstance(n, bytes) else n, 400) for n in names])
    capr = (probe.getbbox("H")[3] - probe.getbbox("H")[1]) / 200
    px = int(round(cap / capr * ss))
    f = ImageFont.truetype(ttf, px)
    if axes:
        names = [x['name'] for x in f.get_variation_axes()]
        f.set_variation_by_axes([axes.get(n.decode() if isinstance(n, bytes) else n, 400) for n in names])
    asc, desc = f.getmetrics()
    out = []
    for ch in chars:
        W, Hh = px * 3, px * 3
        im = Image.new('L', (W, Hh), 0)
        bx, by = px, px + asc
        ImageDraw.Draw(im).text((bx, by), ch, font=f, fill=255, anchor='ls')
        im = im.transform(im.size, Image.AFFINE, (1, sh, -sh * by, 0, 1, 0), Image.BICUBIC)
        small = im.resize((W // ss, Hh // ss), Image.BOX)
        bb = small.getbbox()
        adv = f.getlength(ch) / ss
        if not bb:
            out.append((ch, None, 0, 0, adv)); continue
        x0, y0, x1, y1 = bb
        out.append((ch, small.crop(bb), int(round(x0 - bx / ss)), int(round(by / ss - y1)), adv))
    return out


def render(cap, chars, sh, wt, wide, rot, ss=8, vsk=0.0):
    """-> list of (char, L-image cropped, ofs_x, ofs_y_from_baseline_to_bottom, adv_px)
    vsk: degrees of vertical skew - horizontals climb to the right while the italic lean stays (the mock-up's
    CELL readout); rot turns the whole glyph instead"""
    g = glyphs(wt, wide)
    k = cap / H * ss
    out = []
    for ch in chars:
        gl = g[ch]
        W = int((gl.w + H * sh + 8) * k) + 2
        Hh = int((H + 8) * k)
        ox, oy = 4 * k, 4 * k           # origin: left of the glyph at the cap top
        im = Image.new('L', (W, Hh), 0)
        d = ImageDraw.Draw(im)
        for op, pts in gl.ops:
            P = [(ox + (x + (H - y) * sh) * k, oy + y * k) for x, y in pts]
            d.polygon(P, fill=255 if op else 0)
        bx, by = ox, oy + H * k         # baseline origin
        if vsk:
            t = math.tan(math.radians(vsk))
            pad = int(W * t) + 2
            big = Image.new('L', (W, Hh + pad), 0)
            big.paste(im, (0, pad))
            big = big.transform(big.size, Image.AFFINE, (1, 0, 0, t, 1, -t * bx), Image.BICUBIC)
            im, by = big, by + pad
        if rot:
            big = Image.new('L', (W + Hh, Hh * 2), 0)
            big.paste(im, (0, Hh // 2))
            big = big.rotate(rot, resample=Image.BICUBIC, center=(bx, by + Hh // 2))
            im, by = big, by + Hh // 2
        small = im.resize((max(1, im.width // ss), max(1, im.height // ss)), Image.BOX)
        bb = small.getbbox()
        adv = gl.adv * cap / H
        if not bb:
            out.append((ch, None, 0, 0, adv)); continue
        x0, y0, x1, y1 = bb
        out.append((ch, small.crop(bb), int(round(x0 - bx / ss)), int(round(by / ss - y1)), adv))
    return out


def write_c(path, name, glyphs_, cap, track, note):
    codes = sorted(set(ord(c) for c, *_ in glyphs_))
    by_code = {ord(c): rest for c, *rest in glyphs_}
    bitmap = bytearray(); dscs = []
    top = 0; bot = 0
    for c in codes:
        img, ox, oy, adv = by_code[c]
        a = adv + track
        if img is None:
            dscs.append((len(bitmap), int(round(a * 16)), 0, 0, 0, 0)); continue
        w, h = img.size
        px = img.load(); nib = []
        for y in range(h):
            for x in range(w):
                nib.append(px[x, y] >> 4)
        if len(nib) % 2: nib.append(0)
        idx = len(bitmap)
        for i in range(0, len(nib), 2):
            bitmap.append((nib[i] << 4) | nib[i + 1])
        dscs.append((idx, int(round(a * 16)), w, h, ox, oy))
        top = max(top, oy + h); bot = min(bot, oy)
    base = -bot
    lh = top + base
    with open(path, "w") as f:
        f.write(f"// Generated by misc/fr0g/livfont.py ({note}) - do not edit.\n")
        f.write('#include "lvgl/lvgl.h"\n\nstatic LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {\n')
        for i in range(0, len(bitmap), 24):
            f.write("    " + ", ".join("0x%02x" % b for b in bitmap[i:i + 24]) + ",\n")
        if not bitmap: f.write("    0x00,\n")
        f.write("};\n\nstatic const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {\n    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0},\n")
        for d in dscs:
            f.write("    {.bitmap_index = %d, .adv_w = %d, .box_w = %d, .box_h = %d, .ofs_x = %d, .ofs_y = %d},\n" % d)
        f.write("};\n\nstatic const uint16_t unicode_list[] = {" + ", ".join(str(c - codes[0]) for c in codes) + "};\n")
        f.write("static const lv_font_fmt_txt_cmap_t cmaps[] = {\n")
        f.write(f"    {{.range_start = {codes[0]}, .range_length = {codes[-1] - codes[0] + 1}, .glyph_id_start = 1, .unicode_list = unicode_list, .glyph_id_ofs_list = NULL, .list_length = {len(codes)}, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY}}\n}};\n\n")
        f.write("static lv_font_fmt_txt_glyph_cache_t cache;\nstatic const lv_font_fmt_txt_dsc_t font_dsc = {\n    .glyph_bitmap = glyph_bitmap, .glyph_dsc = glyph_dsc, .cmaps = cmaps, .kern_dsc = NULL, .kern_scale = 0,\n    .cmap_num = 1, .bpp = 4, .kern_classes = 0, .bitmap_format = 0, .cache = &cache};\n\n")
        f.write(f"const lv_font_t {name} = {{\n    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt, .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,\n    .line_height = {lh}, .base_line = {base}, .subpx = LV_FONT_SUBPX_NONE, .underline_position = -2, .underline_thickness = 1,\n    .dsc = &font_dsc}};\n")
    return len(bitmap)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("cap", type=float); ap.add_argument("name"); ap.add_argument("out")
    ap.add_argument("--chars", required=True)
    ap.add_argument("--sh", type=float, default=0.44)
    ap.add_argument("--wt", type=float, default=1.0)
    ap.add_argument("--wide", type=float, default=1.0)
    ap.add_argument("--track", type=float, default=0.0)
    ap.add_argument("--rot", type=float, default=0.0)
    ap.add_argument("--vsk", type=float, default=0.0)
    ap.add_argument("--ttf", default="")
    ap.add_argument("--axes", default="")   # e.g. Weight=900
    a = ap.parse_args()
    if a.ttf:
        ax = dict((k, float(v)) for k, v in (kv.split("=") for kv in a.axes.split(",") if kv))
        gl = render_ttf(a.ttf, ax, a.cap, a.chars, a.sh)
    else:
        gl = render(a.cap, a.chars, a.sh, a.wt, a.wide, a.rot, vsk=a.vsk)
    if a.out.endswith(".png"):   # proof sheet
        W = int(sum(adv + a.track for *_, adv in gl) + a.cap * 2)
        im = Image.new('L', (W, int(a.cap * 2.2)), 0)
        x, base = a.cap * 0.3, int(a.cap * 1.6)
        for ch, img, ox, oy, adv in gl:
            if img is not None:
                im.paste(255, (int(x + ox), base - oy - img.height), img)
            x += adv + a.track
        im.save(a.out)
    else:
        n = write_c(a.out, a.name, gl, a.cap, a.track, f"cap {a.cap}px sh {a.sh} wt {a.wt} wide {a.wide} track {a.track} rot {a.rot} vsk {a.vsk}")
        print(a.name, len(gl), "glyphs", n, "bytes")
