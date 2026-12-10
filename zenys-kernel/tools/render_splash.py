#!/usr/bin/env python3
"""Рисува логото на екрана при стартиране (стъклена сфера със светещо Z, златна вълна и орбита)
Резултат: assets/splash-logo.png.
Пуска се на ръка (нужни са PIL и шрифтът Inter); готовите PNG са в хранилището."""
import math, os, sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageChops

here = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(here, "..", "assets")
INTER = sys.argv[1] if len(sys.argv) > 1 else "/usr/share/fonts/opentype/inter"
S = 1024                       # работен размер (после се смалява)

def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))

def radial(size, center, radius, c0, c1):
    """кръгов преход от c0 (в центъра) към c1"""
    im = Image.new("RGBA", (size, size))
    px = im.load()
    cx, cy = center
    for y in range(size):
        for x in range(size):
            t = min(1, math.hypot(x - cx, y - cy) / radius)
            px[x, y] = lerp(c0, c1, t)
    return im

def mask_circle(size, cx, cy, r):
    m = Image.new("L", (size, size), 0)
    ImageDraw.Draw(m).ellipse((cx - r, cy - r, cx + r, cy + r), fill=255)
    return m

def logo():
    W = S
    cx = cy = W // 2
    R = int(W * 0.30)
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    # ореол
    halo = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    d = ImageDraw.Draw(halo)
    d.ellipse((cx - R * 1.25, cy - R * 1.25, cx + R * 1.25, cy + R * 1.25), fill=(60, 140, 255, 150))
    halo = halo.filter(ImageFilter.GaussianBlur(R * 0.28))
    img.alpha_composite(halo)
    # орбита (зад сферата): елипса, наклонена
    def orbit(front):
        o = Image.new("RGBA", (W, W), (0, 0, 0, 0))
        od = ImageDraw.Draw(o)
        bb = (cx - R * 1.55, cy - R * 0.42, cx + R * 1.55, cy + R * 0.42)
        od.ellipse(bb, outline=(255, 205, 120, 230), width=int(W * 0.010))
        o = o.rotate(-18, resample=Image.BICUBIC, center=(cx, cy))
        # отпред се вижда само долната половина, отзад – горната
        m = Image.new("L", (W, W), 0)
        md = ImageDraw.Draw(m)
        if front: md.rectangle((0, cy, W, W), fill=255)
        else: md.rectangle((0, 0, W, cy), fill=255)
        m = m.rotate(-18, resample=Image.BICUBIC, center=(cx, cy))
        o.putalpha(ImageChops.multiply(o.getchannel("A"), m))
        return o
    back = orbit(False)
    img.alpha_composite(back.filter(ImageFilter.GaussianBlur(1)))
    # сферата
    sphere = radial(W, (cx - R * 0.35, cy - R * 0.45), R * 1.6, (120, 190, 255, 255), (8, 22, 70, 255))
    img.paste(sphere, (0, 0), mask_circle(W, cx, cy, R))
    shade = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    ImageDraw.Draw(shade).ellipse((cx - R * 0.9, cy + R * 0.25, cx + R * 1.3, cy + R * 1.6), fill=(2, 8, 30, 150))
    shade = shade.filter(ImageFilter.GaussianBlur(R * 0.25))
    shade.putalpha(ImageChops.multiply(shade.getchannel("A"), mask_circle(W, cx, cy, R)))
    img.alpha_composite(shade)
    # златни вълни в долната част на сферата (гладки ленти, като на тапета)
    wave = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    def band(off, amp, th, ph, col):
        top, bot = [], []
        for i in range(0, 241):
            t = i / 240
            x = cx - R * 1.1 + t * R * 2.2
            y = cy + R * off + math.sin(t * math.pi * 1.6 + ph) * R * amp
            w = R * th * (0.35 + 0.65 * math.sin(t * math.pi))      # по-тънка в краищата
            top.append((x, y - w)); bot.append((x, y + w))
        layer = Image.new("RGBA", (W, W), (0, 0, 0, 0))
        ImageDraw.Draw(layer).polygon(top + bot[::-1], fill=col)
        return layer.filter(ImageFilter.GaussianBlur(R * 0.012))
    for off, amp, th, ph, col in [(0.66, 0.09, 0.075, 0.4, (40, 120, 255, 200)),
                                  (0.58, 0.10, 0.060, 0.0, (255, 185, 70, 255)),
                                  (0.72, 0.08, 0.030, 1.1, (255, 225, 150, 220))]:
        wave.alpha_composite(band(off, amp, th, ph, col))
    wm = mask_circle(W, cx, cy, R - 2)
    wave.putalpha(ImageChops.multiply(wave.getchannel("A"), wm))
    img.alpha_composite(wave)
    # буквата Z: дебели заоблени линии, от бяло към злато
    z = Image.new("L", (W, W), 0)
    zd = ImageDraw.Draw(z)
    zw = int(R * 0.20)
    x0, x1, y0, y1 = cx - R * 0.36, cx + R * 0.36, cy - R * 0.40, cy + R * 0.28
    for a, b in [((x0, y0), (x1, y0)), ((x1, y0), (x0, y1)), ((x0, y1), (x1, y1))]:
        zd.line([a, b], fill=255, width=zw)
        for p in (a, b): zd.ellipse((p[0] - zw / 2, p[1] - zw / 2, p[0] + zw / 2, p[1] + zw / 2), fill=255)
    zfill = Image.new("RGBA", (W, W))
    zp = zfill.load()
    for y in range(W):
        t = min(1, max(0, (y - y0) / (y1 - y0 + 1)))
        c = lerp((255, 255, 255, 255), (255, 200, 95, 255), t)
        for x in range(W): zp[x, y] = c
    zglow = Image.new("RGBA", (W, W), (255, 200, 110, 0))
    zglow.putalpha(z.filter(ImageFilter.GaussianBlur(R * 0.10)).point(lambda v: int(v * 0.9)))
    img.alpha_composite(zglow)
    zl = zfill.copy(); zl.putalpha(z)
    img.alpha_composite(zl)
    # отблясък горе вляво и светъл ръб
    hl = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    hd = ImageDraw.Draw(hl)
    hd.ellipse((cx - R * 0.78, cy - R * 0.92, cx + R * 0.30, cy - R * 0.30), fill=(255, 255, 255, 70))
    hl = hl.filter(ImageFilter.GaussianBlur(R * 0.08))
    hl.putalpha(ImageChops.multiply(hl.getchannel("A"), mask_circle(W, cx, cy, R)))
    img.alpha_composite(hl)
    rim = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    ImageDraw.Draw(rim).ellipse((cx - R, cy - R, cx + R, cy + R), outline=(170, 215, 255, 200), width=int(W * 0.006))
    img.alpha_composite(rim.filter(ImageFilter.GaussianBlur(1.5)))
    # орбитата отпред и звездичка на нея
    img.alpha_composite(orbit(True).filter(ImageFilter.GaussianBlur(1)))
    sx, sy = cx + R * 1.28, cy + R * 0.05
    star = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    sd = ImageDraw.Draw(star)
    L = R * 0.22
    sd.polygon([(sx, sy - L), (sx + L * 0.18, sy - L * 0.18), (sx + L, sy), (sx + L * 0.18, sy + L * 0.18),
                (sx, sy + L), (sx - L * 0.18, sy + L * 0.18), (sx - L, sy), (sx - L * 0.18, sy - L * 0.18)], fill=(255, 240, 200, 255))
    sg = star.filter(ImageFilter.GaussianBlur(R * 0.06))
    img.alpha_composite(sg); img.alpha_composite(sg); img.alpha_composite(star)
    bbox = img.getbbox()
    return img.crop(bbox)

if __name__ == "__main__":
    l = logo(); l.thumbnail((240, 240), Image.LANCZOS); l.save(os.path.join(OUT, "splash-logo.png"))
    print("logo", l.size)
