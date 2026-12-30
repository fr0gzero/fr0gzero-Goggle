"""Compose a physical 190 mm fiducial using the recorder's own codebook."""
from pathlib import Path
import re,subprocess,os
from reportlab.pdfgen.canvas import Canvas
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib.colors import HexColor
from pypdf import PdfReader
os.chdir(Path(__file__).resolve().parent)
codes=[int(s,16) for s in re.findall(r'0x([0-9a-fA-F]+)',Path("../current/src/ar/ar_codes.inc").read_text())]
assert len(codes)==100
name='Start-confirmation-88-A4.pdf'
c=Canvas(name,pagesize=A4,invariant=1)
c.setAuthor('fr0gOS')
c.setTitle('fr0gOS 12.1 / Start confirmation / 88')
dark='#10161D'; teal='#00775B'
def txt(x,y,s,sz=10,face='Helvetica',color=dark,right=False):
    c.setFont(face,sz); c.setFillColor(HexColor(color))
    (c.drawRightString if right else c.drawString)(x*mm,y*mm,s)
def line(x,y,x2,y2,width=.75,col=dark):
    c.setStrokeColor(HexColor(col));c.setLineWidth(width);c.line(x*mm,y*mm,x2*mm,y2*mm)
txt(10,282,'fr0gOS    /    RACE      12.1',11,'Helvetica-Bold',teal)
txt(200,282,'HDZERO GOGGLE 2     /     APRILTAG 36H11',9,'Helvetica-Bold',dark,True)
line(10,278,200,278,1.2)
txt(10,268,'Start confirmation',22,'Helvetica-Bold')
txt(10,262,'Mount upright on a white backing at least 240 mm wide.',10)
txt(200,262,'88',44,'Helvetica-Bold',dark,True)
# Horizontal white runs over a solid black square avoid seams in the black frame.
x,y=10*mm,53*mm
step=190*mm/8
c.setFillColorRGB(0,0,0);c.rect(x,y,8*step,8*step,stroke=0,fill=1)
c.setFillColorRGB(1,1,1)
bits=f'{codes[88]:036b}'
for row in range(6):
    for m in re.finditer('1+',bits[6*row:6*row+6]):
        c.rect(x+step*(1+m.start()),y+step*(6-row),step*len(m.group()),step,stroke=0,fill=1)
txt(10,29,'80',13,'Helvetica-Bold')
line(19,30.6,45,30.6,1.3,teal)
line(43,32,45,30.6,1.3,teal);line(43,29.2,45,30.6,1.3,teal)
txt(48,29,'88',13,'Helvetica-Bold')
txt(60,29.3,'Place 88 one metre past 80, to either side of the flight path.',11,'Helvetica-Bold')
txt(10,23,'Keep both sheets parallel and facing the approach. Measure along the flight path. Select RACE / START GATE / 80 + 88  1 M.',9.4)
line(10,19.5,200,19.5,.55)
txt(10,13.5,'A4    /    ACTUAL SIZE    /    100%',10,'Helvetica-Bold',teal)
txt(10,8.5,'The outside black square must measure 190 x 190 mm.',9.5)
line(150,10,200,10,1.2);line(150,8.5,150,11.5,1.2);line(200,8.5,200,11.5,1.2)
txt(200,13.5,'50 mm check',9,'Helvetica-Bold',dark,True)
c.showPage();c.save()
p=PdfReader(name)
assert len(p.pages)==1 and '88' in p.pages[0].extract_text()
assert abs(float(p.pages[0].mediabox.width)/mm-210)<.001
subprocess.run(['pdftoppm','-r','72','-singlefile','-png',name,'marker-preview'],check=True)
for dpi in ['25.4','19.05','12.7','8.46']:
    subprocess.run(['pdftoppm','-r',dpi,'-singlefile','-gray',name,'marker-test'+dpi],check=True)
print('A4 portrait, physical tag 190 mm square, readback OK')

