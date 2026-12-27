"""Adapt Freedoom's four BSD-licensed chainsaw frames to an indexed HUD sprite.
Usage: python3 misc/fr0g/art/saw.py PATH-TO-FREEDOOM-SPRITES > src/ar/saw.inc
"""
from pathlib import Path
from PIL import Image
import sys
print('/* Freedoom contributors. See misc/fr0g/art/FREEDOOM_SAW_LICENSE.md. */')
meta=[]
for i,c in enumerate('abcd'):
    im=Image.open(Path(sys.argv[1])/('sawg'+c+'0.png')).convert('RGBA')
    w,h=im.size
    assert w<=256 and h<=128
    ids={}
    px=[]
    for r,g,b,a in im.getdata():
        px.append(ids.setdefault((r<<16|g<<8|b),len(ids)+1) if a else 0)
    assert len(ids)<256
    print('static const uint32_t sawpal%d[]={0,'%i)
    print(','.join('0xff%06xu'%rgb for rgb in ids)+'};')
    print('static const uint8_t sawpx%d[]={'%i)
    for j in range(0,len(px),40):print(','.join(map(str,px[j:j+40]))+',')
    print('};')
    meta.append('{%d,%d,sawpal%d,sawpx%d}'%(w,h,i,i))
print('static const struct {int w,h; const uint32_t *pal; const uint8_t *px;} sawframe[]={'+','.join(meta)+'};')
