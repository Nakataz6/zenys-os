#!/bin/bash
# Zenys OS: прилага настройките на Zenys. Пуска се при сглобяването и след всяка
# актуализация на пакета zenys-desktop. Може да се пуска многократно.
set -u
in_build="${ZENYS_BUILD:-0}"
# Издание: home, pro, lite, lyptto или security (записва се при сглобяването на ISO-то)
edition="$(cat /etc/zenys/edition 2>/dev/null || echo home)"
case "$edition" in pro|lite|lyptto|security) ;; *) edition=home ;; esac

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
    # Zenys Security Dark: почти черно с неоново зелен акцент (Lyppo Security)
    sed -e 's/^Name=.*/Name=Zenys Security Dark/' \
        -e 's/=41,44,48/=14,20,17/g' -e 's/=32,35,38/=9,14,11/g' -e 's/=20,22,24/=4,8,6/g' \
        -e 's/=49,54,59/=20,30,25/g' -e 's/=42,46,50/=16,24,20/g' -e 's/=27,30,32/=7,12,9/g' \
        -e 's/=61,174,233/=34,197,94/g' \
        /usr/share/color-schemes/BreezeDark.colors > /usr/share/color-schemes/ZenysSecurityDark.colors
    # Глобални теми за избор (Настройки → Облик → Глобална тема)
    # Zenys Изгрев: нощно синьо с оранжев акцент
    sed -e 's/^Name=.*/Name=Zenys Изгрев/' \
        -e 's/=41,44,48/=20,26,48/g' -e 's/=32,35,38/=14,20,40/g' -e 's/=20,22,24/=8,12,26/g' \
        -e 's/=49,54,59/=28,36,62/g' -e 's/=42,46,50/=22,30,54/g' -e 's/=27,30,32/=11,16,32/g' \
        -e 's/=61,174,233/=245,158,11/g' \
        /usr/share/color-schemes/BreezeDark.colors > /usr/share/color-schemes/ZenysIzgrev.colors
    # Zenys Неон: почти черно с лилав акцент
    sed -e 's/^Name=.*/Name=Zenys Неон/' \
        -e 's/=41,44,48/=20,14,32/g' -e 's/=32,35,38/=13,9,23/g' -e 's/=20,22,24/=7,4,14/g' \
        -e 's/=49,54,59/=30,22,48/g' -e 's/=42,46,50/=24,17,40/g' -e 's/=27,30,32/=10,6,20/g' \
        -e 's/=61,174,233/=168,85,247/g' \
        /usr/share/color-schemes/BreezeDark.colors > /usr/share/color-schemes/ZenysNeon.colors
    # Zenys Бриз: тъмно тюркоазено
    sed -e 's/^Name=.*/Name=Zenys Бриз/' \
        -e 's/=41,44,48/=14,38,44/g' -e 's/=32,35,38/=10,30,36/g' -e 's/=20,22,24/=5,18,22/g' \
        -e 's/=49,54,59/=20,50,58/g' -e 's/=42,46,50/=16,42,50/g' -e 's/=27,30,32/=8,24,28/g' \
        -e 's/=61,174,233/=20,184,166/g' \
        /usr/share/color-schemes/BreezeDark.colors > /usr/share/color-schemes/ZenysBriz.colors
fi
# Zenys Утро: светла, с розов акцент
if [ -f /usr/share/color-schemes/BreezeLight.colors ]; then
    sed -e 's/^Name=.*/Name=Zenys Утро/' \
        -e 's/=239,240,241/=246,244,250/g' -e 's/=227,229,231/=236,233,243/g' \
        -e 's/=61,174,233/=240,86,122/g' -e 's/=163,212,250/=250,190,205/g' \
        /usr/share/color-schemes/BreezeLight.colors > /usr/share/color-schemes/ZenysUtro.colors
fi

# ---- Екран при стартиране
# всяко издание има свой екран: свое лого вместо надписа „Zenys“ и свой тапет
ply=zenys; [ "$edition" != home ] && [ -d "/usr/share/plymouth/themes/zenys-$edition" ] && ply="zenys-$edition"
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
elif [ "$edition" = lite ] || [ "$edition" = lyptto ] || [ "$edition" = security ]; then
    # Lite (по-леки ефекти, без търсене в съдържанието на файловете), Lyptto (батерия,
    # тъчпад) и Lyppo Security (тъмен облик, инструменти за сигурност):
    # настройките в /etc/xdg/zenys-<издание> са с предимство пред тези на Home
    name=Lite; [ "$edition" = lyptto ] && name=Lyptto; [ "$edition" = security ] && name="Lyppo Security"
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

