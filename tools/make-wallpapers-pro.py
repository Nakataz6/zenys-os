#!/usr/bin/env python3
"""Zenys OS Pro - още тапети: Аврора, Мрежа, Орбита и Код.

Употреба: python3 tools/make-wallpapers-pro.py
Нужно: python3-pil, python3-numpy
Записва в includes.chroot/usr/share/wallpapers/ZenysPro<Име>/ и artwork/.
"""
import math
import os
import random

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = os.path.join(ROOT, "includes.chroot")
ART = os.path.join(ROOT, "artwork")

INK = np.array((6, 7, 12), np.float32)
VIOLET = np.array((139, 92, 246), np.float32)
CYAN = np.array((34, 211, 238), np.float32)
MAGENTA = np.array((217, 70, 239), np.float32)
W, H = 3840, 2160


def grid():
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    return x / W, y / H


def glow(cx, cy, r, color, k):
    x, y = grid()
    d = np.sqrt((x - cx) ** 2 + ((y - cy) * H / W) ** 2)
    return (np.clip(1 - d / r, 0, 1) ** 2.2 * k)[..., None] * color


def to_img(a):
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).convert("RGBA")


def grain(img, amount=4):
    rnd = np.random.default_rng(3).normal(0, amount, (H, W, 1)).astype(np.float32)
    a = np.array(img.convert("RGB")).astype(np.float32) + rnd
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


def aurora():
    """Аврора: меки ленти светлина, които се извиват по диагонала."""
    x, y = grid()
    a = np.ones((H, W, 3), np.float32) * INK
    for i, (col, ph, amp, yc, wd, k) in enumerate((
            (VIOLET, 0.0, 0.10, 0.42, 0.055, 1.0),
            (CYAN, 1.7, 0.08, 0.55, 0.040, 0.85),
            (MAGENTA, 3.1, 0.12, 0.35, 0.030, 0.55),
            (CYAN, 4.4, 0.06, 0.66, 0.025, 0.45))):
        center = yc + amp * np.sin(x * 5.2 + ph) + 0.05 * np.sin(x * 13 + ph * 2) - (x - 0.5) * 0.25
        d = np.abs(y - center)
        band = np.exp(-(d / wd) ** 2)
        # „завеси“: вертикални лъчи над лентата
        rays = np.clip(1 - (center - y) / 0.28, 0, 1) * (y < center) * (0.55 + 0.45 * np.sin(x * 160 + ph) ** 2)
        a += (band * 1.0 + rays * 0.18 * band ** 0.15)[..., None] * col * k * 0.9
    a += glow(0.85, 0.15, 0.6, VIOLET, 0.25)
    # звезди
    img = to_img(a)
    d = ImageDraw.Draw(img)
    rnd = random.Random(11)
    for _ in range(700):
        sx, sy = rnd.random() * W, rnd.random() * H * 0.7
        r = rnd.choice((1, 1, 1.5, 2))
        d.ellipse([sx - r, sy - r, sx + r, sy + r], fill=(220, 225, 255, rnd.randint(40, 170)))
    return grain(img)


def grid_floor():
    """Мрежа: перспективна мрежа под хоризонт, сияние виолетово→циан."""
    x, y = grid()
    hz = 0.58
    a = np.ones((H, W, 3), np.float32) * INK
    a += glow(0.5, hz, 0.75, VIOLET, 0.75)
    a += glow(0.5, hz, 0.30, CYAN, 0.45)
    # линия на хоризонта
    a += (np.exp(-((y - hz) / 0.004) ** 2) * np.clip(1 - np.abs(x - 0.5) / 0.6, 0, 1))[..., None] * CYAN * 1.2
    img = to_img(a)
    lay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    Y0 = hz * H
    # хоризонтални линии с нарастващо разстояние
    for i in range(1, 40):
        t = (i / 40) ** 2.2
        yy = Y0 + t * (H - Y0) * 1.05
        al = int(40 + 160 * t)
        d.line([(0, yy), (W, yy)], fill=(140, 110, 255, min(255, al)), width=max(1, int(1 + 3 * t)))
    # лъчи към точката на хоризонта
    for i in range(-30, 31):
        xb = W / 2 + i * W / 18
        d.line([(W / 2 + i * 6, Y0), (xb, H)], fill=(60, 200, 240, 120), width=3)
    mask = Image.new("L", (W, H), 0)
    mp = np.zeros((H, W), np.uint8)
    yy = np.arange(H)[:, None]
    mp[:] = (np.clip((yy - Y0) / (H * 0.25), 0, 1) * 255).astype(np.uint8)
    mask = Image.fromarray(mp)
    lay.putalpha(Image.fromarray(np.minimum(np.array(lay.split()[3]), mp)))
    img = Image.alpha_composite(img, lay.filter(ImageFilter.GaussianBlur(4)))
    img = Image.alpha_composite(img, lay)
    # „слънце“ над хоризонта с ивици
    sun = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sun)
    R = 0.16 * H
    cx, cy = W / 2, Y0 - R * 0.35
    for k in range(int(R * 2)):
        yv = cy - R + k
        if yv > Y0:
            break
        half = math.sqrt(max(0, R * R - (yv - cy) ** 2))
        t = k / (2 * R)
        col = tuple(int(v) for v in VIOLET * (1 - t) + CYAN * t)
        gap = (yv > cy) and (int((yv - cy) / (R * 0.09)) % 2 == 1)
        if not gap:
            sd.line([(cx - half, yv), (cx + half, yv)], fill=col + (235,))
    img = Image.alpha_composite(img, sun.filter(ImageFilter.GaussianBlur(40)))
    img = Image.alpha_composite(img, sun)
    return grain(img, 3)


