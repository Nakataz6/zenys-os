#!/usr/bin/env python3
"""Zenys OS Lyppo Security - тапет „Код“: падащ шестнадесетичен код, мрежа от шестоъгълници,
писти като на платка и бледо очертание на щита, в неоново зелено върху почти черно.

Употреба: python3 tools/make-wallpapers-security.py   (след tools/make-edition-logos.js)
Нужно: python3-pil, python3-numpy, шрифт DejaVu Sans Mono
Записва:
  includes.chroot/usr/share/wallpapers/ZenysSecurity/          (тапетът в 4 размера)
  includes.chroot/usr/share/zenys/login-background-security.jpg
  includes.chroot/usr/share/plasma/look-and-feel/org.zenys.security.desktop/contents/previews/
  includes.chroot/usr/share/plymouth/themes/zenys-security/background.png
  includes.chroot/usr/share/zenys/calamares/branding/zenys-security/ (slide-bg, welcome, logo, icon)
"""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = os.path.join(ROOT, "includes.chroot")
W, H = 3840, 2160
rng = np.random.default_rng(23)
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"


def col(h):
    h = h.lstrip("#")
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], np.float32)


def lerp(a, b, t):
    return a + (b - a) * t


y, x = np.mgrid[0:H, 0:W].astype(np.float32)
u, v = x / W, y / H

# фон: почти черно, към тъмно зелено долу вдясно
t = np.clip(0.5 * u + 0.5 * v, 0, 1)[..., None]
img = lerp(col("#020504"), col("#04110b"), t)
for cx, cy, r, c, a in [(0.74, 0.42, 0.42, "#16a34a", 0.22), (0.15, 0.85, 0.30, "#0d9488", 0.16),
                        (0.40, 0.10, 0.25, "#14532d", 0.20)]:
    d = np.sqrt(((u - cx) * W / H) ** 2 + (v - cy) ** 2)
    img = lerp(img, col(c), (np.exp(-(d / r) ** 2) * a)[..., None])


def layer():
    return Image.new("L", (W, H), 0)


# мрежа от шестоъгълници (едва личи, по-ясна около щита)
hexl = layer()
dh = ImageDraw.Draw(hexl)
R = 70
hw = math.sqrt(3) * R
for row in range(-1, int(H / (1.5 * R)) + 2):
    for c in range(-1, int(W / hw) + 2):
        cx = c * hw + (hw / 2 if row % 2 else 0)
        cy = row * 1.5 * R
        pts = [(cx + R * math.cos(math.radians(60 * k - 30)), cy + R * math.sin(math.radians(60 * k - 30))) for k in range(7)]
        dh.line(pts, fill=255, width=2)
hexa = np.asarray(hexl, np.float32) / 255
focus = np.exp(-(((u - 0.72) * W / H) ** 2 + (v - 0.45) ** 2) / 0.22)
img = lerp(img, col("#22c55e"), (hexa * (0.03 + 0.10 * focus))[..., None])

# падащ код: колони с шестнадесетични знаци, по-ярка „глава“ и избледняваща опашка
code = layer()
heads = layer()
dc, dhd = ImageDraw.Draw(code), ImageDraw.Draw(heads)
fs = 30
font = ImageFont.truetype(FONT, fs)
glyphs = "0123456789ABCDEF<>/{}[]#$%=*:;"
colw = 36
for cx in range(0, W, colw):
    if rng.random() > 0.42:
        continue
    for _ in range(rng.integers(1, 3)):
        n = int(rng.integers(8, 34))
        top = int(rng.integers(-n * fs, H))
        for i in range(n):
            yy = top + i * fs
            if yy < -fs or yy > H:
                continue
            ch = glyphs[int(rng.integers(0, len(glyphs)))]
            a = (i + 1) / n
            # колоните са по-плътни вляво и избледняват към щита вдясно
            side = 1.0 - 0.65 * (cx / W)
            dc.text((cx, yy), ch, font=font, fill=int(255 * a ** 1.6 * side))
        hy = top + (n - 1) * fs
        if 0 <= hy <= H:
            dhd.text((cx, hy), glyphs[int(rng.integers(0, 16))], font=font, fill=int(255 * (1.0 - 0.6 * cx / W)))
codea = np.asarray(code, np.float32) / 255
heada = np.asarray(heads, np.float32) / 255
glow = np.asarray(code.filter(ImageFilter.GaussianBlur(6)), np.float32) / 255
img = lerp(img, col("#16a34a"), np.clip(glow * 0.35, 0, 1)[..., None])
img = lerp(img, col("#22c55e"), np.clip(codea * 0.42, 0, 1)[..., None])
hg = np.asarray(heads.filter(ImageFilter.GaussianBlur(8)), np.float32) / 255
img = lerp(img, col("#86efac"), np.clip(hg * 0.8, 0, 1)[..., None])
img = lerp(img, col("#dcfce7"), np.clip(heada * 0.75, 0, 1)[..., None])

# бледо очертание на щита (като в логото), с мек ореол
sh = layer()
ds = ImageDraw.Draw(sh)
sx, sy, sc = 0.72 * W, 0.45 * H, 13.0


def P(px, py):
    return (sx + (px - 50) * sc, sy + (py - 50) * sc)


shield = [P(50, 9), P(84, 20), P(84, 46)]
for k in range(1, 21):
    tt = k / 20
    shield.append(P(84 - 34 * tt ** 1.2, 46 + 46 * math.sin(tt * math.pi / 2)))
