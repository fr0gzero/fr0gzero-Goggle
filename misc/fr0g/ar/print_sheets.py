"""The sheets for the room.txt that comes with the game: A4, black, one marker a page. Run from the repo root. usage: print_sheets.py <out.pdf>"""
from reportlab.pdfgen.canvas import Canvas
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
import re, sys
codes = [int(x, 16) for x in re.findall(r'0x([0-9a-f]+)ull', open('src/ar/ar_codes.inc').read())]
assert len(codes) == 100
c = Canvas(sys.argv[1], pagesize=A4)
c.setTitle('fr0gOS Live AR 9.8: marker sheets')
def tag(cx, cy, id, width):
    b, cell = codes[id], width / 8
    c.setFillGray(0)
    for r in range(8):
        for i in range(8):
            if 0 < r < 7 and 0 < i < 7 and (b >> (35 - 6 * (r - 1) - (i - 1))) & 1: continue
            c.rect((cx + (i - 4) * cell) * mm, (cy + (3 - r) * cell) * mm, cell * mm + .008, cell * mm + .008, fill=1, stroke=0)
def mid(y, size, s, bold=True, grey=0):
    c.setFillGray(grey); c.setFont('Helvetica-Bold' if bold else 'Helvetica', size); c.drawCentredString(105 * mm, y * mm, s)
def left(y, size, s, bold=False, x=18):
    c.setFillGray(0); c.setFont('Helvetica-Bold' if bold else 'Helvetica', size); c.drawString(x * mm, y * mm, s)
SHEETS = [   # id, title, where it goes
    (7, 'ONE SHEET ON A WALL', 'Any wall. The monster stands under it.'),
    (6, 'ONE SHEET ON A WALL', 'Any wall. The monster floats under it.'),
    (9, 'ONE SHEET ON A WALL', 'Any wall. The monster floats under it.'),
    (8, 'ONE SHEET ON A WALL', 'Any wall. The monster stands under it.'),
    (58, 'DOORWAY 1, LEFT', 'Pair with 59. 1.5 m apart, middle of the sheet 1.6 m off the floor. Open doorways only.'),
    (59, 'DOORWAY 1, RIGHT', 'Pair with 58. 1.5 m apart, middle of the sheet 1.6 m off the floor. Open doorways only.'),
    (60, 'DOORWAY 2, LEFT', 'Pair with 61. 1.5 m apart, middle of the sheet 1.6 m off the floor. Open doorways only.'),
    (61, 'DOORWAY 2, RIGHT', 'Pair with 60. 1.5 m apart, middle of the sheet 1.6 m off the floor. Open doorways only.'),
    (16, 'FULL SIZE ON A WALL 1, LEFT', 'Pair with 17. 1.5 m apart, middle of the sheet 1.6 m off the floor.'),
    (17, 'FULL SIZE ON A WALL 1, RIGHT', 'Pair with 16. 1.5 m apart, middle of the sheet 1.6 m off the floor.'),
    (20, 'FULL SIZE ON A WALL 2, LEFT', 'Pair with 21. 1.5 m apart, middle of the sheet 1.6 m off the floor.'),
    (21, 'FULL SIZE ON A WALL 2, RIGHT', 'Pair with 20. 1.5 m apart, middle of the sheet 1.6 m off the floor.'),
    (12, 'FLOATING IN A GAP, LEFT', 'Pair with 13. 1 m apart, same height, either side of a gap you can fly through.'),
    (13, 'FLOATING IN A GAP, RIGHT', 'Pair with 12. 1 m apart, same height, either side of a gap you can fly through.'),
    (4, 'OVER A SMALL OPENING: THE LOCKED DOOR', 'Just above a small opening. This is where the game ends.'),
    (5, 'OVER A SMALL OPENING', 'Just above another small opening.')]
CUBE = [(48, 'FRONT'), (49, 'RIGHT'), (50, 'BACK'), (51, 'LEFT'), (52, 'UNDERNEATH')]
# ---- first page
left(276, 22, 'fr0gOS Live AR: marker sheets', True)
y = 264
for s in ['Print at 100% ("actual size", never "fit to page") on plain matt paper, black ink.',
          'Then measure a black square. It must be 190 mm wide. On the cube sheets it is 160 mm.']:
    left(y, 11.5, s); y -= 6
c.setLineWidth(1); c.setStrokeGray(0); c.line(18 * mm, 246 * mm, 118 * mm, 246 * mm)
for x in (18, 118): c.line(x * mm, 244 * mm, x * mm, 248 * mm)
left(245, 10, 'This line must be 100 mm long.', x=122)
def rows(y, head, lines):
    left(y, 13, head, True); y -= 6.5
    for s in lines: left(y, 11, s, x=22); y -= 5.6
    return y - 3
y = rows(234, 'Just want to try it?', ['Print page 2, stick it on a wall, and you have your first monster. Add more when you feel like it.'])
y = rows(y, 'What to print', ['Pages 2 to 5      four monsters, one sheet each, any wall', 'Pages 6 to 9      two full-size monsters in open doorways you can fly through',
     'Pages 10 to 13   two full-size monsters standing against a wall', 'Pages 14 and 15  a monster floating in a gap',
     'Pages 16 and 17  small openings. Page 16 is the locked door at the end of the game', 'Pages 18 to 22   the cube that hangs from the roof: ammo, the boss and the key'])
y = rows(y, 'Hanging them', ['Flat, right way up, on white backing: 24 mm of clear white all round the black square.', 'Tape all four corners. Good even light. No shiny paper, no plastic sleeves.',
     'Pairs: same height, left one on the left. Measure from middle to middle. 5 cm out is fine.', 'Two metres or more between monsters, so one doesn\'t get in the other\'s way.'])
y = rows(y, 'The cube', ['These five make the small cube, a light box 20 x 20 x 20 cm. Cut them on the dashed line.', 'For it, change the cube line in AR/room.txt to:  cube maw 160 200 200 200 48 49 50 51 52',
     'As it comes, room.txt wants the 30 cm cube: docs/fr0gos/markers/fr0gOS_roof_cube_300mm.pdf', '48 front, then 49, 50, 51 going round to the right. 52 underneath, its top edge towards 48.',
     'Hang it so it can\'t spin. No box? Skip it: all but the boss and the ending still works.'])
y = rows(y, 'Before you fly', ['Doorway and gap sheets only go where there is really nothing in the way.', 'Never put them on a wall, a window or glass. You will be flying straight at that monster.'])
c.showPage()
n = 2
for id, title, where in SHEETS:
    mid(287, 20, title); mid(280, 11, where, False)
    tag(105, 158, id, 190)
    mid(29, 26, str(id)); mid(21, 10.5, 'This way up, on white backing. The black square must measure 190 mm.', False)
    mid(12, 8.5, 'fr0gOS Live AR 9.8   /   page %d' % n, False, .45); c.showPage(); n += 1
for id, side in CUBE:
    mid(279, 20, 'CUBE: ' + side); mid(271, 11, 'Cut on the dashed line: 200 x 200 mm. ' + ('Top edge towards sheet 48.' if id == 52 else 'This way up.'), False)
    tag(105, 158, id, 160)
    c.setDash(4, 3); c.setStrokeGray(.45); c.setLineWidth(.6); c.rect(5 * mm, 58 * mm, 200 * mm, 200 * mm, stroke=1, fill=0); c.setDash()
    mid(46, 26, str(id)); mid(37, 10.5, 'The black square must measure 160 mm.', False)
    mid(12, 8.5, 'fr0gOS Live AR 9.8   /   page %d' % n, False, .45); c.showPage(); n += 1
c.save()
