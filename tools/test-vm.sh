#!/usr/bin/env bash
# Zenys OS - пуска ISO-то във виртуална машина (QEMU) и прави снимки на екрана.
# Употреба: tools/test-vm.sh <iso> <изходна папка> [uefi|secureboot|bios] [секунди] [интервал]
# Нужно: qemu-system-x86 ovmf
set -euo pipefail
ISO="$1"; OUTDIR="$2"; MODE="${3:-uefi}"; TOTAL="${4:-600}"; STEP="${5:-30}"
mkdir -p "$OUTDIR"
MON="$OUTDIR/monitor.sock"; rm -f "$MON"
ACCEL="tcg,thread=multi"; [ -e /dev/kvm ] && ACCEL=kvm

FW=()
case "$MODE" in
    uefi)
        cp /usr/share/OVMF/OVMF_VARS_4M.fd "$OUTDIR/vars.fd"
        FW=(-drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd
            -drive if=pflash,format=raw,file="$OUTDIR/vars.fd") ;;
    secureboot)
        cp /usr/share/OVMF/OVMF_VARS_4M.ms.fd "$OUTDIR/vars.fd"
        FW=(-machine q35,smm=on -global driver=cfi.pflash01,property=secure,value=on
            -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.secboot.fd
            -drive if=pflash,format=raw,file="$OUTDIR/vars.fd") ;;
    bios) ;;
esac

qemu-system-x86_64 -accel "$ACCEL" -m 6144 -smp 4 "${FW[@]}" \
    -cdrom "$ISO" -boot d -vga virtio -display none \
    -monitor unix:"$MON",server,nowait -serial file:"$OUTDIR/serial.log" &
QPID=$!
trap 'kill $QPID 2>/dev/null || true' EXIT

t=0
while [ $t -le "$TOTAL" ] && kill -0 $QPID 2>/dev/null; do
    sleep "$STEP"; t=$((t + STEP))
    printf 'screendump %s/shot-%04d.ppm\n' "$OUTDIR" "$t" | socat - UNIX-CONNECT:"$MON" >/dev/null 2>&1 || true
done
echo "Снимки: $OUTDIR"
