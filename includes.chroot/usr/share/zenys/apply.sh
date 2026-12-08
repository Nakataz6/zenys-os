#!/bin/bash
# Zenys OS: прилага настройките на Zenys. Пуска се при сглобяването и след всяка
# актуализация на пакета zenys-desktop. Може да се пуска многократно.
set -u
in_build="${ZENYS_BUILD:-0}"
# Издание: home, pro, lite или lyptto (записва се при сглобяването на ISO-то)
edition="$(cat /etc/zenys/edition 2>/dev/null || echo home)"
case "$edition" in pro|lite|lyptto) ;; *) edition=home ;; esac

# ---- Без надписи на Ubuntu (Ubuntu си остава отдолу)
divert_off() {   # махаме файл на друг пакет, без актуализациите да го връщат
    local f="$1"
    mkdir -p /var/lib/zenys/off
    dpkg-divert --quiet --local --rename --divert "/var/lib/zenys/off/$(echo "$f" | tr / _)" --add "$f" 2>/dev/null || true
}
for f in /etc/update-motd.d/10-help-text /etc/update-motd.d/50-motd-news \
         /etc/update-motd.d/91-contract-ua-esm-status /etc/update-motd.d/91-release-upgrade \
         /etc/apt/apt.conf.d/20apt-esm-hook.conf; do
    divert_off "$f"
done
[ -f /etc/default/motd-news ] && sed -i 's/^ENABLED=.*/ENABLED=0/' /etc/default/motd-news
command -v pro >/dev/null && pro config set apt_news=false >/dev/null 2>&1 || true
# без предложение „надградете до новата версия на Ubuntu“
[ -f /etc/update-manager/release-upgrades ] && sed -i 's/^Prompt=.*/Prompt=never/' /etc/update-manager/release-upgrades
dpkg-divert --quiet --local --rename --divert /etc/legal.ubuntu --add /etc/legal 2>/dev/null || true
cat > /etc/legal <<'TXT'

Zenys OS е безплатна система от свободни програми. Условията за всяка програма
са във файловете /usr/share/doc/*/copyright. Zenys OS идва БЕЗ ГАРАНЦИЯ,
доколкото позволява законът.

TXT

# ---- Цветова схема Zenys Dark: Breeze Dark с нощно синьо
if [ -f /usr/share/color-schemes/BreezeDark.colors ]; then
    sed -e 's/^Name=.*/Name=Zenys Dark/' \
        -e 's/=41,44,48/=20,30,50/g' -e 's/=32,35,38/=13,21,37/g' -e 's/=20,22,24/=9,15,28/g' \
        -e 's/=49,54,59/=24,36,60/g' -e 's/=42,46,50/=18,28,48/g' -e 's/=27,30,32/=11,18,32/g' \
        -e 's/=61,174,233/=59,140,255/g' \
        /usr/share/color-schemes/BreezeDark.colors > /usr/share/color-schemes/ZenysDark.colors
    # Zenys Pro Dark: графит с виолетов акцент
    sed -e 's/^Name=.*/Name=Zenys Pro Dark/' \
        -e 's/=41,44,48/=22,22,30/g' -e 's/=32,35,38/=15,15,21/g' -e 's/=20,22,24/=9,9,13/g' \
        -e 's/=49,54,59/=30,29,42/g' -e 's/=42,46,50/=24,23,34/g' -e 's/=27,30,32/=12,12,18/g' \
        -e 's/=61,174,233/=139,92,246/g' \
        /usr/share/color-schemes/BreezeDark.colors > /usr/share/color-schemes/ZenysProDark.colors
fi

# ---- Екран при стартиране
ply=zenys; [ "$edition" = pro ] && ply=zenys-pro
if [ -f /usr/share/plymouth/themes/$ply/$ply.plymouth ]; then
    update-alternatives --quiet --install /usr/share/plymouth/themes/default.plymouth default.plymouth \
        /usr/share/plymouth/themes/$ply/$ply.plymouth 200
    update-alternatives --quiet --set default.plymouth /usr/share/plymouth/themes/$ply/$ply.plymouth
fi

# ---- Екран при стартиране: настройките на Plymouth са както в Ubuntu
# (изчакването на истинския графичен драйвер влоши стартирането на някои лаптопи,
# затова старият блок на Zenys се маха, ако го има)
pc=/etc/plymouth/plymouthd.conf
[ -f "$pc" ] && sed -i '/^# >>> Zenys/,/^# <<< Zenys/d' "$pc"

# ---- Облик според изданието: Pro и Lite имат свои цветове, тапет, лента, екрани и меню при стартиране
mkdir -p /var/lib/zenys
if [ "$edition" = pro ]; then
    # настройките в /etc/xdg/zenys-pro са с предимство пред тези на Home
    mkdir -p /usr/lib/environment.d
    echo 'XDG_CONFIG_DIRS=/etc/xdg/zenys-pro:/etc/xdg' > /usr/lib/environment.d/60-zenys-edition.conf
    echo 'export XDG_CONFIG_DIRS=/etc/xdg/zenys-pro:/etc/xdg' > /etc/profile.d/zenys-edition.sh
    ln -sfn /usr/share/zenys/login-background-pro.jpg /var/lib/zenys/login-background
    cat > /etc/default/grub.d/95-zenys-edition.cfg <<'GRUB'
