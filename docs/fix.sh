#!/bin/bash
# Zenys OS 2.0 / 2.0.1 - поправка на инсталатора за компютри с UEFI.
# Пусни я в живата сесия (от флашката), ПРЕДИ да стартираш инсталатора:
#   curl -fsSL nakataz6.github.io/zenys-os/fix.sh | sudo bash
# В 2.0.2 тези поправки са вградени и това не е нужно.
set -e
C=/etc/calamares
M=$C/modules
if [ ! -f "$C/settings.conf" ]; then
    echo "❌ Не намирам инсталатора. Пусни командата от флашката с Zenys OS (живата сесия)."
    exit 1
fi
# 1) /tmp на новата система и без теглене на пакети от флашката (грешките mkdir и bootloader)
cat > "$M/before_bootloader_context.conf" <<'CONF'
---
firmwareType:
    bios: "-/bin/sh -c 'mkdir -p /tmp && chmod 1777 /tmp'"
    "*": "-/bin/sh -c 'mkdir -p /tmp && chmod 1777 /tmp'"
CONF
# 2) махането на източника от флашката не спира, ако го няма
cat > "$M/shellprocess_rmcdrom.conf" <<'CONF'
---
dontChroot: true
timeout: 30
script:
    - "-rm -f ${ROOT}/etc/apt/sources.list.d/cdrom.sources"
    - "-umount ${ROOT}/cdrom"
    - "-rmdir ${ROOT}/cdrom"
CONF
# 3) без стъпката automirror (грешката с sources.list)
sed -i '/^  - automirror$/d' "$C/settings.conf"
# 4) без пакета kubuntu-installer-prompt (грешката „Package Manager error“)
sed -i '/kubuntu-installer-prompt/d' "$M/packages.conf"

ok=1
grep -q "1777" "$M/before_bootloader_context.conf" || ok=0
grep -q "automirror" "$C/settings.conf" && ok=0
grep -q "kubuntu-installer-prompt" "$M/packages.conf" && ok=0
if [ $ok = 1 ]; then
    echo "✅ Готово! Инсталаторът е поправен. Сега пусни „Инсталирай Zenys OS“."
    echo "   (Не рестартирай преди инсталацията - живата сесия не помни промените.)"
else
    echo "❌ Нещо не мина. Снимай този екран и го прати."
    exit 1
fi
