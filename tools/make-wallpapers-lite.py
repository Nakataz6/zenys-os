#!/usr/bin/env python3
"""Zenys OS Lite - тапет „Утро в планината“ (хълмове при изгрев).

Употреба: python3 tools/make-wallpapers-lite.py
Нужно: python3-pil, python3-numpy
Записва:
  includes.chroot/usr/share/wallpapers/ZenysLite/      (тапетът в 4 размера)
  includes.chroot/usr/share/zenys/login-background-lite.jpg
  includes.chroot/usr/share/plasma/look-and-feel/org.zenys.lite.desktop/contents/previews/
"""
import math
import os

import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = os.path.join(ROOT, "includes.chroot")
W, H = 3840, 2160
rng = np.random.default_rng(7)


def lerp(a, b, t):
    return a + (b - a) * t


def col(h):
    h = h.lstrip("#")
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], np.float32)


def ramp(t, stops):
    """t: масив 0..1; stops: [(позиция, цвят)]"""
    out = np.zeros(t.shape + (3,), np.float32)
    for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
        m = (t >= p0) & (t <= p1)
        k = ((t[m] - p0) / max(p1 - p0, 1e-6))[:, None]
        k = k * k * (3 - 2 * k)
        out[m] = lerp(c0, c1, k)
    out[t < stops[0][0]] = stops[0][1]
    out[t > stops[-1][0]] = stops[-1][1]
    return out


y, x = np.mgrid[0:H, 0:W].astype(np.float32)
u, v = x / W, y / H

# ---- небе: синьо-виолетово горе, розово и оранжево към хоризонта
sky = ramp(v, [(0.0, col("#4b5fe0")), (0.22, col("#7b63e6")), (0.38, col("#c56ad6")),
               (0.50, col("#ff8a7a")), (0.58, col("#ffb36b"))])
SX, SY = 0.72, 0.535
d = np.sqrt(((u - SX) * W / H) ** 2 + (v - SY) ** 2)
glow = np.exp(-d * 4.2)[..., None]
sky = lerp(sky, col("#ffcf8a"), np.clip(glow * 0.85, 0, 1))
sky = lerp(sky, col("#fff3d6"), np.clip(np.exp(-d * 18)[..., None], 0, 1))

# ---- облаци: тънки розови ивици
cl = np.zeros((H, W), np.float32)
for i in range(16):
    cy = rng.uniform(0.14, 0.44)
    cx = rng.uniform(-0.1, 1.0)
    ln = rng.uniform(0.18, 0.45)
    th = rng.uniform(0.004, 0.012)
    tilt = rng.uniform(-0.05, 0.02)
    yy = v - (cy + (u - cx) * tilt + 0.012 * np.sin((u - cx) * 9 + i))
    band = np.exp(-(yy / th) ** 2) * np.clip(1 - np.abs((u - cx - ln / 2) / (ln / 2)), 0, 1) ** 0.7
    cl = np.maximum(cl, band * rng.uniform(0.35, 0.8))
