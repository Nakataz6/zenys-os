#!/usr/bin/env python3
"""Zenys OS - генерира тапети, лого и фон за стартиране.

Употреба: python3 tools/make-artwork.py
Нужно: python3-pil (Pillow)
Записва в artwork/ и includes.chroot/.
"""
import math
import os
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = os.path.join(ROOT, "includes.chroot")
ART = os.path.join(ROOT, "artwork")

NAVY_DARK = (6, 10, 20)
NAVY = (12, 28, 64)
BLUE = (59, 140, 255)
ORANGE = (255, 140, 40)
FONT_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def bezier(p0, p1, p2, n=200):
    pts = []
    for i in range(n + 1):
        t = i / n
        x = (1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0]
        y = (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1]
        pts.append((x, y))
    return pts


def background(w, h, grid=True):
    """Тъмно синьо с лек оранжев отблясък долу вляво, като в демото."""
    img = Image.new("RGB", (w, h), NAVY_DARK)
    px = img.load()
    cx1, cy1 = w * 0.75, h * 0.35   # синьо сияние
    cx2, cy2 = w * 0.2, h * 0.85    # топло сияние
    for y in range(h):
        for x in range(0, w):
            d1 = math.hypot((x - cx1) / w, (y - cy1) / h)
            d2 = math.hypot((x - cx2) / w, (y - cy2) / h)
            b = max(0.0, 1 - d1 / 0.75) ** 2
            o = max(0.0, 1 - d2 / 0.45) ** 2
            r = NAVY_DARK[0] + 12 * b + 34 * o
            g = NAVY_DARK[1] + 34 * b + 18 * o
            bl = NAVY_DARK[2] + 70 * b + 10 * o
            px[x, y] = (int(r), int(g), int(bl))
    if grid:
        layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(layer)
        step = max(32, w // 40)
        for x in range(0, w, step):
            d.line([(x, 0), (x, h)], fill=(120, 160, 230, 10))
        for y in range(0, h, step):
            d.line([(0, y), (w, y)], fill=(120, 160, 230, 10))
        img = Image.alpha_composite(img.convert("RGBA"), layer).convert("RGB")
    return img


def glow_z(w, h, scale=1.0, ox=0.0):
    """Голямото светещо Z: синьо горе, преливане по диагонала, оранжево долу."""
    s = w / 1920 * scale
    def P(x, y):
        return (ox * w + 960 * (w / 1920) + (x - 960) * s, h / 2 + (y - 540) * s)
    top = bezier(P(975, 250), P(1400, 150), P(1760, 238))
    diag = [lerp(P(1760, 238), P(1030, 820), i / 200) for i in range(201)]
    bot = bezier(P(1030, 820), P(1450, 770), P(1830, 860))
    path = top + diag + bot
    n = len(path)

    def stroke(width, alpha):
        layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(layer)
        for i in range(n - 1):
            t = i / (n - 1)
            c = lerp(BLUE, ORANGE, min(1, max(0, (t - 0.3) / 0.45)))
            d.line([path[i], path[i + 1]], fill=c + (alpha,), width=max(1, int(width)))
        return layer

    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    for width, alpha, blur in ((60 * s, 120, 45 * s), (22 * s, 190, 14 * s), (7 * s, 255, 2 * s)):
        out = Image.alpha_composite(out, stroke(width, alpha).filter(ImageFilter.GaussianBlur(blur)))
    return out


def z_mark(size):
    """Малкото лого Z с преливане синьо-оранжево (PNG с прозрачност)."""
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    mask = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(mask)
    m = size * 0.14
    t = size * 0.17
    L, R, T, B = m, size - m, m + size * 0.04, size - m - size * 0.04
    d.rectangle([L, T, R, T + t], fill=255)
    d.rectangle([L, B - t, R, B], fill=255)
    d.polygon([(R - t * 1.25, T + t), (R, T + t), (L + t * 1.25, B - t), (L, B - t)], fill=255)
    grad = Image.new("RGBA", (size, size))
    gp = grad.load()
    for y in range(size):
        for x in range(size):
            k = max(0.0, min(1.0, (x / size * 0.45 + y / size * 0.75) - 0.55)) / 0.65
            gp[x, y] = lerp(BLUE + (255,), ORANGE + (255,), min(1, k * 1.4))
    img.paste(grad, (0, 0), mask)
    return img


def save(img, *parts):
    path = os.path.join(*parts)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path, optimize=True)
    print("  ", os.path.relpath(path, ROOT))


def main():
    print("Тапети...")
    wp_dir = os.path.join(INC, "usr/share/wallpapers/Zenys/contents/images")
    for (w, h) in ((1920, 1080), (2560, 1440), (3840, 2160), (1920, 1200)):
        bg = background(w // 2, h // 2).resize((w, h), Image.BICUBIC).convert("RGBA")
        img = Image.alpha_composite(bg, glow_z(w, h)).convert("RGB")
        save(img, wp_dir, f"{w}x{h}.png")
        if (w, h) == (1920, 1080):
            save(img.resize((400, 225), Image.LANCZOS), INC, "usr/share/wallpapers/Zenys/contents/screenshot.png")

    print("Лого...")
    for s in (16, 22, 24, 32, 48, 64, 128, 256, 512):
        save(z_mark(s * 2).resize((s, s), Image.LANCZOS), INC,
             f"usr/share/icons/hicolor/{s}x{s}/apps/zenys-logo.png")
    big = z_mark(1024)
    save(big, ART, "zenys-logo-1024.png")
    save(big.resize((256, 256), Image.LANCZOS), INC, "usr/share/pixmaps/zenys-logo.png")

    print("Фон за вход и стартиране...")
    w, h = 1920, 1080
    bg = background(w // 2, h // 2).resize((w, h), Image.BICUBIC).convert("RGBA")
    login = Image.alpha_composite(bg, glow_z(w, h))
    save(login.convert("RGB"), INC, "usr/share/zenys/login-background.png")

    # Plymouth: фон без лого (логото се рисува отделно и пулсира)
    ply = os.path.join(INC, "usr/share/plymouth/themes/zenys")
    save(bg.convert("RGB"), ply, "background.png")
    logo = z_mark(256).resize((128, 128), Image.LANCZOS)
    glow = Image.new("RGBA", (220, 220), (0, 0, 0, 0))
    glow.paste(logo, (46, 46), logo)
    halo = glow.filter(ImageFilter.GaussianBlur(14))
    halo = Image.alpha_composite(halo, glow)
    save(halo, ply, "logo.png")
    title = Image.new("RGBA", (420, 70), (0, 0, 0, 0))
    d = ImageDraw.Draw(title)
    fb, fr = ImageFont.truetype(FONT_BOLD, 46), ImageFont.truetype(FONT, 46)
    wz = d.textlength("Zenys ", font=fb)
    wo = d.textlength("OS", font=fr)
    x0 = (420 - wz - wo) / 2
    d.text((x0, 6), "Zenys ", font=fb, fill=(255, 255, 255, 255))
    d.text((x0 + wz, 6), "OS", font=fr, fill=(90, 165, 255, 255))
    save(title, ply, "title.png")
    for i, a in enumerate((70, 255)):
        dot = Image.new("RGBA", (14, 14), (0, 0, 0, 0))
        ImageDraw.Draw(dot).ellipse([1, 1, 12, 12], fill=(140, 185, 255, a))
        save(dot, ply, f"dot{i}.png")


if __name__ == "__main__":
    main()
