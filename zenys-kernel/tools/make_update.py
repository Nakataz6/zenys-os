#!/usr/bin/env python3
"""Пакетът за актуализация (ZPAK, като инсталационния) и описанието му.
Употреба: make_update.py изход.pak изход.txt build-номер версия kernel.elf grub.cfg splash.png програма.elf..."""
import hashlib, os, struct, sys
pak_out, txt_out, build, version, kernel, cfg, splash = sys.argv[1:8]
files = [("/boot/zenys.elf", kernel), ("/boot/grub/zenys-installed.cfg", cfg), ("/boot/grub/splash.png", splash)]
files += [("/Програми/" + os.path.basename(p), p) for p in sys.argv[8:]]
data = bytearray(b"ZPAK" + struct.pack("<I", len(files)))
for path, src in files:
    b, name = open(src, "rb").read(), path.encode()
    data += struct.pack("<H", len(name)) + name + struct.pack("<I", len(b)) + b
open(pak_out, "wb").write(data)
open(txt_out, "w").write(f"build={build}\nversion={version}\nsize={len(data)}\nsha256={hashlib.sha256(data).hexdigest()}\n")
print(f"update: Zenys {version}, {len(data) // 1024} KiB")
