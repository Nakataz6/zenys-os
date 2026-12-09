#!/usr/bin/env bash
# Zenys OS - ISO builder
# Сглобява zenys-os-<версия>-amd64.iso от Ubuntu 26.04 LTS + KDE Plasma.
#
# Употреба (като root, на Ubuntu/Debian машина):
#   sudo ./build.sh            # всички етапи
#   sudo ./build.sh bootstrap  # само основната система
#   sudo ./build.sh chroot     # инсталиране на пакети и брандинг
#   sudo ./build.sh iso        # squashfs + ISO
#   sudo ./build.sh clean      # изтрива work/
#
# Издание: Home (по подразбиране) или Pro:
#   sudo ZENYS_EDITION=pro ./build.sh   (или lite, lyptto, security)
#
# Нужни пакети на машината за сглобяване:
#   debootstrap xorriso squashfs-tools mtools dosfstools
#   grub-pc-bin grub-efi-amd64-bin grub-common
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
# shellcheck source=config/zenys.conf
source "$HERE/config/zenys.conf"
ZENYS_EDITION="${ZENYS_EDITION:-home}"
ZENYS_PRODUCT="Zenys OS"
case "$ZENYS_EDITION" in
    home) ;;
    pro)  source "$HERE/config/edition-pro.conf" ;;
    lite) source "$HERE/config/edition-lite.conf" ;;
    lyptto) source "$HERE/config/edition-lyptto.conf" ;;
    security) source "$HERE/config/edition-security.conf" ;;
    *)    echo "Непознато издание: $ZENYS_EDITION (home, pro, lite, lyptto или security)" >&2; exit 1 ;;
esac

if [ "$ZENYS_EDITION" = home ]; then
    WORK="${WORK:-$HERE/work}"
else
    WORK="${WORK:-$HERE/work-$ZENYS_EDITION}"
fi
ROOTFS="$WORK/rootfs"
ISODIR="$WORK/iso"
OUT="${OUT:-$HERE/out}"
if [ "$ZENYS_EDITION" = home ]; then
    ISO_NAME="zenys-os-${ZENYS_VERSION}-amd64.iso"
else
    ISO_NAME="zenys-os-${ZENYS_EDITION}-${ZENYS_VERSION}-amd64.iso"
fi

log() { printf '\n\033[1;34m==> %s\033[0m\n' "$*"; }
die() { printf '\033[1;31mГрешка: %s\033[0m\n' "$*" >&2; exit 1; }

[ "$(id -u)" = 0 ] || die "стартирай с sudo"

mount_chroot() {
    for d in dev dev/pts proc sys run; do
        mountpoint -q "$ROOTFS/$d" || mount --bind "/$d" "$ROOTFS/$d"
    done
}
umount_chroot() {
    for d in run sys proc dev/pts dev; do
        mountpoint -q "$ROOTFS/$d" && umount -l "$ROOTFS/$d" || true
    done
}
trap umount_chroot EXIT

stage_bootstrap() {
    if [ -f "$WORK/.bootstrap-done" ]; then log "bootstrap: вече е готов"; return; fi
    log "bootstrap: Ubuntu $UBUNTU_SUITE ($UBUNTU_MIRROR)"
    # По-старите debootstrap не познават новите версии; всички Ubuntu версии ползват gutsy скрипта
    [ -e "/usr/share/debootstrap/scripts/$UBUNTU_SUITE" ] || \
        ln -s gutsy "/usr/share/debootstrap/scripts/$UBUNTU_SUITE"
    rm -rf "$ROOTFS"; mkdir -p "$ROOTFS"
    debootstrap --arch=amd64 --variant=minbase \
        --components=main,restricted,universe,multiverse \
        "$UBUNTU_SUITE" "$ROOTFS" "$UBUNTU_MIRROR"
    touch "$WORK/.bootstrap-done"
}

