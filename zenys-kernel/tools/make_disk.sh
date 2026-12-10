#!/usr/bin/env bash
# Създава диск с FAT32 (64 MB) за Zenys: съдържанието на disk/ + програмите в /Програми
# Употреба: tools/make_disk.sh <изход.img> <програма.elf>...
set -euo pipefail
export LC_ALL=C.UTF-8 MTOOLS_SKIP_CHECK=1
out="$(realpath -m "$1")"; shift
progs=(); for p in "$@"; do progs+=("$(realpath "$p")"); done
here="$(cd "$(dirname "$0")/.." && pwd)"
rm -f "$out"
mkfs.fat -F 32 -n ZENYS -C "$out" 65536 >/dev/null
cd "$here/disk"
find . -mindepth 1 -type d | sort | while read -r d; do mmd -i "$out" "::/${d#./}"; done
find . -type f ! -name .keep | sort | while read -r f; do mcopy -i "$out" "$f" "::/${f#./}"; done
mmd -i "$out" "::/Програми"
for p in "${progs[@]}"; do mcopy -i "$out" "$p" "::/Програми/$(basename "$p")"; done
echo "disk: $out"