def orbit():
    """Орбита: светещи орбити и частици около ядро."""
    a = np.ones((H, W, 3), np.float32) * INK
    a += glow(0.62, 0.5, 0.55, VIOLET, 0.55)
    a += glow(0.62, 0.5, 0.12, CYAN, 0.9)
    img = to_img(a)
    cx, cy = 0.62 * W, 0.5 * H
    rnd = random.Random(5)
    for i in range(7):
        rx = (260 + i * 210) * W / 3840
        ry = rx * (0.36 + 0.03 * i)
        rot = -18 + i * 3
        lay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        d = ImageDraw.Draw(lay)
        t = i / 6
        col = tuple(int(v) for v in CYAN * (1 - t) + VIOLET * t)
        pts = []
        for s in range(721):
            th = s / 720 * 2 * math.pi
            px, py = rx * math.cos(th), ry * math.sin(th)
            c, sn = math.cos(math.radians(rot)), math.sin(math.radians(rot))
            pts.append((cx + px * c - py * sn, cy + px * sn + py * c))
        d.line(pts, fill=col + (150 - i * 12,), width=4)
        # планета по орбитата
        j = rnd.randint(0, 720)
        px, py = pts[j]
        rr = 10 + rnd.random() * 14
        d.ellipse([px - rr, py - rr, px + rr, py + rr], fill=col + (255,))
        img = Image.alpha_composite(img, lay.filter(ImageFilter.GaussianBlur(10)))
        img = Image.alpha_composite(img, lay)
    d = ImageDraw.Draw(img)
    for _ in range(900):
        sx, sy = rnd.random() * W, rnd.random() * H
        r = rnd.choice((1, 1, 1.5, 2, 2.5))
        d.ellipse([sx - r, sy - r, sx + r, sy + r], fill=(210, 215, 255, rnd.randint(30, 150)))
    return grain(img)


def code():
    """Код: абстрактни редове код като в миникарта, с осветени участъци."""
    a = np.ones((H, W, 3), np.float32) * INK
    a += glow(0.25, 0.3, 0.7, VIOLET, 0.35)
    a += glow(0.9, 0.9, 0.6, CYAN, 0.25)
    img = to_img(a)
    lay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    rnd = random.Random(21)
    cols = [(0.05, 0.30), (0.36, 0.62), (0.68, 0.95)]
    lh = 30
    palette = [(139, 92, 246), (34, 211, 238), (217, 70, 239), (160, 170, 200), (120, 130, 160)]
    for (x0, x1) in cols:
        y = 120 + rnd.randint(0, 200)
        indent = 0
        while y < H - 120:
            if rnd.random() < 0.12:
                y += lh
                continue
            indent = max(0, min(6, indent + rnd.choice((-1, 0, 0, 0, 1))))
            x = x0 * W + indent * 48
            end = x0 * W + (x1 - x0) * W * rnd.uniform(0.35, 1.0)
            while x < end:
                seg = rnd.randint(40, 220)
                c = rnd.choices(palette, weights=(2, 2, 1, 4, 5))[0]
                al = rnd.randint(70, 150)
                d.rounded_rectangle([x, y, min(end, x + seg), y + 12], radius=6, fill=c + (al,))
                x += seg + 22
            y += lh
    img = Image.alpha_composite(img, lay)
    # светеща ивица като курсор
    hl = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    hd = ImageDraw.Draw(hl)
    hd.rectangle([0, 0.56 * H, W, 0.56 * H + lh], fill=(139, 92, 246, 40))
    hd.rectangle([0.36 * W + 5 * 48 + 700, 0.56 * H - 4, 0.36 * W + 5 * 48 + 712, 0.56 * H + lh + 4], fill=(34, 211, 238, 230))
    img = Image.alpha_composite(img, hl.filter(ImageFilter.GaussianBlur(6)))
    img = Image.alpha_composite(img, hl)
    # винетка, за да не е натрапчив
    v = np.zeros((H, W, 4), np.uint8)
    xx, yy = grid()
    dd = np.sqrt((xx - 0.5) ** 2 + ((yy - 0.5) * 0.9) ** 2)
    v[..., 3] = (np.clip((dd - 0.25) / 0.5, 0, 1) * 200).astype(np.uint8)
    img = Image.alpha_composite(img, Image.fromarray(v, "RGBA"))
    return grain(img, 3)


SETS = [
    ("ZenysProAurora", "Zenys Pro Аврора", aurora),
    ("ZenysProGrid", "Zenys Pro Мрежа", grid_floor),
    ("ZenysProOrbit", "Zenys Pro Орбита", orbit),
    ("ZenysProCode", "Zenys Pro Код", code),
]


def main():
    for pid, name, fn in SETS:
        print(name, "...")
        big = fn().convert("RGB")
        big.resize((1920, 1080), Image.LANCZOS).save(os.path.join(ART, f"wallpaper-{pid}.jpg"), quality=88)
        base = os.path.join(INC, "usr/share/wallpapers", pid)
        os.makedirs(os.path.join(base, "contents/images"), exist_ok=True)
        for (w, h) in ((1920, 1080), (3840, 2160)):
            big.resize((w, h), Image.LANCZOS).save(os.path.join(base, f"contents/images/{w}x{h}.jpg"),
                                                   quality=88, optimize=True, progressive=True)
        big.resize((400, 225), Image.LANCZOS).save(os.path.join(base, "contents/screenshot.png"), optimize=True)
        with open(os.path.join(base, "metadata.json"), "w") as f:
            f.write('{\n    "KPlugin": {\n        "Authors": [ { "Name": "Zenys OS" } ],\n'
                    f'        "Id": "{pid}",\n        "License": "CC-BY-SA-4.0",\n'
                    f'        "Name": "{name}"\n    }}\n}}\n')


if __name__ == "__main__":
    main()
