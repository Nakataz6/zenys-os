#!/usr/bin/env python3
"""Zenys OS - въртящият се кръг под логото на екрана при стартиране (Plymouth).
Пръстен с дъга, която избледнява към опашката; скриптът го върти. Цветът е според изданието.
Употреба: python3 tools/make-spinners.py
"""
import math
import os

from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
T = os.path.join(ROOT, "includes.chroot/usr/share/plymouth/themes")
COLORS = {"zenys": ((255, 212, 92), (242, 140, 28)), "zenys-pro": ((167, 139, 250), (34, 211, 238)),
          "zenys-lite": ((255, 177, 153), (232, 121, 169)), "zenys-lyptto": ((153, 246, 228), (20, 184, 166)),
          "zenys-security": ((187, 247, 208), (22, 163, 74))}
S = 4  # рисуваме 4 пъти по-голямо и смаляваме, за гладки ръбове
N, R, W = 100, 38, 8

for theme, (c1, c2) in COLORS.items():
    big = Image.new("RGBA", (N * S, N * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    c = N * S / 2
    # бледа писта
    d.ellipse([c - R * S, c - R * S, c + R * S, c + R * S], outline=(255, 255, 255, 46), width=int(W * S))
    # дъга 280° с избледняваща опашка и цвят от c2 към c1
    steps = 140
    for i in range(steps):
        f = i / (steps - 1)
        a0 = -90 + f * 280
        col = tuple(int(c2[j] + (c1[j] - c2[j]) * f) for j in range(3)) + (int(50 + 205 * f ** 1.2),)
        d.arc([c - R * S, c - R * S, c + R * S, c + R * S], a0, a0 + 280 / steps + 1, fill=col, width=int(W * S))
    # светла глава на дъгата
    a = math.radians(-90 + 280)
    hx, hy = c + R * S * math.cos(a), c + R * S * math.sin(a)
    d.ellipse([hx - W * S / 2, hy - W * S / 2, hx + W * S / 2, hy + W * S / 2], fill=c1 + (255,))
    im = big.resize((N, N), Image.LANCZOS)
    glow = im.filter(ImageFilter.GaussianBlur(3))
    out = Image.alpha_composite(glow, im)
    out.save(os.path.join(T, theme, "spinner.png"))
    print(theme, "spinner.png")
