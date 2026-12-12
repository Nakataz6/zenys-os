#!/usr/bin/env python3
"""Сглобява инсталационния пакет (build/install.pak), който GRUB зарежда като модул.
Формат: "ZPAK", брой файлове (u32), после за всеки: дължина на пътя (u16), път (UTF-8),
размер (u32), съдържание. Всички числа са little-endian.
Употреба: make_install.py изход.pak BOOTX64.EFI kernel.elf папка/с/файлове програма.elf..."""
import os, struct, sys

out, efi, kernel, disk_dir, progs = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5:]
build = os.path.dirname(efi)
here = os.path.dirname(os.path.abspath(__file__))
# "#..." не са файлове: инсталаторът ги записва направо в секторите на диска (зареждане със стар BIOS)
files = [("#mbr", os.path.join(build, "bios-mbr.bin")), ("#core", os.path.join(build, "bios-core.bin")),
         ("/EFI/BOOT/BOOTX64.EFI", efi), ("/boot/zenys.elf", kernel),
         ("/boot/grub/zenys-installed.cfg", os.path.join(here, "grub-installed.cfg")),
         ("/boot/grub/splash.png", os.path.join(build, "splash.png"))]
for root, dirs, names in sorted(os.walk(disk_dir)):
    dirs.sort()
    for n in sorted(names):
        full = os.path.join(root, n)
        rel = "/" + os.path.relpath(full, disk_dir).replace(os.sep, "/")
        files.append((rel, full))
for p in progs:
    files.append(("/Програми/" + os.path.basename(p), p))

with open(out, "wb") as f:
    f.write(b"ZPAK" + struct.pack("<I", len(files)))
    for path, src in files:
        data = open(src, "rb").read()
        name = path.encode("utf-8")
        f.write(struct.pack("<H", len(name)) + name + struct.pack("<I", len(data)) + data)
print("install.pak:", len(files), "files,", os.path.getsize(out) // 1024, "KiB")
