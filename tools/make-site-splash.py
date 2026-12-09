#!/usr/bin/env python3
# Zenys OS - снимките „Зареждане“ за сайта, сглобени от истинските файлове на екрана при стартиране
# (Plymouth) със същите позиции като в скрипта: логото на изданието, „Добре дошли“, кръгът и Зени в ъгъла.
# Употреба: python3 tools/make-site-splash.py
import math, os
from PIL import Image

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
TH = os.path.join(ROOT, 'includes.chroot/usr/share/plymouth/themes')
OUT = {  # тема -> (голяма снимка, малка снимка)
    'zenys': ('docs/assets/shots/splash.jpg', 'docs/assets/shots/splash-s.jpg'),
    'zenys-pro': ('docs/assets/pro/shots/splash.jpg', 'docs/assets/pro/shots/splash-s.jpg'),
    'zenys-lite': ('docs/assets/lite/splash.jpg', 'docs/assets/lite/splash-s.jpg'),
    'zenys-lyptto': ('docs/assets/lyptto/splash.jpg', 'docs/assets/lyptto/splash-s.jpg'),
    'zenys-security': ('docs/assets/security/splash.jpg', 'docs/assets/security/splash-s.jpg'),
}
SW, SH, K = 1920, 1080, 1.0

def load(th, n): return Image.open(os.path.join(TH, th, n)).convert('RGBA')
def scale(im, f): return im.resize((round(im.width * f), round(im.height * f)), Image.LANCZOS)

for th, (big, small) in OUT.items():
    c = load(th, 'background.png').resize((SW, SH))
    title = load(th, 'zenys.png'); wel = load(th, 'welcome.png'); spin = load(th, 'spinner.png')
    zk = K * 0.62
    body = scale(load(th, 'zeni.png'), zk); arm = scale(load(th, 'zeni-arm.png'), zk)
    ty = SH * 0.50 - title.height / 2
    bw, bh, aw = body.width, body.height, arm.width
    zx = SW - bw - 70 * K; zy = SH - bh - 40 * K
    shx = zx + bw * 96 / 120; shy = zy + bh * 78 / 132
    # Зени маха (ръката е под тялото)
    a = arm.rotate(-math.degrees(0.40 - 0.15), resample=Image.BICUBIC)
    c.alpha_composite(a, (round(shx - aw / 2), round(shy - aw / 2)))
    c.alpha_composite(body, (round(zx), round(zy)))
    c.alpha_composite(title, (round(SW / 2 - title.width / 2), round(ty)))
    c.alpha_composite(wel, (round(SW / 2 - wel.width / 2), round(ty + title.height * 0.92)))
    s = spin.rotate(-120, resample=Image.BICUBIC)
    c.alpha_composite(s, (round(SW / 2 - s.width / 2), round(SH * 0.80)))
    rgb = c.convert('RGB')
    rgb.resize((1600, 900), Image.LANCZOS).save(os.path.join(ROOT, big), quality=86, progressive=True, optimize=True)
    rgb.resize((640, 360), Image.LANCZOS).save(os.path.join(ROOT, small), quality=84, progressive=True, optimize=True)
    print(th, '->', big)
