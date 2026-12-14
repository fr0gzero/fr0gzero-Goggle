from common import frame
import livery
from PIL import Image, ImageDraw, ImageFont
F = ImageFont.truetype('/usr/share/fonts/truetype/google-fonts/Poppins-Bold.ttf', 30)
names = ['Stack', 'Plate', 'Wordmark', 'Original']
lefts = []
for v in (1, 2, 3, 4):
    L, R = livery.livery_C(v)
    lefts.append(L)
    frame(L, R).save('livC_logo%d.png' % v)
sheet = Image.new('RGB', (4 * 280 + 40, 140 + 560), (18, 19, 22))
d = ImageDraw.Draw(sheet)
d.text((30, 18), '4-2 Telemetry - logo options', font=F, fill=(240, 240, 240))
for i, L in enumerate(lefts):
    x = 30 + i * 280
    d.text((x, 70), '%d  %s' % (i + 1, names[i]), font=F, fill=(255, 120, 60))
    sheet.paste(L.crop((0, 0, 240, 540)), (x, 130))
sheet.save('logo_sheet.png')
