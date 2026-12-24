"""The health pack, from Freedoom's sprite MEDIA0 (licence beside this file). usage: med.py <freedoom/sprites/media0.png> <art_med.inc>"""
import sys
from PIL import Image
i = Image.open(sys.argv[1]).convert('RGBA')
def px(p):
    r, g, b, a = p
    if a < 128: return 0
    if all(0x70 <= c <= 0x8f for c in (r, g, b)):   # too near the see-through grey
        r, g, b = (0x6a,) * 3 if r + g + b < 3 * 0x7f else (0x94,) * 3
    return 0xff000000 | r << 16 | g << 8 | b
v = [px(p) for p in i.getdata()]
open(sys.argv[2], 'w').write('/* made by med.py from Freedoom: a health pack */\nstatic const uint32_t AR_MED_PX[%d] = {%s};\nstatic const ar_pic AR_MED = {AR_MED_PX, %d, %d, 0, 0};\n' % (len(v), ','.join('0x%08x' % x if x else '0' for x in v), i.width, i.height))
