#!/usr/bin/env python3
"""Zenys OS Pro - собствен облик: графит, виолетово и циан.

Употреба: python3 tools/make-artwork-pro.py
Нужно: python3-pil, python3-numpy
След това пусни tools/make-zeni-splash.py (екраните при стартиране със Зени).
Записва в artwork/ и includes.chroot/ (в отделни папки, Home не се пипа).
"""
import math
import os
import shutil

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = os.path.join(ROOT, "includes.chroot")
ART = os.path.join(ROOT, "artwork")

INK = (6, 7, 12)            # графитено черно
VIOLET = (139, 92, 246)     # акцент на Pro
CYAN = (34, 211, 238)
WHITE = (240, 244, 255)
FONT_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"


def save(img, *parts, **kw):
    path = os.path.join(*parts)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path, optimize=True, **kw)
    print("  ", os.path.relpath(path, ROOT))


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def glow(w, h, cx, cy, r, color, strength):
    """Меко сияние като масив (h, w, 3)."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    d = np.sqrt(((x - cx * w) / w) ** 2 + ((y - cy * h) / h) ** 2)
    k = np.clip(1 - d / r, 0, 1) ** 2.2 * strength
    return k[..., None] * np.array(color, np.float32)


def wallpaper(w, h):
    """Тапетът Zenys Pro: графит, светещо Z от неонови линии, мрежа от точки."""
    base = np.ones((h, w, 3), np.float32) * np.array(INK, np.float32)
    base += glow(w, h, 0.78, 0.30, 0.70, VIOLET, 0.55)
    base += glow(w, h, 0.12, 0.92, 0.55, CYAN, 0.30)
    base += glow(w, h, 0.50, 1.10, 0.60, (60, 40, 140), 0.35)
    img = Image.fromarray(np.clip(base, 0, 255).astype(np.uint8)).convert("RGBA")
    s = w / 1920

    # мрежа от точки, по-ярка около Z
    dots = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(dots)
    step = int(28 * s)
    for yy in range(step // 2, h, step):
        for xx in range(step // 2, w, step):
            t = math.hypot((xx - 0.68 * w) / w, (yy - 0.48 * h) / h)
            a = int(max(0, 1 - t / 0.55) * 46) + 8
            r = max(1, int(1.3 * s))
            d.ellipse([xx - r, yy - r, xx + r, yy + r], fill=(170, 160, 255, a))
    img = Image.alpha_composite(img, dots)

    # тънки „вериги“: хоризонтални линии с чупки, които водят към Z
    lines = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(lines)
    import random
    rnd = random.Random(7)
    for i in range(16):
        y0 = rnd.uniform(0.12, 0.88) * h
        x0 = rnd.uniform(-0.1, 0.25) * w
        x1 = x0 + rnd.uniform(0.18, 0.38) * w
        y1 = y0 + rnd.choice([-1, 1]) * rnd.uniform(0.02, 0.07) * h
        x2 = x1 + rnd.uniform(0.03, 0.08) * w
        x3 = x2 + rnd.uniform(0.08, 0.2) * w
        c = lerp(CYAN, VIOLET, rnd.random())
        a = rnd.randint(30, 70)
        pts = [(x0, y0), (x1, y0), (x2, y1), (x3, y1)]
        d.line(pts, fill=c + (a,), width=max(1, int(1.6 * s)), joint="curve")
        rr = 3 * s
        d.ellipse([x3 - rr, y1 - rr, x3 + rr, y1 + rr], fill=c + (min(255, a * 3),))
    img = Image.alpha_composite(img, lines.filter(ImageFilter.GaussianBlur(0.6 * s)))

    # голямото Z от неон: виолетово горе, циан долу
    cx, cy, Z = 0.68 * w, 0.48 * h, 560 * s
    P = lambda x, y: (cx + x * Z / 2, cy + y * Z / 2)
    path = [P(-0.62, -0.62), P(0.62, -0.62), P(-0.62, 0.62), P(0.62, 0.62)]
    seg = []
    for a, b in zip(path, path[1:]):
        for i in range(120):
            seg.append(lerp(a, b, i / 120))
    seg.append(path[-1])
    n = len(seg)

    def stroke(width, alpha):
        lay = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        dd = ImageDraw.Draw(lay)
        for i in range(n - 1):
            c = lerp(VIOLET, CYAN, i / (n - 1))
            dd.line([seg[i], seg[i + 1]], fill=c + (alpha,), width=max(1, int(width)))
        for p, c in ((seg[0], VIOLET), (seg[-1], CYAN)):
            r = width / 2
            dd.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=c + (alpha,))
        return lay
    for width, alpha, blur in ((120 * s, 80, 70 * s), (46 * s, 165, 22 * s), (18 * s, 240, 4 * s), (7 * s, 255, 0)):
        lay = stroke(width, alpha)
        if blur:
            lay = lay.filter(ImageFilter.GaussianBlur(blur))
        img = Image.alpha_composite(img, lay)
    # бяло ядро на неона
    core = stroke(2.6 * s, 160)
    core = Image.eval(core, lambda v: v)
    img = Image.alpha_composite(img, core)

    # вертикална винетка за четимост на иконите
    vig = np.zeros((h, w, 4), np.uint8)
    yy = np.linspace(0, 1, h)[:, None]
    vig[..., 3] = (np.clip((yy - 0.75) / 0.25, 0, 1) * 110).astype(np.uint8)
    img = Image.alpha_composite(img, Image.fromarray(vig, "RGBA"))
    return img.convert("RGB")


def pro_mark(size, badge=True):
    """Логото на Pro: кръг виолетово→циан, тъмно Z и златиста лента PRO."""
    S = size * 4
    u = S / 120
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    t = np.clip(((xx + yy) / (2 * S) - 0.2) / 0.7, 0, 1)
    t = t * t * (3 - 2 * t)
    grad = (np.array(VIOLET, np.float32) * (1 - t[..., None]) + np.array(CYAN, np.float32) * t[..., None])
    grad = Image.fromarray(grad.astype(np.uint8)).convert("RGBA")
    circle = Image.new("L", (S, S), 0)
    ImageDraw.Draw(circle).ellipse([6 * u, 6 * u, 114 * u, 114 * u], fill=255)
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    img.paste(grad, (0, 0), circle)
    d = ImageDraw.Draw(img)
    # отблясък
    hl = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(hl).ellipse([20 * u, 12 * u, 80 * u, 50 * u], fill=(255, 255, 255, 60))
    img = Image.alpha_composite(img, Image.composite(hl.filter(ImageFilter.GaussianBlur(8 * u)), Image.new("RGBA", (S, S)), circle))
    d = ImageDraw.Draw(img)
    pts = [(36 * u, 38 * u), (84 * u, 38 * u), (38 * u, 82 * u), (84 * u, 82 * u)]
    w = int(11 * u)
    ink = (10, 8, 24, 255)
    d.line(pts, fill=ink, width=w, joint="curve")
    for x, y in (pts[0], pts[-1]):
        d.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=ink)
    if badge and size >= 48:
        f = ImageFont.truetype(FONT_BOLD, int(15 * u))
        tw = d.textlength("PRO", font=f)
        bw, bh = tw + 14 * u, 22 * u
        x0, y0 = 60 * u - bw / 2, 96 * u
        d.rounded_rectangle([x0, y0, x0 + bw, y0 + bh], radius=bh / 2, fill=(10, 8, 24, 255),
                            outline=(255, 214, 120, 255), width=int(2 * u))
        d.text((60 * u - tw / 2, y0 + 2.5 * u), "PRO", font=f, fill=(255, 220, 140, 255))
    return img.resize((size, size), Image.LANCZOS)


def title_img(width, size, color_os=(170, 140, 255)):
    img = Image.new("RGBA", (width, int(size * 1.5)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    fb, fr = ImageFont.truetype(FONT_BOLD, size), ImageFont.truetype(FONT, size)
    a, b = "Zenys OS ", "Pro"
    wa, wb = d.textlength(a, font=fb), d.textlength(b, font=fr)
    x0 = (width - wa - wb) / 2
    d.text((x0, 4), a, font=fb, fill=WHITE + (255,))
    # Pro с преливане виолетово→циан
    m = Image.new("L", img.size, 0)
    ImageDraw.Draw(m).text((x0 + wa, 4), b, font=fr, fill=255)
    gr = np.zeros((img.height, width, 3), np.float32)
    tt = np.linspace(0, 1, width)[None, :, None]
    gr[:] = np.array(color_os, np.float32) * (1 - tt) + np.array(CYAN, np.float32) * tt
    img.paste(Image.fromarray(gr.astype(np.uint8)), (0, 0), m)
    return img


PRO_SLIDES = """    ZSlide { heading: "Добре дошъл в Zenys OS Pro"; body: "Системата за работа и програмиране. Докато копираме файловете, можеш да продължиш да ползваш компютъра." }
    ZSlide { heading: "Готова за код"; body: "Git, компилатори за C и C++, CMake, GDB и Python са вътре. VS Code и Docker се слагат сами при първото включване с интернет." }
    ZSlide { heading: "Резервни копия и криптиране"; body: "Timeshift пази моментни снимки на системата, а Kup – копия на файловете. Дискът може да се криптира още при инсталирането." }
    ZSlide { heading: "Zenys Pro Инструменти"; body: "От менюто отвори „Zenys Pro Инструменти“ и сложи VS Code, Docker, Node.js и Arduino IDE с един клик." }