stage_chroot() {
    [ -f "$WORK/.bootstrap-done" ] || die "първо пусни: ./build.sh bootstrap"
    log "chroot: копиране на файловете на Zenys OS"
    cp -a "$HERE/includes.chroot/." "$ROOTFS/"
    install -d "$ROOTFS/tmp/zenys"
    cp "$HERE/config/zenys.conf" "$HERE/config/packages.list" \
       "$HERE/config/chroot-setup.sh" "$ROOTFS/tmp/zenys/"
    # изданието: Pro добавя своите пакети и име
    : > "$ROOTFS/tmp/zenys/edition.conf"
    if [ "$ZENYS_EDITION" != home ]; then
        cp "$HERE/config/edition-$ZENYS_EDITION.conf" "$ROOTFS/tmp/zenys/edition.conf"
        cp "$HERE/config/packages-$ZENYS_EDITION.list" "$ROOTFS/tmp/zenys/packages-edition.list"
    fi
    log "chroot: пакетът zenys-desktop"
    "$HERE/tools/make-deb.sh" "$ROOTFS/tmp/zenys"
    rm -f "$ROOTFS/etc/resolv.conf"; cp /etc/resolv.conf "$ROOTFS/etc/resolv.conf"
    # Ако машината за сглобяване е зад прокси, apt в chroot също го ползва (само при сглобяване)
    local proxyconf="$ROOTFS/etc/apt/apt.conf.d/00zenys-build-proxy"
    rm -f "$proxyconf"
    if [ -n "${https_proxy:-${HTTPS_PROXY:-}}" ]; then
        echo "Acquire::https::Proxy \"${https_proxy:-$HTTPS_PROXY}\";" >> "$proxyconf"
        if [ -n "${SSL_CERT_FILE:-}" ] && [ -f "$SSL_CERT_FILE" ]; then
            cp "$SSL_CERT_FILE" "$ROOTFS/tmp/zenys/build-ca.crt"
            echo 'Acquire::https::CAInfo "/tmp/zenys/build-ca.crt";' >> "$proxyconf"
        fi
    fi
    mount_chroot
    log "chroot: инсталиране на пакети (това отнема време)"
    chroot "$ROOTFS" /usr/bin/env -i HOME=/root PATH=/usr/local/sbin:/usr/sbin:/usr/bin:/sbin:/bin \
        LANG=C.UTF-8 DEBIAN_FRONTEND=noninteractive \
        bash /tmp/zenys/chroot-setup.sh
    umount_chroot
    rm -rf "$ROOTFS/tmp/zenys" "$proxyconf"
    touch "$WORK/.chroot-done"
}

