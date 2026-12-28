"""The free chainsaw, seen when there is no Doom file on the card. "Chainsaw" by loafbrr, CC0, see chainsaw/README.txt.
Usage, from the repository's root: python3 misc/fr0g/art/saw.py > src/ar/saw.inc
"""
from PIL import Image
print('/* "Chainsaw" by loafbrr (OpenGameArt), CC0. Made by misc/fr0g/art/saw.py */')
meta=[]
for n in ('idle_a','idle_b','cut_a','cut_b'):
    im=Image.open('misc/fr0g/art/chainsaw/'+n+'.png').convert('RGBA')
    w,h=im.size
    px=[0xff000000|r<<16|g<<8|b if a else 0 for r,g,b,a in im.getdata()]
    print('static const uint32_t saw_%s[]={'%n)
    for j in range(0,len(px),12):print(','.join('0x%xu'%c if c else '0' for c in px[j:j+12])+',')
    print('};')
    meta.append('{%d,%d,%d,%d,saw_%s}'%(w,h,-w//2-4,-h,n))
print('static const struct { int w,h,x,y; const uint32_t *px; } sawframe[4]={'+','.join(meta)+'};')