# Zenys OS Pro - име и тема на менюто при стартиране (прави се от apply.sh)
GRUB_DISTRIBUTOR="Zenys OS Pro"
GRUB_THEME="/usr/share/grub/themes/zenys-pro/theme-unifont.txt"
GRUB
    install -Dm644 /usr/share/zenys/pro/zenys-pro-tools.desktop /usr/local/share/applications/zenys-pro-tools.desktop
    systemctl enable zenys-pro-tools.service >/dev/null 2>&1 || true
elif [ "$edition" = lite ] || [ "$edition" = lyptto ]; then
    # Lite (по-леки ефекти, без търсене в съдържанието на файловете) и Lyptto (батерия,
    # тъчпад): настройките в /etc/xdg/zenys-<издание> са с предимство пред тези на Home
    name=Lite; [ "$edition" = lyptto ] && name=Lyptto
    mkdir -p /usr/lib/environment.d
    echo "XDG_CONFIG_DIRS=/etc/xdg/zenys-$edition:/etc/xdg" > /usr/lib/environment.d/60-zenys-edition.conf
    echo "export XDG_CONFIG_DIRS=/etc/xdg/zenys-$edition:/etc/xdg" > /etc/profile.d/zenys-edition.sh
    ln -sfn "/usr/share/zenys/login-background-$edition.jpg" /var/lib/zenys/login-background
    cat > /etc/default/grub.d/95-zenys-edition.cfg <<GRUB
# Zenys OS $name - име в менюто при стартиране (прави се от apply.sh)
GRUB_DISTRIBUTOR="Zenys OS $name"
GRUB
    rm -f /usr/local/share/applications/zenys-pro-tools.desktop
    systemctl disable zenys-pro-tools.service >/dev/null 2>&1 || true
else
    rm -f /usr/lib/environment.d/60-zenys-edition.conf /etc/profile.d/zenys-edition.sh \
          /etc/default/grub.d/95-zenys-edition.cfg /usr/local/share/applications/zenys-pro-tools.desktop
    ln -sfn /usr/share/zenys/login-background.png /var/lib/zenys/login-background
    systemctl disable zenys-pro-tools.service >/dev/null 2>&1 || true
fi

# ---- Твърд диск (HDD): планировчикът BFQ веднага, без да чака рестарт
if [ "$in_build" != 1 ] && command -v udevadm >/dev/null; then
    udevadm control --reload >/dev/null 2>&1 || true
    udevadm trigger --subsystem-match=block --action=change >/dev/null 2>&1 || true
fi

# ---- Снимка на потребителя: Зени вместо инициали („ZO“) в менюто и при входа
av=/usr/share/zenys/avatar.png; [ "$edition" = pro ] && av=/usr/share/zenys/avatar-pro.png
if [ -f "$av" ]; then
    ln -sfn "$av" /var/lib/zenys/avatar.png
    mkdir -p /etc/skel
    [ -e /etc/skel/.face.icon ] || [ -L /etc/skel/.face.icon ] || ln -s /var/lib/zenys/avatar.png /etc/skel/.face.icon
    # вече създадени потребители, които още нямат своя снимка
    getent passwd | while IFS=: read -r name _ uid _ _ home _; do
        [ "$uid" -ge 1000 ] && [ "$uid" -lt 60000 ] && [ -d "$home" ] || continue
        [ -e "/var/lib/AccountsService/icons/$name" ] && continue
        [ -e "$home/.face.icon" ] || [ -L "$home/.face.icon" ] || [ -e "$home/.face" ] && continue
        ln -s /var/lib/zenys/avatar.png "$home/.face.icon" && chown -h "$uid" "$home/.face.icon"
    done
fi

# ---- Услуги на Zenys
systemctl enable zenys-flathub.service zenys-drivers.service >/dev/null 2>&1 || true
# по-бързо стартиране (особено на HDD): тези две услуги не са нужни на работен плот.
# e2scrub_reap само чисти временни снимки на e2scrub (~20 с при стартиране на HDD),
# networkd-dispatcher е за systemd-networkd, а Zenys ползва NetworkManager.
systemctl disable e2scrub_reap.service networkd-dispatcher.service >/dev/null 2>&1 || true

