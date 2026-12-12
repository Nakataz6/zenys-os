#!/usr/bin/env python3
"""Подготвя зареждането със стар BIOS за инсталираната система:
MBR кодът на GRUB (boot.img) и core.img, които инсталаторът записва в началото на диска.
core.img стои от сектор 34 (в дяла „BIOS boot“, сектори 34..2047).
Употреба: make_bios_boot.py boot.img core.img изход-mbr.bin изход-core.bin"""
import struct, sys
CORE_LBA = 34
boot, core = bytearray(open(sys.argv[1], "rb").read()), bytearray(open(sys.argv[2], "rb").read())
assert len(boot) == 512
struct.pack_into("<Q", boot, 0x5C, CORE_LBA)       # откъде boot.img чете първия сектор на core.img
boot[0x66:0x68] = b"\x90\x90"                       # като grub-install: винаги твърд диск
core += b"\0" * (-len(core) % 512)
sectors = len(core) // 512
assert sectors <= 2048 - CORE_LBA, f"core.img is too big: {sectors} sectors"
start, length, seg = struct.unpack_from("<QHH", core, 0x1F4)   # списъкът с блокове в diskboot.img
assert seg == 0x820 and length == sectors - 1, (start, length, seg, sectors)
struct.pack_into("<Q", core, 0x1F4, CORE_LBA + 1)
open(sys.argv[3], "wb").write(boot[:440])
open(sys.argv[4], "wb").write(core)
print(f"BIOS boot: core.img {sectors} sectors at LBA {CORE_LBA}")