for k in range(1, 21):   # лявата страна е огледална на дясната
    ss = 1 - k / 20
    shield.append(P(16 + 34 * ss ** 1.2, 46 + 46 * math.sin(ss * math.pi / 2)))
shield += [P(16, 20), P(50, 9)]
ds.line(shield, fill=255, width=10, joint="curve")
inside = layer()
ImageDraw.Draw(inside).polygon(shield, fill=255)
ins = np.asarray(inside.filter(ImageFilter.GaussianBlur(18)), np.float32) / 255
# вътре в щита: по-тъмно и без писти и код, за да личи формата
img = img * (1 - 0.35 * ins)[..., None]
sha = np.asarray(sh, np.float32) / 255
shg = np.asarray(sh.filter(ImageFilter.GaussianBlur(28)), np.float32) / 255
img = lerp(img, col("#22c55e"), np.clip(shg * 0.55 + sha * 0.28, 0, 1)[..., None])

# писти като на платка: хоризонтални линии с чупки под 45° и точки в краищата
tr = layer()
dt = ImageDraw.Draw(tr)
for _ in range(26):
    yy = float(rng.uniform(0.12, 0.88) * H)
    xx = float(rng.uniform(0.50, 0.70) * W)
    pts = [(xx, yy)]
    for _ in range(int(rng.integers(2, 4))):
        L = float(rng.uniform(120, 420))
        xx += L
        pts.append((xx, yy))
        if rng.random() < 0.6:
            dy = float(rng.choice([-1, 1]) * rng.uniform(40, 120))
            xx += abs(dy); yy += dy
            pts.append((xx, yy))
    dt.line(pts, fill=255, width=3)
    for (px, py) in (pts[0], pts[-1]):
        dt.ellipse([px - 9, py - 9, px + 9, py + 9], outline=255, width=3)
tra = np.asarray(tr, np.float32) / 255
trg = np.asarray(tr.filter(ImageFilter.GaussianBlur(7)), np.float32) / 255
img = lerp(img, col("#22c55e"), (np.clip(trg * 0.45 + tra * 0.35, 0, 1) * (1 - ins))[..., None] * 0.55)

vig = 1 - 0.30 * (((u - 0.5) * 1.25) ** 2 + ((v - 0.5) * 1.25) ** 2)
img = np.clip(img * vig[..., None] + rng.normal(0, 1.0, img.shape), 0, 255).astype(np.uint8)
big = Image.fromarray(img, "RGB")

wd = os.path.join(INC, "usr/share/wallpapers/ZenysSecurity")
os.makedirs(os.path.join(wd, "contents/images"), exist_ok=True)
for (w, h) in [(1920, 1080), (1920, 1200), (2560, 1440), (3840, 2160)]:
    s = max(w / W, h / H)
    im = big.resize((round(W * s), round(H * s)), Image.LANCZOS)
    left, top = (im.width - w) // 2, (im.height - h) // 2
    im.crop((left, top, left + w, top + h)).save(os.path.join(wd, f"contents/images/{w}x{h}.jpg"), quality=90)
with open(os.path.join(wd, "metadata.json"), "w", encoding="utf-8") as f:
    f.write('{\n    "KPlugin": {\n        "Authors": [ { "Name": "Zenys OS" } ],\n'
            '        "Id": "ZenysSecurity",\n        "License": "CC-BY-SA-4.0",\n'
            '        "Name": "Zenys Lyppo Security · Код",\n        "Name[bg]": "Zenys Lyppo Security · Код"\n    }\n}\n')
small = big.resize((1920, 1080), Image.LANCZOS)
small.save(os.path.join(wd, "contents/screenshot.jpg"), quality=85)
small.filter(ImageFilter.GaussianBlur(3)).save(os.path.join(INC, "usr/share/zenys/login-background-security.jpg"), quality=88)
pv = os.path.join(INC, "usr/share/plasma/look-and-feel/org.zenys.security.desktop/contents/previews")
os.makedirs(pv, exist_ok=True)
small.save(os.path.join(pv, "fullscreenpreview.jpg"), quality=85)
big.resize((600, 338), Image.LANCZOS).save(os.path.join(pv, "preview.png"))

# екран при стартиране: тапетът, по-тъмен, за да се чете логото
ply = os.path.join(INC, "usr/share/plymouth/themes/zenys-security")
ImageEnhance.Brightness(small).enhance(0.72).save(os.path.join(ply, "background.png"))

# инсталатор: фон на слайдовете, приветствие, лого и икона
cb = os.path.join(INC, "usr/share/zenys/calamares/branding/zenys-security")
ImageEnhance.Brightness(big.resize((1280, 720), Image.LANCZOS)).enhance(0.55).save(os.path.join(cb, "slide-bg.png"))
logo = Image.open(os.path.join(ROOT, "artwork/zenys-security-logo-512.png")).convert("RGBA")
wel = ImageEnhance.Brightness(big.resize((800, 450), Image.LANCZOS)).enhance(0.8).convert("RGBA")
lg = logo.resize((250, 250), Image.LANCZOS)
wel.alpha_composite(lg, ((800 - 250) // 2, (450 - 250) // 2))
wel.convert("RGB").save(os.path.join(cb, "welcome.png"))
logo.resize((128, 128), Image.LANCZOS).save(os.path.join(cb, "logo.png"))
logo.resize((64, 64), Image.LANCZOS).save(os.path.join(cb, "icon.png"))
print("готово:", wd)
