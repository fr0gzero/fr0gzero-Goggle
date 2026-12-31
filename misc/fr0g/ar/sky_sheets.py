"""A4 paired 36h11 tags. Run from the repo root.
Room file, before the sheets are named: "marker_mm 190", then "buddy 58 70 147 0" and "buddy 59 71 -147 0"."""
from reportlab.pdfgen.canvas import Canvas
from reportlab.lib.pagesizes import A4,landscape
from reportlab.lib.units import mm
import re,sys
codes=[int(x,16) for x in re.findall(r'0x([0-9a-f]+)ull',open('src/ar/ar_codes.inc').read())]
assert len(codes)==100
c=Canvas(sys.argv[1],pagesize=landscape(A4))
c.setTitle('fr0gOS 9.4   /   Door A   /   Dual markers')
def tag(cx,id,width):
    b=codes[id]; cell=width/8
    for r in range(8):
        for i in range(8):
            if 0<r<7 and 0<i<7 and (b>>(35-6*(r-1)-(i-1)))&1:continue
            c.rect((cx+(i-4)*cell)*mm,(105+(3-r)*cell)*mm,cell*mm+.008,cell*mm+.008,fill=1,stroke=0)
for left in [True,False]:
    x,z=(105,252) if left else (192,45)
    a,b=(58,70) if left else (59,71)
    c.setFillColorRGB(0,0,0)
    tag(x,a,190);tag(z,b,70)
    c.setFillColorRGB(.07,.1,.16)
    def line(y,size,msg,weight='Bold'):
        c.setFont('Helvetica-'+weight if weight else 'Helvetica',size)
        c.drawCentredString(z*mm,y*mm,msg)
    line(182,11,'FR0GOS    /    SKY CUBE    9.4')
    line(166,24,'A   LEFT' if left else 'A   RIGHT')
    line(155,12,'DOORWAY     %d  +  %d'%(a,b))
    line(46,12,'190 mm    /    70 mm')
    line(38,11,'A4    /    PRINT AT 100%')
    line(27,10,'Small tag faces the opening.','')
    line(20,10,'Large centres 1.50 m apart.','')
    c.showPage()
c.save()
