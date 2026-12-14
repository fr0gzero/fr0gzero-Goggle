import os
"""Shared sample flight + compositing for the fused HUD mock-ups (1080p goggle frame)."""
from PIL import Image
import math, random

KIT = os.environ.get('FR0G_KIT', 'Arcade')   # the FrogZero-Arcade kit folder

# one sample moment mid-flight
DATA = dict(
    thr=68, g=2.4, gpk=4.4, mot=[20840, 21120, 20680, 20920], tim='1:42', tenths=7,
    cell=3.78, mah=384, amps=12.4, lq=98, dbm=-62, vid=7, ch='R1', fc=54, vtx='200mW', vtxt=41,
    mode='ACRO', air=True, armed=True, rec=True,
    thr_st=0.36, yaw=-0.14, roll=0.42, pitch=0.22,
    log=[('1:38', 'FLIP', '', 'trick'), ('1:21', 'ROLL', 'X2', 'trick'), ('0:57', 'PB', 'SPIN X3', 'pb'),
         ('0:44', 'AIR', 'ON', 'on'), ('0:12', 'ARMED', '', 'arm')],
    gog='7.9V', clock='20:14',
)
random.seed(7)
# a G trace and stick trails that look like real flying
GTRACE = [1 + 0.25 * math.sin(i * 0.35) + (1.4 * math.exp(-((i - 30) / 4) ** 2)) + 0.9 * math.exp(-((i - 52) / 3) ** 2) + random.uniform(-0.12, 0.12) for i in range(64)]
CTRACE = [4.15 - 0.0058 * i + 0.05 * math.sin(i * 0.9) * (i % 7 == 0) - (0.09 if i in (30, 31, 52) else 0) for i in range(64)]
TRAIL_L = [(0.36 - 0.05 * k + 0.03 * math.sin(k), -0.14 + 0.06 * math.sin(k * 0.7)) for k in range(8)]
TRAIL_R = [(0.42 - 0.07 * k, 0.22 - 0.04 * k + 0.05 * math.sin(k)) for k in range(8)]


def background():
    f = Image.open(KIT + '/preview/field.png').convert('RGB').resize((1440, 1080), Image.BICUBIC)
    im = Image.new('RGB', (1920, 1080), (0, 0, 0))
    im.paste(f, (240, 0))
    return im


def frame(left, right, title=None):
    im = background()
    im.paste(left, (0, 0))
    im.paste(right, (1680, 0))
    return im