# ---- Влизане направо: лого на лаптопа -> Zenys OS със Зени -> работният плот
# Еднократно (след инсталиране или с тази актуализация): ако в системата има само един
# потребител, SDDM го вписва сам. Ако после се изключи от Системни настройки ->
# Екран за вход (kde_settings.conf се чете след нашия файл), повече не се включва.
# Ръчно изключване: sudo rm /etc/sddm.conf.d/20-zenys-autologin.conf
al_done=/var/lib/zenys/autologin-set
if [ "$in_build" != 1 ] && ! grep -qw boot=casper /proc/cmdline 2>/dev/null && [ ! -e "$al_done" ]; then
    users="$(getent passwd | awk -F: '$3>=1000 && $3<60000 && $6 ~ /^\/home\// && $7 !~ /(nologin|false)$/ {print $1}')"
    sess=""
    for f in plasma.desktop plasmawayland.desktop; do
        [ -f "/usr/share/wayland-sessions/$f" ] && { sess="$f"; break; }
    done
    if [ -n "$users" ] && [ "$(printf '%s\n' "$users" | wc -l)" = 1 ] && [ -n "$sess" ]; then
        if ! grep -qs '^User=.\+' /etc/sddm.conf /etc/sddm.conf.d/*.conf; then
            mkdir -p /etc/sddm.conf.d
            printf '# Zenys OS: влизане направо (изключване: изтрий този файл)\n[Autologin]\nUser=%s\nSession=%s\nRelogin=false\n' \
                "$users" "$sess" > /etc/sddm.conf.d/20-zenys-autologin.conf
        fi
        mkdir -p /var/lib/zenys && touch "$al_done"
    fi
fi

# ---- Docker при нужда: тръгва с първата команда docker, не при всяко стартиране.
# На HDD docker + containerd заемаха диска ~30 с точно докато системата се зарежда.
# Еднократно: ако после се включи ръчно (systemctl enable docker), не се пипа.
dk_done=/var/lib/zenys/docker-on-demand
if [ "$in_build" != 1 ] && [ ! -e "$dk_done" ] && [ -f /usr/lib/systemd/system/docker.socket ]; then
    if systemctl is-enabled --quiet docker.service 2>/dev/null; then
        systemctl disable docker.service containerd.service >/dev/null 2>&1 || true
        systemctl enable docker.socket >/dev/null 2>&1 || true
    fi
    mkdir -p /var/lib/zenys && touch "$dk_done"
fi

# ---- Графичният драйвер още в началото (в initramfs)
# Ubuntu вече не слага драйверите на видеокартите в initramfs: екранът при стартиране
# тръгва на временен драйвер, а истинският (напр. amdgpu) се зарежда от диска чак след
# това. На HP EliteBook 725 G4 с HDD: simpledrm на 9 с, amdgpu на 31 с - всяка смяна
# гаси екрана и Zenys OS се показва 3 пъти. Тук драйверът на ТАЗИ видеокарта се зарежда
# в първите секунди и логото се показва веднъж. Само amdgpu/radeon/i915/xe (не NVIDIA).
im=/etc/initramfs-tools/modules
if [ "$in_build" != 1 ] && ! grep -qw boot=casper /proc/cmdline 2>/dev/null && [ -f "$im" ]; then
    gpu=""
    for c in /sys/class/drm/card[0-9]*; do
        [ -e "$c/device/driver" ] || continue
        d="$(basename "$(readlink -f "$c/device/driver")")"
        case "$d" in amdgpu|radeon|i915|xe) case " $gpu " in *" $d "*) ;; *) gpu="$gpu $d" ;; esac ;; esac
    done
    sed -i '/^# >>> Zenys: видеокарта/,/^# <<< Zenys: видеокарта/d' "$im"
    if [ -n "$gpu" ] && [ ! -e /etc/zenys/no-early-gpu ]; then
        { echo "# >>> Zenys: видеокарта (от apply.sh; изключване: sudo touch /etc/zenys/no-early-gpu)"
          for d in $gpu; do echo "$d"; done
          echo "# <<< Zenys: видеокарта"; } >> "$im"
    fi
fi

# ---- Без втори екран след входа и в профилите на вече създадени потребители
# Plasma копира облика в ~/.config/kdedefaults/ksplashrc и той е над /etc/xdg, затова
# там остава „екран при влизане“. Еднократно: махаме го само ако е наш или Breeze
# (ако потребителят си е избрал друг, не го пипаме).
ks_done=/var/lib/zenys/ksplash-off
if [ "$in_build" != 1 ] && [ ! -e "$ks_done" ]; then
    getent passwd | while IFS=: read -r name _ uid _ _ home _; do
        [ "$uid" -ge 1000 ] && [ "$uid" -lt 60000 ] && [ -d "$home/.config" ] || continue
        for f in "$home/.config/kdedefaults/ksplashrc" "$home/.config/ksplashrc"; do
            [ -f "$f" ] || continue
            th="$(sed -n 's/^Theme=//p' "$f" | tail -1)"
            case "$th" in ""|org.zenys.*|org.kde.breeze.desktop|None) ;; *) continue ;; esac
            printf '[KSplash]\nEngine=none\nTheme=None\n' > "$f" && chown "$uid" "$f"
        done
    done
    mkdir -p /var/lib/zenys && touch "$ks_done"
fi

# ---- На инсталирана система: новото лого при стартиране и в менюто
if [ "$in_build" != 1 ] && ! grep -qw boot=casper /proc/cmdline 2>/dev/null; then
    update-initramfs -u >/dev/null 2>&1 || true
    [ -f /boot/grub/grub.cfg ] && update-grub >/dev/null 2>&1 || true
fi
exit 0
