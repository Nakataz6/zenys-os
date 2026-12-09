#!/usr/bin/env python3
# Zenys OS - въжето, по което Зени се спуска на екрана при стартиране (rope.png във всяка тема).
# Усукано въже: редуващи се наклонени ивици, светъл ръб и мека сянка. Употреба: python3 tools/make-plymouth-rope.py
import os
from PIL import Image, ImageDraw, ImageFilter
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
TH = os.path.join(ROOT, 'includes.chroot/usr/share/plymouth/themes')
W, H, S = 14, 1400, 4          # 14 px широко (после се мащабира), рисува се 4 пъти по-голямо
w, h = W * S, H * S
im = Image.new('RGBA', (w, h), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
x0, x1 = 3 * S, w - 3 * S       # самото въже, с място за сянката
d.rectangle((x0, 0, x1, h), fill=(176, 132, 78, 255))
step = 7 * S                     # усукване: наклонени тъмни ивици
for y in range(-step * 2, h + step, step):
    d.polygon([(x0, y), (x1, y - 4 * S), (x1, y - 1 * S), (x0, y + 3 * S)], fill=(120, 84, 44, 255))
    d.line([(x0, y + 3 * S), (x1, y - 1 * S)], fill=(214, 176, 118, 255), width=S)
d.rectangle((x0, 0, x0 + S, h), fill=(225, 190, 135, 255))     # светъл ръб
d.rectangle((x1 - S, 0, x1, h), fill=(92, 62, 30, 255))        # тъмен ръб
sh = Image.new('RGBA', (w, h), (0, 0, 0, 0))
ImageDraw.Draw(sh).rectangle((x0 + 2 * S, 0, x1 + 2 * S, h), fill=(0, 0, 0, 90))
sh = sh.filter(ImageFilter.GaussianBlur(2 * S))
out = Image.alpha_composite(sh, im).resize((W, H), Image.LANCZOS)
for t in sorted(os.listdir(TH)):
    if t.startswith('zenys') and os.path.isdir(os.path.join(TH, t)):
        out.save(os.path.join(TH, t, 'rope.png'))
        print(t)