stage_iso() {
    [ -f "$WORK/.chroot-done" ] || die "първо пусни: ./build.sh chroot"
    umount_chroot
    log "iso: подготвяне на файловете"
    rm -rf "$ISODIR"
    mkdir -p "$ISODIR"/{casper,boot/grub,.disk,EFI/boot}

    local kernel initrd
    kernel="$(ls -1 "$ROOTFS"/boot/vmlinuz-* | sort -V | tail -1)"
    initrd="$(ls -1 "$ROOTFS"/boot/initrd.img-* | sort -V | tail -1)"
    cp "$kernel" "$ISODIR/casper/vmlinuz"
    cp "$initrd" "$ISODIR/casper/initrd"

    # Описание на диска (casper и подписаният GRUB го търсят)
    echo "$ZENYS_PRODUCT $ZENYS_VERSION \"$ZENYS_CODENAME\" - amd64 ($(date +%Y%m%d))" > "$ISODIR/.disk/info"
    touch "$ISODIR/.disk/base_installable"
    echo "full_cd/single" > "$ISODIR/.disk/cd_type"

    # Списък на пакетите (ползва се от инсталатора за премахване на live-пакетите)
    chroot "$ROOTFS" dpkg-query -W --showformat='${Package} ${Version}\n' \
        > "$ISODIR/casper/filesystem.manifest"
    cp "$HERE/config/live-only.list" "$ISODIR/casper/filesystem.manifest-remove"

    # squashfs се прави наново само ако системата е променена след последния път
    local sq="$WORK/filesystem.squashfs"
    if [ ! -f "$sq" ] || [ "$WORK/.chroot-done" -nt "$sq" ]; then
        log "iso: компресиране на системата (squashfs)"
        mksquashfs "$ROOTFS" "$sq" \
            -noappend -comp xz -b 1M -Xdict-size 100% -Xbcj x86 \
            -wildcards -e boot/grub -e var/cache/apt/archives -e 'tmp/*'
    else
        log "iso: системата не е променена, ползвам готовия squashfs"
    fi
    ln "$sq" "$ISODIR/casper/filesystem.squashfs" 2>/dev/null || cp "$sq" "$ISODIR/casper/filesystem.squashfs"
    du -sx --block-size=1 "$ROOTFS" | cut -f1 > "$ISODIR/casper/filesystem.size"

    log "iso: меню за стартиране (GRUB)"
    cp -r "$HERE/iso/grub/." "$ISODIR/boot/grub/"
    sed -i "s/@VERSION@/$ZENYS_VERSION/g; s/@CODENAME@/$ZENYS_CODENAME/g; s/Zenys OS/$ZENYS_PRODUCT/g" \
        "$ISODIR/boot/grub/grub.cfg"
    mkdir -p "$ISODIR/boot/grub/themes"
    local gtheme="zenys"; [ -d "$HERE/includes.chroot/usr/share/grub/themes/zenys-$ZENYS_EDITION" ] && gtheme="zenys-$ZENYS_EDITION"
    # менюто на флашката винаги търси темата в themes/zenys
    cp -r "$HERE/includes.chroot/usr/share/grub/themes/$gtheme" "$ISODIR/boot/grub/themes/zenys"
    cp "$ROOTFS/usr/share/grub/unicode.pf2" "$ISODIR/boot/grub/" 2>/dev/null || true

    # UEFI (с Secure Boot): подписани shim + GRUB от Ubuntu
    cp "$ROOTFS/usr/lib/shim/shimx64.efi.signed.latest" "$ISODIR/EFI/boot/bootx64.efi" 2>/dev/null \
        || cp "$ROOTFS/usr/lib/shim/shimx64.efi.signed" "$ISODIR/EFI/boot/bootx64.efi"
    cp "$ROOTFS/usr/lib/shim/mmx64.efi" "$ISODIR/EFI/boot/mmx64.efi"
    cp "$ROOTFS/usr/lib/grub/x86_64-efi-signed/gcdx64.efi.signed" "$ISODIR/EFI/boot/grubx64.efi"

    local efiimg="$WORK/efi.img"
    rm -f "$efiimg"
    mkfs.vfat -C -n ZENYS_EFI "$efiimg" 8192 >/dev/null
    mmd -i "$efiimg" ::/EFI ::/EFI/boot
    mcopy -i "$efiimg" "$ISODIR"/EFI/boot/*.efi ::/EFI/boot/
    mkdir -p "$ISODIR/boot/grub/efi"; cp "$efiimg" "$ISODIR/boot/grub/efi.img"

    # BIOS (стари компютри / виртуални машини)
    mkdir -p "$ISODIR/boot/grub/i386-pc"
    grub-mkimage -O i386-pc-eltorito -p /boot/grub -o "$ISODIR/boot/grub/i386-pc/eltorito.img" \
        biosdisk iso9660 part_msdos part_gpt normal configfile search linux echo \
        all_video gfxterm gfxmenu gfxterm_background png font ls test halt reboot \
        regexp loadenv
    cp /usr/lib/grub/i386-pc/*.mod /usr/lib/grub/i386-pc/*.lst "$ISODIR/boot/grub/i386-pc/"

    log "iso: записване на $ISO_NAME"
    mkdir -p "$OUT"
    xorriso -as mkisofs -r -V "$ZENYS_ISO_LABEL" -J -joliet-long -l -iso-level 3 \
        -partition_offset 16 \
        --grub2-mbr /usr/lib/grub/i386-pc/boot_hybrid.img \
        --mbr-force-bootable \
        -append_partition 2 0xEF "$efiimg" \
        -appended_part_as_gpt \
        -c boot/boot.cat \
        -b boot/grub/i386-pc/eltorito.img -no-emul-boot -boot-load-size 4 -boot-info-table --grub2-boot-info \
        -eltorito-alt-boot \
        -e '--interval:appended_partition_2:all::' -no-emul-boot \
        -o "$OUT/$ISO_NAME" "$ISODIR"

    (cd "$OUT" && sha256sum "$ISO_NAME" > "$ISO_NAME.sha256")
    log "Готово: $OUT/$ISO_NAME ($(du -h "$OUT/$ISO_NAME" | cut -f1))"
}

case "${1:-all}" in
    bootstrap) stage_bootstrap ;;
    chroot)    stage_chroot ;;
    iso)       stage_iso ;;
    all)       stage_bootstrap; stage_chroot; stage_iso ;;
    clean)     umount_chroot; rm -rf "$WORK" ;;
    *) die "непознат етап: $1" ;;
esac
