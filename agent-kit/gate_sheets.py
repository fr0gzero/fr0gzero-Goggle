#!/usr/bin/env python3
"""Printed race sheets: 80 is the start, 81 the finish, 82 to 89 are checkpoints. A4, one a page, black square 190 mm.

    python3 gate_sheets.py gates.pdf 80 81 82 83 84

Needs reportlab (pip install reportlab). The patterns are read from src/ar/ar_codes.inc next to this folder (AprilTag 36h11,
see agent-kit/licences/APRILTAG_LICENCE.txt). Print at 100 % and measure the square.
"""
import re
import sys
from pathlib import Path

from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.pdfgen.canvas import Canvas


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    out = sys.argv[1]
    try:
        ids = [int(a) for a in sys.argv[2:]]
    except ValueError:
        sys.exit("sheet numbers only, 0 to 99")
    if any(i < 0 or i > 99 for i in ids):
        sys.exit("sheet numbers are 0 to 99")
    if any(i > 89 for i in ids):
        print("NOTE: race mode does not look for sheets 90 to 99: it has room for 64 numbers and takes 80 to 89 first, then the lowest.")
    source = Path(__file__).resolve().parent.parent / "src/ar/ar_codes.inc"
    codes = [int(x, 16) for x in re.findall(r"0x([0-9a-f]+)ull", source.read_text())]
    assert len(codes) == 100
    c = Canvas(out, pagesize=A4)
    c.setTitle("fr0gOS race sheets")
    for i in ids:
        word = {80: "START", 81: "FINISH"}.get(i, "GATE %d" % i)
        bits, cell, cx, cy = codes[i], 190 / 8, 105, 162
        c.setFillGray(0)
        for row in range(8):
            for col in range(8):
                if 0 < row < 7 and 0 < col < 7 and (bits >> (35 - 6 * (row - 1) - (col - 1))) & 1:
                    continue
                c.rect((cx + (col - 4) * cell) * mm, (cy + (3 - row) * cell) * mm, cell * mm + 0.008, cell * mm + 0.008, fill=1, stroke=0)
        c.setFont("Helvetica-Bold", 44)
        c.drawCentredString(105 * mm, 26 * mm, word)
        c.setFont("Helvetica", 10)
        c.drawString(12 * mm, 285 * mm, "TOP")
        c.drawRightString(198 * mm, 285 * mm, str(i))
        c.drawCentredString(105 * mm, 15 * mm, "Sheet %d. Print at 100%%: the black square is 190 mm. Hang it facing you, beside the gap." % i)
        c.showPage()
    c.save()
    print("%s: %d pages" % (out, len(ids)))


if __name__ == "__main__":
    main()
