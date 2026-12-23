"""Marker sheets for live AR, four round each monster (AprilTag 36h11, black square 170 mm), A4, one per page, after a page that says how to hang them.
usage: ring_sheets.py <first marker> <monsters> <first monster's number> <out.pdf>"""
import sys, cv2
from reportlab.pdfgen import canvas
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
first, count, name, out = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
W, H = A4
D = cv2.aruco.getPredefinedDictionary(cv2.aruco.DICT_APRILTAG_36h11)
WHERE = ['TOP LEFT', 'TOP RIGHT', 'BOTTOM LEFT', 'BOTTOM RIGHT']
c = canvas.Canvas(out, pagesize=A4)
c.setTitle('fr0gOS live AR: %d monsters, %d markers' % (count, 4 * count))
def ring(x, y, k, on=None, labels=None, s=1.0):   # the little plan: four sheets round a monster. x, y: its middle; k: mm for a metre
    for i in range(4):
        X, Y = x + (.5 if i & 1 else -.5) * k * mm, y + (-.45 if i & 2 else .45) * k * mm
        w, h = .21 * k * mm, .297 * k * mm
        c.setLineWidth(.6); c.setStrokeGray(.3); c.setFillGray(0 if i == on else 1); c.rect(X - w / 2, Y - h / 2, w, h, stroke=1, fill=1)
        if labels:
            c.setFillGray(0); c.setFont('Helvetica-Bold', 13 * s); c.drawCentredString(X, Y - 4.5 * s, str(labels[i]))
    c.setFillGray(.8); c.circle(x, y, .17 * k * mm, stroke=0, fill=1)
# ---- how to hang them
y = H - 24 * mm
c.setFillGray(0); c.setFont('Helvetica-Bold', 22); c.drawString(18 * mm, y, 'fr0gOS live AR: %d more monsters' % count)
c.setFont('Helvetica', 11.5); y -= 11 * mm
for l in ['Each monster has four sheets, one at each corner. It floats in the middle.', '',
          '1.  Print pages 2 to %d at 100 %% (turn off "fit to page"), on matte paper.' % (4 * count + 1),
          '     The black square must measure 170 mm across.',
          '2.  Every sheet says which monster it belongs to, and which corner. The arrow points up.',
          '3.  Hang the four 1 metre apart side to side, and 90 cm up and down, middle to middle. Within 5 cm is fine.',
          '4.  Flat on the wall, never round a corner. All four of one monster on the same wall.',
          '5.  Spread the monsters all round the room, so that you always see at least two sheets, wherever you look.',
          '6.  They need light. In a dark room keep a lamp on low, or 5-1\'s high beams.']:
    c.drawString(18 * mm, y, l); y -= 6.6 * mm
y -= 44 * mm
ring(62 * mm, y, 62, labels=[first + i for i in range(4)], s=1)
c.setStrokeGray(.2); c.setLineWidth(.9); c.setFillGray(0); c.setFont('Helvetica-Bold', 12)
a = y + .45 * 62 * mm + 13 * mm
c.line(31 * mm, a, 93 * mm, a); c.drawCentredString(62 * mm, a + 2 * mm, '1 metre')
b = 62 * mm + .5 * 62 * mm + 11 * mm
c.line(b, y - .45 * 62 * mm, b, y + .45 * 62 * mm); c.drawString(b + 2.5 * mm, y - 1.5 * mm, '90 cm')
c.setFont('Helvetica-Bold', 11.5); c.drawString(134 * mm, y + 34 * mm, 'Which sheets go together')
c.setFont('Helvetica', 11)
for m in range(count):
    c.drawString(134 * mm, y + (26 - 7.4 * m) * mm, 'Monster %d:  %d  %d  %d  %d' % (name + m, *[first + 4 * m + i for i in range(4)]))
c.showPage()
# ---- the sheets
for n in range(4 * count):
    i = first + n
    m, s = cv2.aruco.generateImageMarker(D, i, 8) < 128, 170 * mm / 8
    x0, y0 = (W - 8 * s) / 2, (H - 8 * s) / 2 + 4 * mm
    c.setFillGray(0)
    for r in range(8):
        k = 0
        while k < 8:   # joined runs, so no hairlines between squares
            if not m[r, k]: k += 1; continue
            e = k
            while e < 8 and m[r, e]: e += 1
            c.rect(x0 + k * s, y0 + (7 - r) * s - (.05 if r < 7 else 0), (e - k) * s, s + (.05 if r < 7 else 0), stroke=0, fill=1); k = e
    t = y0 + 8 * s
    c.setFillGray(.25); p = c.beginPath(); p.moveTo(x0 + 2 * mm, t + 13 * mm); p.lineTo(x0 + 12 * mm, t + 13 * mm); p.lineTo(x0 + 7 * mm, t + 21 * mm); p.close(); c.drawPath(p, stroke=0, fill=1)
    c.setFont('Helvetica-Bold', 21); c.drawString(x0 + 18 * mm, t + 14 * mm, 'MONSTER %d   %s' % (name + n // 4, WHERE[n % 4]))
    ring(W - 38 * mm, y0 - 25 * mm, 20, on=n % 4)
    c.setFillGray(.25); c.setFont('Helvetica-Bold', 14); c.drawString(x0, y0 - 17 * mm, 'Marker %d' % i)
    c.setFont('Helvetica', 9.5)
    c.drawString(x0, y0 - 23 * mm, 'Print at 100 %. The black square must measure 170 mm across.')
    c.drawString(x0, y0 - 28 * mm, 'Matte paper, flat on the wall, arrow up. 1 m side to side, 90 cm up and down.')
    c.showPage()
c.save()