"""


def dark(im, a):
    return Image.blend(im, Image.new("RGB", im.size, INK), a)


def main():
    print("Тапет Zenys Pro...")
    wp = os.path.join(INC, "usr/share/wallpapers/ZenysPro")
    big = wallpaper(3840, 2160)
    save(big, ART, "wallpaper-pro.png")
    for (w, h) in ((1920, 1080), (2560, 1440), (3840, 2160), (1920, 1200)):
        k = max(w / big.width, h / big.height)
        im = big.resize((round(big.width * k), round(big.height * k)), Image.LANCZOS)
        x, y = (im.width - w) // 2, (im.height - h) // 2
        im = im.crop((x, y, x + w, y + h))
        save(im, wp, "contents/images", f"{w}x{h}.jpg", quality=90, progressive=True)
        if (w, h) == (1920, 1080):
            w1080 = im
            save(im.resize((400, 225), Image.LANCZOS), wp, "contents/screenshot.png")
    with open(os.path.join(wp, "metadata.json"), "w") as f:
        f.write('{\n    "KPlugin": {\n        "Authors": [ { "Name": "Zenys OS" } ],\n'
                '        "Id": "ZenysPro",\n        "License": "CC-BY-SA-4.0",\n'
                '        "Name": "Zenys Pro Неон"\n    }\n}\n')

    print("Лого на Pro...")
    for s in (16, 22, 24, 32, 48, 64, 128, 256, 512):
        save(pro_mark(s * 2, badge=s >= 48).resize((s, s), Image.LANCZOS), INC,
             f"usr/share/icons/hicolor/{s}x{s}/apps/zenys-pro-logo.png")
    save(pro_mark(1024), ART, "zenys-pro-logo-1024.png")

    print("Вход, стартиране, GRUB, инсталатор...")
    login = dark(w1080.filter(ImageFilter.GaussianBlur(6)), 0.35)
    save(login, INC, "usr/share/zenys/login-background-pro.jpg", quality=88)
    bg = dark(w1080, 0.5)

    # Plymouth: същият скрипт като в Home, със собствени картинки
    ply = os.path.join(INC, "usr/share/plymouth/themes/zenys-pro")
    os.makedirs(ply, exist_ok=True)
    save(bg, ply, "background.png")
    logo = pro_mark(256).resize((128, 128), Image.LANCZOS)
    g = Image.new("RGBA", (220, 220), (0, 0, 0, 0))
    g.paste(logo, (46, 46), logo)
    halo = Image.alpha_composite(g.filter(ImageFilter.GaussianBlur(14)), g)
    save(halo, ply, "logo.png")
    save(title_img(460, 44), ply, "title.png")
    for i, a in enumerate((70, 255)):
        dot = Image.new("RGBA", (14, 14), (0, 0, 0, 0))
        ImageDraw.Draw(dot).ellipse([1, 1, 12, 12], fill=(CYAN if i else (150, 130, 255)) + (a,))
        save(dot, ply, f"dot{i}.png")
    home = os.path.join(INC, "usr/share/plymouth/themes/zenys")
    with open(os.path.join(home, "zenys.script")) as f:
        script = f.read().replace("# Zenys OS - екран при стартиране", "# Zenys OS Pro - екран при стартиране")
    with open(os.path.join(ply, "zenys-pro.script"), "w") as f:
        f.write(script)
    with open(os.path.join(ply, "zenys-pro.plymouth"), "w") as f:
        f.write("[Plymouth Theme]\nName=Zenys OS Pro\nDescription=Zenys OS Pro - екран при стартиране\n"
                "ModuleName=script\n\n[script]\nImageDir=/usr/share/plymouth/themes/zenys-pro\n"
                "ScriptFile=/usr/share/plymouth/themes/zenys-pro/zenys-pro.script\n")

    # GRUB: копие на темата на Home с нов фон и виолетов избор
    gh = os.path.join(INC, "usr/share/grub/themes/zenys")
    gp = os.path.join(INC, "usr/share/grub/themes/zenys-pro")
    os.makedirs(gp, exist_ok=True)
    for fn in os.listdir(gh):
        src = os.path.join(gh, fn)
        if fn.startswith("select_") and fn.endswith(".png"):
            im = Image.open(src).convert("RGBA")
            a = np.array(im).astype(np.float32)
            lum = a[..., :3].mean(axis=2, keepdims=True) / 255
            col = np.array(VIOLET, np.float32) * (1 - lum) + np.array((200, 180, 255), np.float32) * lum
            a[..., :3] = col
            save(Image.fromarray(a.astype(np.uint8), "RGBA"), gp, fn)
        elif fn.endswith(".txt"):
            with open(src) as f:
                txt = f.read()
            txt = (txt.replace("Zenys OS - GRUB boot menu theme", "Zenys OS Pro - GRUB boot menu theme")
                      .replace("#070d1a", "#06070c").replace("#c9d6e8", "#d4cff5")
                      .replace("#8fa6c4", "#9d93c9").replace("#6f86a6", "#7a72a3"))
            with open(os.path.join(gp, fn), "w") as f:
                f.write(txt)
        elif fn != "background.png":
            shutil.copy2(src, os.path.join(gp, fn))
    grub = bg.convert("RGBA")
    grub.alpha_composite(pro_mark(120), ((1920 - 120) // 2, 110))
    grub.alpha_composite(title_img(460, 40), ((1920 - 460) // 2, 250))
    save(grub.convert("RGB"), gp, "background.png")

    # Calamares
    bh = os.path.join(INC, "usr/share/zenys/calamares/branding/zenys")
    br = os.path.join(INC, "usr/share/zenys/calamares/branding/zenys-pro")
    os.makedirs(br, exist_ok=True)
    for fn in ("branding.desc", "show.qml"):
        with open(os.path.join(bh, fn)) as f:
            txt = f.read()
        if fn == "branding.desc":
            txt = (txt.replace("componentName:  zenys", "componentName:  zenys-pro")
                      .replace("componentName: zenys", "componentName: zenys-pro"))
            txt = txt.replace("Zenys OS", "Zenys OS Pro").replace("Zenys OS Pro Pro", "Zenys OS Pro")
        txt = (txt.replace("#3b8cff", "#8b5cf6").replace("#0c1830", "#120f24")
                  .replace("#c9d6e8", "#d4cff5"))
        if fn == "show.qml":
            start = txt.index('    ZSlide { heading: "Добре')
            end = txt.index("    function onActivate")
            txt = txt[:start] + PRO_SLIDES + "\n" + txt[end:]
            txt = txt.replace("/* Zenys OS - слайдове", "/* Zenys OS Pro - слайдове")
        with open(os.path.join(br, fn), "w") as f:
            f.write(txt)
    save(pro_mark(128), br, "logo.png")
    save(pro_mark(64, badge=False), br, "icon.png")
    save(dark(w1080.resize((1280, 720), Image.LANCZOS), 0.35), br, "slide-bg.png")
    wel = dark(w1080.resize((800, 450), Image.LANCZOS), 0.3).convert("RGBA")
    wel.alpha_composite(pro_mark(120), (340, 110))
    wel.alpha_composite(title_img(460, 34), (170, 250))
    save(wel.convert("RGB"), br, "welcome.png")

    # KSplash и превю на темата
    lf = os.path.join(INC, "usr/share/plasma/look-and-feel/org.zenys.pro.desktop/contents")
    save(bg, lf, "splash/images/background.png")
    save(halo, lf, "splash/images/logo.png")
    save(title_img(460, 44), lf, "splash/images/title.png")
    save(w1080.resize((400, 225), Image.LANCZOS), lf, "previews/preview.png")
    save(w1080.resize((1280, 720), Image.LANCZOS), lf, "previews/fullscreenpreview.jpg", quality=85)


if __name__ == "__main__":
    main()
