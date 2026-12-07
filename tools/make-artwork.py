#!/usr/bin/env python3
"""Zenys OS - генерира тапети, лого и фон за стартиране.

Употреба: python3 tools/make-artwork.py
Нужно: python3-pil (Pillow)
След това пусни tools/make-zeni-splash.py (екраните при стартиране със Зени).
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


SUN_BLUE = (36, 110, 255)
SUN_ORANGE = (255, 154, 46)
Z_INK = (11, 18, 38)


def z_mark(size):
    """Логото: кръг с преливане синьо-оранжево („Изгрев“) и тъмен Z в него (PNG с прозрачност)."""
    S = size * 4                      # рисуваме 4 пъти по-голямо за гладки ръбове
    u = S / 120                       # координати като в SVG с viewBox 0 0 120 120
    grad = Image.new("RGBA", (S, S))
    gp = grad.load()
    for y in range(S):
        for x in range(S):
            t = (x + y) / (2 * S)
            k = max(0.0, min(1.0, (t - 0.42) / 0.5))
            k = k * k * (3 - 2 * k)       # синьото държи повечето, оранжевото изгрява в ъгъла
            gp[x, y] = lerp(SUN_BLUE + (255,), SUN_ORANGE + (255,), k)
    circle = Image.new("L", (S, S), 0)
    ImageDraw.Draw(circle).ellipse([6 * u, 6 * u, 114 * u, 114 * u], fill=255)
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    img.paste(grad, (0, 0), circle)
    d = ImageDraw.Draw(img)
    pts = [(36 * u, 38 * u), (84 * u, 38 * u), (38 * u, 82 * u), (84 * u, 82 * u)]
    w = int(11 * u)
    d.line(pts, fill=Z_INK + (255,), width=w, joint="curve")
    for x, y in (pts[0], pts[-1]):
        d.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=Z_INK + (255,))
    return img.resize((size, size), Image.LANCZOS)


def save(img, *parts):
    path = os.path.join(*parts)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path, optimize=True)
    print("  ", os.path.relpath(path, ROOT))


WALL_SRC = os.path.join(ART, "wallpaper-source.png")


def photo_wall(w, h):
    """Тапетът от artwork/wallpaper-source.png, изрязан и мащабиран да запълни w x h."""
    src = Image.open(WALL_SRC).convert("RGB")
    k = max(w / src.width, h / src.height)
    img = src.resize((round(src.width * k), round(src.height * k)), Image.LANCZOS)
    x, y = (img.width - w) // 2, (img.height - h) // 2
    return img.crop((x, y, x + w, y + h))


def main():
    print("Тапети...")
    if os.path.exists(WALL_SRC):
        wp_dir = os.path.join(INC, "usr/share/wallpapers/Zenys/contents/images")
        for (w, h) in ((1920, 1080), (2560, 1440), (3840, 2160), (1920, 1200)):
            img = photo_wall(w, h)
            save(img, wp_dir, f"{w}x{h}.png")
            if (w, h) == (1920, 1080):
                save(img.resize((400, 225), Image.LANCZOS), INC, "usr/share/wallpapers/Zenys/contents/screenshot.png")
                # екранът за вход: същият тапет, леко размазан и притъмнен
                login = img.filter(ImageFilter.GaussianBlur(6))
                login = Image.blend(login, Image.new("RGB", login.size, (6, 12, 30)), 0.3)
                save(login, INC, "usr/share/zenys/login-background.png")
        return_after_logo = True
    else:
        return_after_logo = False
    wp_dir = os.path.join(INC, "usr/share/wallpapers/Zenys/contents/images")
    for (w, h) in (() if return_after_logo else ((1920, 1080), (2560, 1440), (3840, 2160), (1920, 1200))):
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
    if not return_after_logo:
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
    d.text((x0 + wz, 6), "OS", font=fr, fill=SUN_ORANGE + (255,))
    save(title, ply, "title.png")
    for i, a in enumerate((70, 255)):
        dot = Image.new("RGBA", (14, 14), (0, 0, 0, 0))
        ImageDraw.Draw(dot).ellipse([1, 1, 12, 12], fill=(140, 185, 255, a))
        save(dot, ply, f"dot{i}.png")

    if os.path.exists(WALL_SRC):
        brand_from_wallpaper()


def title_img(width, size):
    img = Image.new("RGBA", (width, int(size * 1.5)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    fb, fr = ImageFont.truetype(FONT_BOLD, size), ImageFont.truetype(FONT, size)
    wz, wo = d.textlength("Zenys ", font=fb), d.textlength("OS", font=fr)
    x0 = (width - wz - wo) / 2
    d.text((x0, 4), "Zenys ", font=fb, fill=(255, 255, 255, 255))
    d.text((x0 + wz, 4), "OS", font=fr, fill=SUN_ORANGE + (255,))
    return img


def brand_from_wallpaper():
    """GRUB, Plymouth и инсталаторът: тапетът, притъмнен, с новото лого."""
    print("GRUB, Plymouth, инсталатор...")
    dark = lambda im, a: Image.blend(im, Image.new("RGB", im.size, (4, 8, 20)), a)
    w, h = 1920, 1080
    bg = dark(photo_wall(w, h), 0.45)
    ply = os.path.join(INC, "usr/share/plymouth/themes/zenys")
    save(bg, ply, "background.png")
    grub = bg.convert("RGBA")
    logo = z_mark(120)
    grub.alpha_composite(logo, ((w - 120) // 2, 120))
    t = title_img(420, 40)
    grub.alpha_composite(t, ((w - 420) // 2, 252))
    save(grub.convert("RGB"), INC, "usr/share/grub/themes/zenys/background.png")
    br = os.path.join(INC, "usr/share/zenys/calamares/branding/zenys")
    save(z_mark(128), br, "logo.png")
    save(z_mark(64), br, "icon.png")
    save(dark(photo_wall(1280, 720), 0.35), br, "slide-bg.png")
    wel = dark(photo_wall(800, 450), 0.3).convert("RGBA")
    wel.alpha_composite(z_mark(120), (340, 120))
    wel.alpha_composite(title_img(420, 34), (190, 260))
    save(wel.convert("RGB"), br, "welcome.png")


if __name__ == "__main__":
    main()
