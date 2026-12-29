"""Race mode's sheets: 80 is the start, 81 the finish. A4, one a page, the same 190 mm black square as every other sheet. Run from the repo root. usage: race_sheets.py <out.pdf>"""
from reportlab.pdfgen.canvas import Canvas
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
import re, sys
codes = [int(x, 16) for x in re.findall(r'0x([0-9a-f]+)ull', open('src/ar/ar_codes.inc').read())]
assert len(codes) == 100
c = Canvas(sys.argv[1], pagesize=A4)
c.setTitle('fr0gOS race sheets')
def tag(cx, cy, id, width):
    b, cell = codes[id], width / 8
    c.setFillGray(0)
    for r in range(8):
        for i in range(8):
            if 0 < r < 7 and 0 < i < 7 and (b >> (35 - 6 * (r - 1) - (i - 1))) & 1: continue
            c.rect((cx + (i - 4) * cell) * mm, (cy + (3 - r) * cell) * mm, cell * mm + .008, cell * mm + .008, fill=1, stroke=0)
for id, word in ((80, 'START'), (81, 'FINISH')):
    tag(105, 162, id, 190)                       # white all round it: 10 mm at the sides, more above and below. On a dark wall, put it on white card
    c.setFillGray(0); c.setFont('Helvetica-Bold', 44); c.drawCentredString(105 * mm, 26 * mm, word)
    c.setFont('Helvetica', 10); c.drawString(12 * mm, 285 * mm, 'TOP'); c.drawRightString(198 * mm, 285 * mm, str(id))
    c.drawCentredString(105 * mm, 15 * mm, 'Sheet %d. Print at 100%%: the black square is 190 mm. Hang it facing you, beside the gap.' % id)
    c.showPage()
c.save()
