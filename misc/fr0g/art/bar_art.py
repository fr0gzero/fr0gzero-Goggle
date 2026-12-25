# The bar's little pictures: eight guns seen from the side, and the key. Writes src/core/fr0g_ar_bar_art.h.
# usage: bar_art.py <freedoom folder> <LibreQuake g_light.mdl> <Xonotic models/weapons/g_minstanex.md3>
import os, sys
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
from side_view import load, iqm, draw
D = sys.argv[1] + '/sprites/'
W, H = 46, 26
out = ['// made by misc/fr0g/art/bar_art.py. Guns 1 to 5 and 8 and the key: Freedoom (BSD, FREEDOOM_LICENCE.txt).', '// 6, lightning gun: LibreQuake g_light.mdl (BSD 3-clause). 7, railgun: Xonotic g_minstanex (GPL v2 or later).', '#ifndef FR0G_AR_BAR_ART_H', '#define FR0G_AR_BAR_ART_H', '#include <stdint.h>']
def sprite(f, flip=False):
    im = Image.open(D + f + '.png').convert('RGBA'); im = im.crop(im.getbbox())
    return im.transpose(Image.FLIP_LEFT_RIGHT) if flip else im
def fit(im):
    k = min(W / im.width, H / im.height, 1.0)
    if k == 1: return im
    a = im.convert('RGBa').resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.BOX).convert('RGBA')
    return a.crop(a.getbbox())
def put(name, im, light):
    w, h = im.size; v = []
    for y in range(h):
        for x in range(w):
            r, g, b, a = im.getpixel((x, y))
            v.append('0' if a < 110 else '0x%08xu' % (0xff000000 | min(255, int(r * light + 14)) << 16 | min(255, int(g * light + 14)) << 8 | min(255, int(b * light + 14))))
    out.append(f'static const uint32_t {name}[{w} * {h}] = {{' + ', '.join(v) + '};')
    return w, h
def model(v, t): return draw(v, t, W, ((0, 1), (2, 1), (1, 1)))
v, t, *_ = load(sys.argv[2]); zap = model(v, t[:, 1:])
rail = model(*iqm(sys.argv[3]))
F = set(sys.argv[4].split(',')) if len(sys.argv) > 4 else set()   # which to turn round, so that all of them point the same way
g = [('BAR_SHOTGUN', fit(sprite('shota0', '1' in F)), 1.7), ('BAR_SUPER', fit(sprite('sgn2a0', '2' in F)), 1.5), ('BAR_MINIGUN', fit(sprite('mguna0', '3' in F)), 1.4), ('BAR_ROCKET', fit(sprite('launa0', '4' in F)), 1.4),
     ('BAR_PLASMA', fit(sprite('plasa0', '5' in F)), 1.4), ('BAR_ZAP', zap, 1.0), ('BAR_RAIL', rail, 1.0), ('BAR_BFG', fit(sprite('bfuga0', '8' in F)), 1.4)]
s = [put(n, im, l) for n, im, l in g]; print([(n, *im.size) for n, im, l in g])
out.append('static const struct { const uint32_t *px; uint8_t w, h; } BAR_GUN[] = {' + ', '.join('{%s, %d, %d}' % (x[0], w, h) for x, (w, h) in zip(g, s)) + '};')
w, h = put('BAR_KEY', sprite('rkeya0'), 1.0)
out += [f'#define BAR_KEY_W {w}', f'#define BAR_KEY_H {h}', '#endif', '']
open('src/core/fr0g_ar_bar_art.h', 'w').write('\n'.join(out))
S = Image.new('RGBA', (8 * 50, 34), (30, 32, 50, 255))
for k, (n, im, l) in enumerate(g): S.paste(im, (k * 50 + 2, 4), im)
S.resize((1600, 136), 0).save('/tmp/bar_guns.png')