cl = np.array(Image.fromarray((cl * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(10)),
              np.float32) / 255
cloud_c = lerp(col("#f39ad0"), col("#ffd1a0"), np.clip(1 - np.abs(v - 0.42) * 4, 0, 1)[..., None])
img = lerp(sky, cloud_c, cl[..., None] * 0.65)

# ---- слънце точно над билото
sun = np.clip(1 - (d - 0.018) / 0.004, 0, 1)[..., None]
img = lerp(img, col("#fff6e0"), sun)

# ---- хълмове: от далечни (светли, виолетови) към близки (тъмносини)
layers = [
    (0.560, 0.035, col("#7a62d6"), col("#a98ae6")),
    (0.620, 0.060, col("#5a55cf"), col("#8a7ee6")),
    (0.700, 0.085, col("#3b47c0"), col("#6a78e6")),
    (0.800, 0.100, col("#26339e"), col("#4f66dc")),
    (0.910, 0.110, col("#141f6a"), col("#2f48b6")),
]
for n, (base, amp, dark, light) in enumerate(layers):
    ph = rng.uniform(0, 6.28, 4)
    fr = rng.uniform(0.7, 1.4)
    ridge = base - amp * (0.55 * np.sin(u * math.pi * fr + ph[0])
                          + 0.30 * np.sin(u * math.pi * fr * 2.3 + ph[1])
                          + 0.15 * np.sin(u * math.pi * fr * 4.1 + ph[2])
                          + 0.03 * np.sin(u * math.pi * 23 + ph[3]))
    # хълмът под слънцето е малко по-нисък отляво, за да се вижда изгревът
    inside = v >= ridge
    depth = np.clip((v - ridge) / 0.12, 0, 1)
    # светлина от слънцето по билото, мъгла в долината
    lit = np.clip(1 - np.abs(u - SX) * 1.6, 0, 1) * (1 - n / len(layers)) * 0.5
    c = lerp(light, dark, depth[..., None] ** 0.6)
    c = lerp(c, col("#ffb48a"), (lit * np.exp(-((v - ridge) / 0.01) ** 2))[..., None] * 0.8)
    edge = np.clip((v - ridge) * H / 2.0, 0, 1)[..., None]
    img = np.where(inside[..., None], lerp(img, c, edge), img)
    # мъгла над следващия пласт
    fog = np.exp(-np.clip(ridge + 0.05 - v, 0, None) / 0.03) * (v < ridge + 0.05) * (v > ridge - 0.04)
    img = lerp(img, col("#b9a6f0") if n < 3 else col("#7b8ff0"), (fog * 0.10)[..., None])

# ---- лека винетка и зърно
vig = 1 - 0.18 * (((u - 0.5) * 1.3) ** 2 + ((v - 0.55) * 1.1) ** 2)
img = img * vig[..., None]
img += rng.normal(0, 1.4, img.shape).astype(np.float32)
img = np.clip(img, 0, 255).astype(np.uint8)
big = Image.fromarray(img, "RGB")

wd = os.path.join(INC, "usr/share/wallpapers/ZenysLite")
os.makedirs(os.path.join(wd, "contents/images"), exist_ok=True)
for (w, h) in [(1920, 1080), (1920, 1200), (2560, 1440), (3840, 2160)]:
    sc = max(w / W, h / H)
    im = big.resize((round(W * sc), round(H * sc)), Image.LANCZOS)
    l, t = (im.width - w) // 2, (im.height - h) // 2
    im.crop((l, t, l + w, t + h)).save(os.path.join(wd, f"contents/images/{w}x{h}.jpg"), quality=90)
with open(os.path.join(wd, "metadata.json"), "w", encoding="utf-8") as f:
    f.write('{\n    "KPlugin": {\n        "Authors": [ { "Name": "Zenys OS" } ],\n'
            '        "Id": "ZenysLite",\n        "License": "CC-BY-SA-4.0",\n'
            '        "Name": "Zenys Lite · Утро в планината",\n'
            '        "Name[bg]": "Zenys Lite · Утро в планината"\n    }\n}\n')
big.resize((1920, 1080), Image.LANCZOS).save(os.path.join(wd, "contents/screenshot.jpg"), quality=85)

big.resize((1920, 1080), Image.LANCZOS).filter(ImageFilter.GaussianBlur(3)).save(
    os.path.join(INC, "usr/share/zenys/login-background-lite.jpg"), quality=88)

pv = os.path.join(INC, "usr/share/plasma/look-and-feel/org.zenys.lite.desktop/contents/previews")
os.makedirs(pv, exist_ok=True)
big.resize((1920, 1080), Image.LANCZOS).save(os.path.join(pv, "fullscreenpreview.jpg"), quality=85)
big.resize((600, 338), Image.LANCZOS).save(os.path.join(pv, "preview.png"))
print("готово:", wd)
