#!/usr/bin/env python3
"""Zenys OS Lyptto (за лаптопи) - тапет „Бриз“: тюркоазени ленти върху тъмно индиго.

Употреба: python3 tools/make-wallpapers-lyptto.py
Нужно: python3-pil, python3-numpy
Записва:
  includes.chroot/usr/share/wallpapers/ZenysLyptto/      (тапетът в 4 размера)
  includes.chroot/usr/share/zenys/login-background-lyptto.jpg
  includes.chroot/usr/share/plasma/look-and-feel/org.zenys.lyptto.desktop/contents/previews/
"""
import os

import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = os.path.join(ROOT, "includes.chroot")
W, H = 3840, 2160
rng = np.random.default_rng(11)


def col(h):
    h = h.lstrip("#")
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], np.float32)


def lerp(a, b, t):
    return a + (b - a) * t


y, x = np.mgrid[0:H, 0:W].astype(np.float32)
u, v = x / W, y / H

# фон: тъмно индиго горе вляво, по-светло синьо-тюркоазено долу вдясно
t = np.clip(0.55 * u + 0.45 * v, 0, 1)[..., None]
img = lerp(col("#0a1030"), col("#0d2a4a"), t)
img = lerp(img, col("#0f3d55"), np.clip((u + v - 1.1) * 1.4, 0, 1)[..., None])

# меки светлини
for cx, cy, r, c, a in [(0.78, 0.30, 0.35, "#14b8a6", 0.35), (0.22, 0.80, 0.30, "#6366f1", 0.30),
                        (0.55, 0.62, 0.22, "#22d3ee", 0.18)]:
    d = np.sqrt(((u - cx) * W / H) ** 2 + (v - cy) ** 2)
    img = lerp(img, col(c), (np.exp(-(d / r) ** 2) * a)[..., None])

# ленти („бриз“): плавни криви с ярък ръб и мека сянка
ribbons = [(0.58, 0.10, 1.1, "#2dd4bf", 0.55), (0.64, 0.12, 0.9, "#22d3ee", 0.45),
           (0.70, 0.09, 1.3, "#818cf8", 0.40), (0.52, 0.07, 1.6, "#5eead4", 0.30),
           (0.76, 0.11, 0.8, "#38bdf8", 0.35)]
for base, amp, fr, c, a in ribbons:
    ph = rng.uniform(0, 6.28, 2)
    yc = base + amp * np.sin(u * np.pi * fr + ph[0]) + 0.03 * np.sin(u * np.pi * fr * 3.2 + ph[1]) - 0.18 * (u - 0.5)
    th = 0.035 + 0.025 * np.sin(u * np.pi * 1.7 + ph[1]) ** 2
    dd = (v - yc) / th
    body = np.exp(-dd ** 2) * a
    edge = np.exp(-((v - (yc - th * 0.9)) / 0.0025) ** 2) * a * 1.6
    img = lerp(img, col(c), np.clip(body * 0.55, 0, 1)[..., None])
    img = lerp(img, col("#e0fffb"), np.clip(edge * 0.6, 0, 1)[..., None])

# искри
sp = np.zeros((H, W), np.float32)
for _ in range(260):
    px, py = rng.integers(0, W), rng.integers(int(H * 0.25), H)
    sp[py, px] = rng.uniform(0.4, 1.0)
sp = np.array(Image.fromarray((sp * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(3)), np.float32) / 255 * 6
img = lerp(img, col("#ccfbf1"), np.clip(sp, 0, 1)[..., None] * 0.8)

vig = 1 - 0.22 * (((u - 0.5) * 1.2) ** 2 + ((v - 0.5) * 1.2) ** 2)
img = np.clip(img * vig[..., None] + rng.normal(0, 1.2, img.shape), 0, 255).astype(np.uint8)
big = Image.fromarray(img, "RGB")

wd = os.path.join(INC, "usr/share/wallpapers/ZenysLyptto")
os.makedirs(os.path.join(wd, "contents/images"), exist_ok=True)
for (w, h) in [(1920, 1080), (1920, 1200), (2560, 1440), (3840, 2160)]:
    sc = max(w / W, h / H)
    im = big.resize((round(W * sc), round(H * sc)), Image.LANCZOS)
    l, tp = (im.width - w) // 2, (im.height - h) // 2
    im.crop((l, tp, l + w, tp + h)).save(os.path.join(wd, f"contents/images/{w}x{h}.jpg"), quality=90)
with open(os.path.join(wd, "metadata.json"), "w", encoding="utf-8") as f:
    f.write('{\n    "KPlugin": {\n        "Authors": [ { "Name": "Zenys OS" } ],\n'
            '        "Id": "ZenysLyptto",\n        "License": "CC-BY-SA-4.0",\n'
            '        "Name": "Zenys Lyptto · Бриз",\n        "Name[bg]": "Zenys Lyptto · Бриз"\n    }\n}\n')
small = big.resize((1920, 1080), Image.LANCZOS)
small.save(os.path.join(wd, "contents/screenshot.jpg"), quality=85)
small.filter(ImageFilter.GaussianBlur(3)).save(os.path.join(INC, "usr/share/zenys/login-background-lyptto.jpg"), quality=88)
pv = os.path.join(INC, "usr/share/plasma/look-and-feel/org.zenys.lyptto.desktop/contents/previews")
os.makedirs(pv, exist_ok=True)
small.save(os.path.join(pv, "fullscreenpreview.jpg"), quality=85)
big.resize((600, 338), Image.LANCZOS).save(os.path.join(pv, "preview.png"))
print("готово:", wd)
