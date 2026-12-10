#!/usr/bin/env python3
"""Подготвя картинките за ядрото от artwork/ на Zenys OS.
  build/wallpaper.raw – тапет „Злато“ 1280x720, пиксели BGRX (32 бита)
  build/logo.raw      – лого Z 40x40, пиксели BGRA (с прозрачност)
"""
import os, sys
from PIL import Image

here = os.path.dirname(os.path.abspath(__file__))
art = os.path.join(here, "..", "..", "artwork")
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "build")
os.makedirs(out, exist_ok=True)

wall = Image.open(os.path.join(art, "wallpaper-source.png")).convert("RGB")
wall = wall.resize((1280, 720), Image.LANCZOS).convert("RGBA")
r, g, b, a = wall.split()
open(os.path.join(out, "wallpaper.raw"), "wb").write(Image.merge("RGBA", (b, g, r, a)).tobytes())

logo = Image.open(os.path.join(art, "zenys-logo-1024.png")).convert("RGBA")
bbox = logo.getbbox()
logo = logo.crop(bbox).resize((40, 40), Image.LANCZOS)
r, g, b, a = logo.split()
open(os.path.join(out, "logo.raw"), "wb").write(Image.merge("RGBA", (b, g, r, a)).tobytes())
# екранът при стартиране: логото (от tools/render_splash.py) + въртящ се кръг; готова картина за GRUB
splash = {}
im = Image.open(os.path.join(here, "..", "assets", "splash-logo.png")).convert("RGBA")
r, g, b, a = im.split()
open(os.path.join(out, "splash_logo.raw"), "wb").write(Image.merge("RGBA", (b, g, r, a)).tobytes())
splash["logo"] = im
# същото разположение и същият кръг като в kernel/splash.c (за 1280x720), в начално положение
import math
from PIL import ImageDraw
grub = Image.open(os.path.join(art, "wallpaper-source.png")).convert("RGB").resize((1280, 720), Image.LANCZOS).convert("RGBA")
grub.alpha_composite(Image.new("RGBA", (1280, 720), (4, 10, 30, 110)))
lg = splash["logo"]
ly = 720 // 2 - 170
grub.alpha_composite(lg, ((1280 - lg.width) // 2, ly))
sp = Image.new("RGBA", (1280, 720), (0, 0, 0, 0))
dd = ImageDraw.Draw(sp)
cy = ly + lg.height + 70
for i in range(40):                       # опашка -> глава, както spinner() в ядрото
    ang = (0 - (39 - i) * 7) % 256 * 2 * math.pi / 256
    x, y = 640 + round(22 * math.sin(ang)), cy - round(22 * math.cos(ang))
    al = 30 + 225 * i // 39
    dd.ellipse((x - 3, y - 3, x + 3, y + 3), fill=(255, 225, 160, al))
grub.alpha_composite(sp)
grub.convert("RGB").save(os.path.join(out, "splash.png"))
print("assets ->", out)

# Иконки: един общ файл build/icons.raw + build/assets.h с отместванията
icons_dir = os.path.join(here, "..", "assets", "icons")
blob, defs = bytearray(), []
for f in sorted(os.listdir(icons_dir)):
    im = Image.open(os.path.join(icons_dir, f)).convert("RGBA")
    r, g, b, a = im.split()
    name = f[:-4].replace("-", "_")
    defs.append(f"#define ICON_{name.upper()} ((const uint32_t *)(icons_data + {len(blob)}))  /* {im.width}x{im.height} */")
    blob += Image.merge("RGBA", (b, g, r, a)).tobytes()
open(os.path.join(out, "icons.raw"), "wb").write(blob)
with open(os.path.join(out, "assets.h"), "w") as fh:
    fh.write("/* Генериран от tools/gen_assets.py */\n#pragma once\n#include <stdint.h>\n"
             "extern const uint8_t icons_data[];\nextern const uint32_t wallpaper_data[], logo_data[], splash_logo_data[];\n"
             f"#define SPLASH_LOGO_W {splash['logo'].width}\n#define SPLASH_LOGO_H {splash['logo'].height}\n"
             + "\n".join(defs) + "\n")
print("icons:", len(defs))