# ---- Zenys Update Center (тестова версия): засега в менюто само на Lite.
# На другите издания може да се пусне с командата zenys-update.
if [ "$edition" = lite ]; then
    install -Dm644 /usr/share/zenys/update/zenys-update.desktop /usr/local/share/applications/zenys-update.desktop
else
    rm -f /usr/local/share/applications/zenys-update.desktop
fi

# ---- Lyppo Security: „Lyppo Security Инструменти“, меню „Сигурност“ с подменюта и командите в него
SEC=/usr/share/zenys/security
if [ "$edition" = security ] && [ -d "$SEC" ]; then
    mkdir -p /usr/local/share/applications /etc/xdg/menus/applications-merged
    install -m644 "$SEC/zenys-security-tools.desktop" /usr/local/share/applications/zenys-security-tools.desktop
    install -m644 "$SEC/zenys-security.menu" /etc/xdg/menus/applications-merged/zenys-security.menu
    rm -f /usr/local/share/applications/zenys-sec-*.desktop
    cp "$SEC"/applications/zenys-sec-*.desktop /usr/local/share/applications/
    # Wireshark лови трафик без root за потребителите в групата wireshark
    if [ "$in_build" != 1 ] && getent group wireshark >/dev/null; then
        getent passwd | while IFS=: read -r name _ uid _; do
            [ "$uid" -ge 1000 ] && [ "$uid" -lt 60000 ] && usermod -aG wireshark "$name" 2>/dev/null || true
        done
    fi
else
    rm -f /usr/local/share/applications/zenys-security-tools.desktop /usr/local/share/applications/zenys-sec-*.desktop \
          /etc/xdg/menus/applications-merged/zenys-security.menu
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
# звукът на Zenys: вече не при стартиране, а щом въведеш паролата и натиснеш „Вход“
systemctl disable zenys-boot-sound.service >/dev/null 2>&1 || true
systemctl --global enable zenys-login-sound.service >/dev/null 2>&1 || true
# „Обнови работния плот“ в менюто с десен бутон
/usr/lib/zenys/desktop-refresh-patch || true
# по-бързо стартиране (особено на HDD): тези две услуги не са нужни на работен плот.
# e2scrub_reap само чисти временни снимки на e2scrub (~20 с при стартиране на HDD),
# networkd-dispatcher е за systemd-networkd, а Zenys ползва NetworkManager.
systemctl disable e2scrub_reap.service networkd-dispatcher.service >/dev/null 2>&1 || true

# ---- Екран за вход: Zenys OS -> екранът за вход (без автоматично влизане)
# Махаме автоматичното влизане, ако е от нашата актуализация от 08.12.2026
rm -f /etc/sddm.conf.d/20-zenys-autologin.conf /var/lib/zenys/autologin-set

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

# ---- След паролата: направо работният плот, без екран „Добре дошли“ (по желание)
# Plasma копира облика в ~/.config/kdedefaults/ksplashrc, който е над /etc/xdg. Еднократно
# изключваме екрана там, ако е бил наш, на Breeze или вече изключен (чужда тема не пипаме).
ks_done=/var/lib/zenys/ksplash-none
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

# ---- По-бързо отваряне на програмите
# Ако swap-ът е само zram (компресиран в RAM, много бърз), е по-добре рядко ползваното да
# отиде там, а свободната RAM да пази файловете на програмите: второто отваряне е от
# паметта, не от диска (така е и във Fedora и Pop!_OS). Със swap на диска - не пипаме.
zc=/etc/sysctl.d/91-zenys-zram.conf
if [ "$in_build" != 1 ]; then
    if [ -f /etc/default/zramswap ] && ! awk '$1 !~ /^#/ && $3 == "swap"' /etc/fstab 2>/dev/null | grep -q .; then
        printf '# Zenys OS (apply.sh): swap-ът е само zram\nvm.swappiness = 150\nvm.page-cluster = 0\n' > "$zc"
    else
        rm -f "$zc"
    fi
    sysctl -q --system >/dev/null 2>&1 || true
