"""Generate the embedded indexed art from a local Freedoom checkout.
Run from repository root with python3 misc/fr0g/art/pack_freedoom.py PATH.
Source: freedoom/freedoom at 78d68a139b1a3c52c24ba4bbf6c99ca78d75ef33.
See FREEDOOM_SAW_LICENSE.md and FREEDOOM_SAW_CREDITS.txt for this revision.
"""
from PIL import Image
from pathlib import Path
import sys
root=Path(sys.argv[1])
assets={}
def add(folder, names):
    for name in names.split():
        assets[name]=Image.open(root/folder/(name+'.png')).convert('RGBA')
add('sprites','shela0 clipa0 rocka0 cella0 media0 sboxa0 ammoa0 broka0 celpa0 stima0 pstra0 bpaka0 bkeya0 bkeyb0 rkeya0 ykeya0 csawa0 shota0 sgn2a0 mguna0 launa0 plasa0 bfuga0 bal1a0 bal1b0 bal2a0 bal2b0 aplsa0 aplsb0 firea0 fireb0 firec0 fired0 misla1 mislb0 mislc0 misld0 puffa0 puffb0 puffc0 plssa0 plssb0 plsea0 plseb0 plsec0 fatba1 fatbb1')
add('sprites',' '.join('tfog'+c+'0' for c in 'abcdefghij'))
add('patches','doortrak door9_1 exit_grn exit_red')
add('graphics','stbar sttprcnt stfdead0 stfgod0 stfevl0 stfkill0')
for t,n in [('sttnum',10),('stysnum',10),('stfst',5),('stfouch',5),('stkeys',3)]:
    add('graphics',' '.join(t+str(k)+('0' if t=='stfst' else '') for k in range(n)))
chars=list(range(65,91))+list(range(48,58))+[33,37,43,45,46,47,58]
add('graphics',' '.join('stcfn%03d'%c for c in chars))
for n,box in [('well',(0,0,45,23)),('ammowell',(0,0,45,32)),('healthwell',(45,0,106,32)),('portrait',(141,0,177,32))]:
    assets[n]=assets['stbar'].crop(box)
del assets['stbar']
def ident(n):return 'FD_'+n.upper()
pal={0:0}
rows=[];blob=[]
for n,im in assets.items():
    rows.append('{%s,%s,fd_data+%d}'%(im.width,im.height,len(blob)))
    for r,g,b,a in (im.get_flattened_data() if hasattr(im,"get_flattened_data") else im.getdata()):
        if 116<=min(r,g,b) and max(r,g,b)<=138:r=g=b=111
        col=0 if a<128 else 0xff000000|r<<16|g<<8|b
        blob.append(pal.setdefault(col,len(pal)))
assert len(pal)<=512,len(pal)
p=Path('src/ar')
comment='/* Generated from Freedoom. See misc/fr0g/art/pack_freedoom.py and FREEDOOM_SAW_LICENSE.md. */\n'
with (p/'fd_assets.h').open('w') as f:
    f.write(comment+'#pragma once\n#include <stdint.h>\ntypedef struct { int w,h; const uint16_t *px; } fd_pic;\nenum {\n')
    for n in assets:f.write('    '+ident(n)+',\n')
    f.write('    FD_COUNT\n};\nextern const fd_pic fd_img[FD_COUNT];\nextern const uint32_t fd_pal[512];\nextern const uint8_t fd_glyph[128];\n')
with (p/'fd_assets.inc').open('w') as f:
    f.write(comment+'const uint32_t fd_pal[512]={\n')
    for i in range(0,len(pal),8):f.write(','.join('0x%08xu'%c for c in list(pal)[i:i+8])+',\n')
    f.write('};\nstatic const uint16_t fd_data[]={\n')
    for i in range(0,len(blob),36):f.write(','.join(map(str,blob[i:i+36]))+',\n')
    f.write('};\nconst fd_pic fd_img[FD_COUNT]={\n'+',\n'.join(rows)+'\n};\n')
    f.write('const uint8_t fd_glyph[128]={\n'+',\n'.join('[%d]=FD_STCFN%03d'%(i,i) for i in chars)+'\n};\n')
print(len(assets),'sprites',len(pal),'colours',2*len(blob),"bytes")
