#!/bin/bash
# Zenys OS - превръща настройките на Calamares от Kubuntu в Zenys OS.
# Изпълнява се от chroot-setup.sh след инсталирането на calamares-settings-kubuntu.
set -euo pipefail
C=/etc/calamares
M=$C/modules

# Брандинг според изданието (Home, Pro, Lite или Lyptto)
brand=zenys
ed="$(cat /etc/zenys/edition 2>/dev/null || true)"
[ -n "$ed" ] && [ -d "/usr/share/zenys/calamares/branding/zenys-$ed" ] && brand="zenys-$ed"
rm -rf "$C"/branding/zenys "$C"/branding/zenys-*
cp -r "/usr/share/zenys/calamares/branding/$brand" "$C/branding/$brand"
sed -i "s/^branding:.*/branding: $brand/" "$C/settings.conf"

# Чиста инсталация: без страницата за избор на пакети (snap и др. от Kubuntu)
sed -i '/^  - pkgselect$/d; /contextualprocess@pkgselect_action/d; /contextualprocess@pkgselect_snap_action/d' \
    "$C/settings.conf"

# Имена
sed -i 's/^distribution:.*/distribution: Zenys/' "$M/automirror.conf"
sed -i 's/kubuntu_boot/zenys_boot/; s/kubuntu_2604/zenys_os/' "$M/partition.conf"
sed -i "s/^batch-identifier:.*/batch-identifier: zenys-${ZENYS_VERSION:-2.0}-\${DATE}/" "$M/oemid.conf"
sed -i 's|^showDonateUrl:.*|showDonateUrl: false|; s|https://networkcheck.kde.org|http://connectivity-check.ubuntu.com|' \
    "$M/welcome.conf"

# Часова зона по подразбиране: София (ако няма интернет за автоматично откриване)
sed -i 's/^region:.*/region: "Europe"/; s/^zone:.*/zone: "Sofia"/' "$M/locale.conf"

# Пакети, които се махат от инсталираната система
grep -q '^      - casper$' "$M/packages.conf" || sed -i 's/      - kubuntu-installer-prompt/      - kubuntu-installer-prompt\n      - casper/' "$M/packages.conf"
sed -i '/libreoffice-help-\$LOCALE/d' "$M/packages.conf"
# kubuntu-installer-prompt го няма в Zenys, а без списъци на apt в образа
# „apt-get remove“ спира с „Unable to locate package“
sed -i '/^      - kubuntu-installer-prompt$/d' "$M/packages.conf"

# Стартер
sed -i "s/sudo -H -u kubuntu firefox/sudo -H -u ${ZENYS_LIVE_USER:-zenys} firefox/" /usr/bin/calamares-launch-normal
rm -f /usr/share/applications/kubuntu-calamares.desktop /usr/share/applications/calamares-launch-oem.desktop
# В менюто остава само нашият „Инсталирай Zenys OS“ (стандартният „Install System“ е двойник)
[ -f /usr/share/applications/calamares.desktop ] && \
    { grep -q '^NoDisplay=' /usr/share/applications/calamares.desktop || \
      sed -i '/^\[Desktop Entry\]/a NoDisplay=true' /usr/share/applications/calamares.desktop; }

# UEFI: Kubuntu тегли grub-efi и shim от пакети на диска (cdrom.sources), каквито
# нашето ISO няма, и ползва /tmp на новата система. Пакетите вече са в системата,
# затова стъпката не е нужна. Без нея инсталацията спираше с
# „mkdir /tmp/calamares-cdrom-sources: No such file or directory“.
cat > "$M/before_bootloader_context.conf" <<'CONF'
---
# Zenys OS: grub-efi-amd64-signed и shim-signed са вече инсталирани
# но /tmp трябва да го има: зареждащото меню на UEFI пише временен файл там
firmwareType:
    bios: "-/bin/sh -c 'mkdir -p /tmp && chmod 1777 /tmp'"
    "*": "-/bin/sh -c 'mkdir -p /tmp && chmod 1777 /tmp'"
CONF
# automirror пренаписва ubuntu.sources (нашият вече е верен) и после трие
# /etc/apt/sources.list, който го няма, и инсталацията спира. Не ни трябва.
sed -i '/^  - automirror$/d' "$C/settings.conf"
# Махане на източника от диска: да не спира, ако го няма
cat > "$M/shellprocess_rmcdrom.conf" <<'CONF'
---
dontChroot: true
timeout: 30
script:
    - "-rm -f ${ROOT}/etc/apt/sources.list.d/cdrom.sources"
    - "-umount ${ROOT}/cdrom"
    - "-rmdir ${ROOT}/cdrom"
    # изборът „Влизай автоматично“ от инсталатора е окончателен: apply.sh не го пипа
    - "-mkdir -p ${ROOT}/var/lib/zenys"
    - "-touch ${ROOT}/var/lib/zenys/autologin-set"
CONF

# Влизане направо (лого -> Zenys OS -> работният плот): отметката е включена,
# но може да се махне на страницата „Потребители“
if grep -q '^doAutologin:' "$M/users.conf"; then
    sed -i 's/^doAutologin:.*/doAutologin: true/' "$M/users.conf"
else
    echo 'doAutologin: true' >> "$M/users.conf"
fi

echo "Calamares: брандинг Zenys OS приложен"
