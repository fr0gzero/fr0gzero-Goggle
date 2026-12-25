"""Sheets for monsters you fly through (AprilTag 36h11, square 170 mm), A4. Pairs for a gate: one either side of an opening. Singles: one over an opening.
They are red, so they can't be mixed up with the ones for walls; the goggles read green, where red is as good as black.  usage: fly_through_sheets.py <out.pdf> [black]"""
import sys, cv2
from reportlab.pdfgen import canvas
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
W, H = A4
D = cv2.aruco.getPredefinedDictionary(cv2.aruco.DICT_APRILTAG_36h11)
INK = (0, 0, 0) if len(sys.argv) > 2 else (.86, 0, .05)
GATES, OVER = [(58, 59), (60, 61), (62, 63), (64, 65)], [66, 67, 68, 69]
c = canvas.Canvas(sys.argv[1], pagesize=A4); c.setTitle('fr0gOS live AR: fly-through monsters')
def tag(i, x, y, size):
    m, s = cv2.aruco.generateImageMarker(D, i, 8) < 128, size / 8; c.setFillColorRGB(*INK)
    for r in range(8):
        k = 0
        while k < 8:
            if not m[r, k]: k += 1; continue
            e = k
            while e < 8 and m[r, e]: e += 1
            c.rect(x + k * s, y + (7 - r) * s - (.15 if r < 7 else 0), (e - k) * s, s + (.15 if r < 7 else 0), stroke=0, fill=1); k = e
def up(x, y):
    p = c.beginPath(); p.moveTo(x, y); p.lineTo(x + 10 * mm, y); p.lineTo(x + 5 * mm, y + 8 * mm); p.close(); c.setFillGray(.25); c.drawPath(p, stroke=0, fill=1)
# ---- how to hang them
c.setFillGray(0); c.setFont('Helvetica-Bold', 22); c.drawString(18 * mm, H - 24 * mm, 'Fly-through monsters'); c.setFont('Helvetica', 11); y = H - 34 * mm
for l in ['These are for openings only: a doorway, a gap, a hole you really can fly through.', 'NEVER in front of a wall, a window or glass.',
          'Shoot one to half health, it flashes red. Then fly right through it.', '',
          'Print at 100 % (turn off "fit to page"). The coloured square must measure 170 mm across.', 'Flat, right way up, the arrow points up.']:
    c.drawString(18 * mm, y, l); y -= 6.4 * mm
def door(x, y, w, h):
    c.setStrokeGray(.35); c.setLineWidth(1.4); c.rect(x, y, w, h, stroke=1, fill=0)
def blob(x, y): c.setFillGray(.8); c.circle(x, y, 9 * mm, stroke=0, fill=1); c.setFillGray(.2); c.setFont('Helvetica', 8); c.drawCentredString(x, y - 1 * mm, 'monster')
y0 = H - 150 * mm
c.setFillGray(0); c.setFont('Helvetica-Bold', 14); c.drawString(18 * mm, y0 + 68 * mm, 'GATE: two sheets'); c.drawString(112 * mm, y0 + 68 * mm, 'OVER: one sheet')
door(36 * mm, y0, 34 * mm, 58 * mm); tag(58, 18 * mm, y0 + 24 * mm, 14 * mm); tag(59, 74 * mm, y0 + 24 * mm, 14 * mm); blob(53 * mm, y0 + 31 * mm)
door(130 * mm, y0, 34 * mm, 46 * mm); tag(66, 140 * mm, y0 + 50 * mm, 14 * mm); blob(147 * mm, y0 + 29 * mm)
c.setStrokeGray(.2); c.setLineWidth(.8); a = y0 - 5 * mm; c.line(25 * mm, a, 81 * mm, a); [c.line(q, a - 2 * mm, q, a + 2 * mm) for q in (25 * mm, 81 * mm)]
c.setFillGray(0); c.setFont('Helvetica', 10.5)
for k, l in enumerate(['1 metre, middle to middle, give or take 5 cm.', 'Same height, same wall. The monster floats', 'between them, in the opening.']): c.drawString(18 * mm, a - (7 + 5.4 * k) * mm, l)
for k, l in enumerate(['On the wall over the opening, in the middle.', 'The monster hangs under it, in the opening:', 'its top about 20 cm below the square.']): c.drawString(112 * mm, a - (7 + 5.4 * k) * mm, l)
y = a - 34 * mm; c.setFont('Helvetica-Bold', 12); c.drawString(18 * mm, y, 'Which sheets go together'); c.setFont('Helvetica', 11)
for k, (p, q) in enumerate(GATES): c.drawString(18 * mm, y - (7 + 6 * k) * mm, 'Gate %s:  %d on the left, %d on the right' % ('ABCD'[k], p, q))
for k, i in enumerate(OVER): c.drawString(112 * mm, y - (7 + 6 * k) * mm, 'Over %d:  marker %d' % (k + 1, i))
c.showPage()
def sheet(i, head, note):
    s = 170 * mm; x, yy = (W - s) / 2, (H - s) / 2 + 2 * mm; tag(i, x, yy, s); t = yy + s
    up(x + 2 * mm, t + 14 * mm); c.setFillColorRGB(*INK); c.setFont('Helvetica-Bold', 22); c.drawString(x + 18 * mm, t + 15 * mm, 'FLY THROUGH   ' + head)
    c.setFillGray(.25); c.setFont('Helvetica-Bold', 14); c.drawString(x, yy - 17 * mm, 'Marker %d' % i); c.setFont('Helvetica', 10); c.drawString(x, yy - 23 * mm, note)
    c.drawString(x, yy - 28 * mm, 'Only round a real opening, never on a plain wall or glass. Print at 100 %: the square is 170 mm.'); c.showPage()
for k, g in enumerate(GATES):
    for n, i in enumerate(g): sheet(i, 'GATE %s  %s' % ('ABCD'[k], ('LEFT', 'RIGHT')[n]), 'Its partner, %d, goes 1 metre to the %s, at the same height.' % (g[1 - n], ('right', 'left')[n]))
for k, i in enumerate(OVER): sheet(i, 'OVER %d' % (k + 1), 'On the wall over the opening. The monster hangs under it, in the opening.')
c.save()