fi
# preload учи кои програми ползваш и ги зарежда в паметта предварително. Помага на
# твърд диск (HDD); на SSD няма полза, затова там е изключен.
if [ "$in_build" != 1 ] && { [ -e /etc/init.d/preload ] || [ -e /usr/lib/systemd/system/preload.service ]; }; then
    src="$(findmnt -no SOURCE / 2>/dev/null)"
    rota="$(lsblk -nso ROTA "$src" 2>/dev/null | tail -1 | tr -d ' ')"
    if [ "$rota" = 1 ]; then
        systemctl enable --now preload >/dev/null 2>&1 || true
    else
        systemctl disable --now preload >/dev/null 2>&1 || true
    fi
fi

# ---- На инсталирана система: новото лого при стартиране и в менюто
if [ "$in_build" != 1 ] && ! grep -qw boot=casper /proc/cmdline 2>/dev/null; then
    # логото на лаптопа (HP, Lenovo...) от фърмуера: GRUB го рисува, докато зарежда системата.
    # Изключване: sudo touch /etc/zenys/no-oem-logo
    bgrt=/sys/firmware/acpi/bgrt
    tmpb="$(mktemp --suffix=.bmp)"
    has=0; ox=0; oy=0
    if [ ! -e /etc/zenys/no-oem-logo ] && [ -r "$bgrt/image" ] && cat "$bgrt/image" > "$tmpb" 2>/dev/null && [ -s "$tmpb" ]; then
        has=1; ox="$(cat "$bgrt/xoffset" 2>/dev/null || echo 0)"; oy="$(cat "$bgrt/yoffset" 2>/dev/null || echo 0)"
    fi
    # (в екрана при стартиране вече не се рисува: той тръгва по-късно и логото застъпваше Zenys)
    rm -f /usr/share/plymouth/themes/zenys*/oem.png
    # GRUB рисува същото лого на черен фон: при включването си той изчиства екрана (текстов режим),
    # а така логото на лаптопа остава през цялото зареждане, докато се появи логото на Zenys.
    rm -f /etc/default/grub.d/97-zenys-oem.cfg
    if [ "$has" = 1 ]; then
        res=""
        for m in /sys/class/drm/card*-eDP-*/modes /sys/class/drm/card*-LVDS-*/modes /sys/class/drm/card*-DSI-*/modes; do
            [ -s "$m" ] && { res="$(head -1 "$m")"; break; }
        done
        [ -n "$res" ] || res="$(tr ',' 'x' < /sys/class/graphics/fb0/virtual_size 2>/dev/null)"
        case "$res" in
            [0-9]*x[0-9]*)
                mkdir -p /boot/grub
                if ffmpeg -loglevel error -y -f lavfi -i "color=c=black:s=$res" -i "$tmpb" \
                       -filter_complex "overlay=$ox:$oy" -frames:v 1 /boot/grub/zenys-oem.png >/dev/null 2>&1; then
                    cat > /etc/default/grub.d/97-zenys-oem.cfg <<GRUBOEM
# Zenys: логото на лаптопа остава при зареждане (създадено от apply.sh; изключване: /etc/zenys/no-oem-logo)
GRUB_TERMINAL_OUTPUT=gfxterm
GRUB_THEME=
GRUB_BACKGROUND=/boot/grub/zenys-oem.png
GRUB_GFXMODE=$res,auto
GRUB_GFXPAYLOAD_LINUX=keep
GRUBOEM
                fi ;;
        esac
    fi
    rm -f "$tmpb"
    update-initramfs -u >/dev/null 2>&1 || true
    # две системи на диска: менюто се показва всеки път, затова е с темата, а не с текст
    if [ -f /boot/grub/grub.cfg ] && sed -n '/BEGIN .*30_os-prober/,/END .*30_os-prober/p' /boot/grub/grub.cfg | grep -q '^menuentry'; then
        printf '# Zenys: има и друга система - менюто е с темата\nGRUB_TERMINAL_OUTPUT=gfxterm\n' > /etc/default/grub.d/97-zenys-dualboot.cfg
        rm -f /etc/default/grub.d/97-zenys-oem.cfg
    fi
    [ -f /boot/grub/grub.cfg ] && update-grub >/dev/null 2>&1 || true
fi
exit 0
