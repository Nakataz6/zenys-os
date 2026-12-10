#!/usr/bin/env python3
"""Превръща шрифтовете Inter и JetBrains Mono (SIL OFL) в изгладени растерни символи за ядрото.
Резултат: kernel/font_data.h  (генериран файл – не се редактира на ръка).
Употреба: python3 tools/gen_font.py [папка/с/Inter] [JetBrainsMono-Regular.ttf]
"""
import sys, os
from PIL import Image, ImageDraw, ImageFont

FONT_DIR = sys.argv[1] if len(sys.argv) > 1 else "/usr/share/fonts/opentype/inter"
MONO = sys.argv[2] if len(sys.argv) > 2 else "/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-Regular.ttf"
OUT = os.path.join(os.path.dirname(__file__), "..", "kernel", "font_data.h")

TEXT_CHARS = [chr(c) for c in range(32, 127)] + \
             [chr(c) for c in range(0x410, 0x450)] + list("ЁёЙй·°›‹—–…•●✓×„“”÷−±")
FONTS = [  # име, файл, размер, символи
    ("font_ui",    "Inter-Regular.otf",        15, TEXT_CHARS),
    ("font_bold",  "Inter-SemiBold.otf",       15, TEXT_CHARS),
    ("font_small", "Inter-Regular.otf",        12, TEXT_CHARS),
    ("font_title", "Inter-SemiBold.otf",       22, TEXT_CHARS),
    ("font_big",   "InterDisplay-Light.otf",   64, list("0123456789:° ")),
    ("font_mono",  MONO,                       14, TEXT_CHARS),
]

out = ["/* Генериран от tools/gen_font.py – не редактирайте. Шрифтове: Inter и JetBrains Mono (SIL Open Font License). */",
       "#pragma once", '#include "gfx.h"', ""]
for name, file, size, chars in FONTS:
    font = ImageFont.truetype(os.path.join(FONT_DIR, file), size)
    asc, desc = font.getmetrics()
    h = asc + desc
    chars = sorted(set(chars), key=ord)
    data, glyphs = [], []
    for ch in chars:
        x0, _, x1, _ = font.getbbox(ch, anchor="ls")
        w = max(x1 - x0, 0)
        adv = round(font.getlength(ch))
        img = Image.new("L", (max(w, 1), h), 0)
        ImageDraw.Draw(img).text((-x0, asc), ch, font=font, fill=255, anchor="ls")
        glyphs.append((ord(ch), len(data), w, x0, adv))
        if w:
            data.extend(img.tobytes())
    out.append(f"static const uint8_t {name}_bits[] = {{")
    for i in range(0, len(data), 32):
        out.append("  " + ",".join(str(b) for b in data[i:i+32]) + ",")
    out.append("};")
    out.append(f"static const struct glyph {name}_glyphs[] = {{")
    for cp, off, w, xo, adv in glyphs:
        out.append(f"  {{0x{cp:04x},{off},{w},{xo},{adv}}},")
    out.append("};")
    out.append(f"const struct font {name} = {{ {h}, {asc}, {len(glyphs)}, {name}_glyphs, {name}_bits }};\n")

with open(OUT, "w") as f:
    f.write("\n".join(out))
print("written", OUT)
