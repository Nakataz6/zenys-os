#!/usr/bin/env bash
# Zenys OS - изпълнява се ВЪТРЕ в системата (chroot) от build.sh
set -euo pipefail
set -a; source /tmp/zenys/zenys.conf; set +a
export DEBIAN_FRONTEND=noninteractive
APT="apt-get -y -o Dpkg::Options::=--force-confdef -o Dpkg::Options::=--force-confold"

step() { printf '\n--- %s\n' "$*"; }

# Без стартиране на услуги по време на сглобяването
printf '#!/bin/sh\nexit 101\n' > /usr/sbin/policy-rc.d
chmod +x /usr/sbin/policy-rc.d
# Скриптовете на пакетите питат "uname -r" и получават ядрото на машината за сглобяване.
# По време на сглобяването uname връща ядрото, инсталирано в Zenys OS.
mkdir -p /usr/local/sbin
cat > /usr/local/sbin/uname <<'UNAME'
#!/bin/sh
if [ "$1" = "-r" ]; then
    k="$(ls -1 /lib/modules 2>/dev/null | sort -V | tail -1)"
    [ -n "$k" ] && { echo "$k"; exit 0; }
fi
exec /usr/bin/uname "$@"
UNAME
chmod +x /usr/local/sbin/uname

step "APT хранилища"
rm -f /etc/apt/sources.list
# Mozilla е през HTTPS: първо сертификатите, после хранилището
if ! [ -e /etc/ssl/certs/ca-certificates.crt ]; then
    mv /etc/apt/sources.list.d/mozilla.sources /tmp/zenys/mozilla.sources
    apt-get update
    $APT install --no-install-recommends ca-certificates
    mv /tmp/zenys/mozilla.sources /etc/apt/sources.list.d/mozilla.sources
fi
apt-get update
$APT dist-upgrade

step "Език и клавиатура"
$APT install locales tzdata keyboard-configuration console-setup
sed -i 's/^# *\(bg_BG.UTF-8\)/\1/; s/^# *\(en_US.UTF-8\)/\1/' /etc/locale.gen
grep -q '^bg_BG.UTF-8' /etc/locale.gen || echo 'bg_BG.UTF-8 UTF-8' >> /etc/locale.gen
grep -q '^en_US.UTF-8' /etc/locale.gen || echo 'en_US.UTF-8 UTF-8' >> /etc/locale.gen
locale-gen
printf 'LANG=bg_BG.UTF-8\nLANGUAGE=bg:en\n' > /etc/default/locale
ln -sf /usr/share/zoneinfo/Europe/Sofia /etc/localtime
echo Europe/Sofia > /etc/timezone
cat > /etc/default/keyboard <<'EOF'
XKBMODEL="pc105"
XKBLAYOUT="us,bg"
XKBVARIANT=",phonetic"
XKBOPTIONS="grp:alt_shift_toggle"
BACKSPACE="guess"
EOF

step "Пакети"
mapfile -t PKGS < <(grep -vE '^\s*(#|$)' /tmp/zenys/packages.list)
$APT install "${PKGS[@]}" || { dpkg --configure -a; $APT install -f; $APT install "${PKGS[@]}"; }

step "Име на системата"
# os-release се презаписва при обновяване на base-files, затова го пренасочваме
for f in /usr/lib/os-release /etc/lsb-release /etc/issue /etc/issue.net; do
    dpkg-divert --quiet --local --rename --add "$f" || true
done
cat > /usr/lib/os-release <<EOF
PRETTY_NAME="Zenys OS ${ZENYS_VERSION} (${ZENYS_CODENAME})"
NAME="Zenys OS"
VERSION_ID="${ZENYS_VERSION}"
VERSION="${ZENYS_VERSION} (${ZENYS_CODENAME})"
VERSION_CODENAME=${UBUNTU_SUITE}
ID=zenys
ID_LIKE="ubuntu debian"
HOME_URL="https://github.com/Nakataz6/zenys-os"
SUPPORT_URL="https://github.com/Nakataz6/zenys-os/issues"
BUG_REPORT_URL="https://github.com/Nakataz6/zenys-os/issues"
LOGO=zenys-logo
UBUNTU_CODENAME=${UBUNTU_SUITE}
EOF
ln -sf ../usr/lib/os-release /etc/os-release
cat > /etc/lsb-release <<EOF
DISTRIB_ID=Zenys
DISTRIB_RELEASE=${ZENYS_VERSION}
DISTRIB_CODENAME=${UBUNTU_SUITE}
DISTRIB_DESCRIPTION="Zenys OS ${ZENYS_VERSION} (${ZENYS_CODENAME})"
EOF
printf 'Zenys OS %s \\n \\l\n\n' "$ZENYS_VERSION" > /etc/issue
printf 'Zenys OS %s\n' "$ZENYS_VERSION" > /etc/issue.net
echo zenys > /etc/hostname

step "Live сесия (casper)"
cat > /etc/casper.conf <<EOF
export USERNAME="${ZENYS_LIVE_USER}"
export USERFULLNAME="Zenys OS"
export HOST="zenys"
export BUILD_SYSTEM="Ubuntu"
export FLAVOUR="Zenys"
EOF


step "Екран при стартиране (Plymouth)"
update-alternatives --install /usr/share/plymouth/themes/default.plymouth default.plymouth \
    /usr/share/plymouth/themes/zenys/zenys.plymouth 200
update-alternatives --set default.plymouth /usr/share/plymouth/themes/zenys/zenys.plymouth

step "Десктоп"
# Цветова схема ZenysDark: Breeze Dark с нощно синьо и синьо за избор
sed -e 's/^Name=.*/Name=Zenys Dark/' \
    -e 's/=41,44,48/=20,30,50/g' -e 's/=32,35,38/=13,21,37/g' -e 's/=20,22,24/=9,15,28/g' \
    -e 's/=49,54,59/=24,36,60/g' -e 's/=42,46,50/=18,28,48/g' -e 's/=27,30,32/=11,18,32/g' \
    -e 's/=61,174,233/=59,140,255/g' \
    /usr/share/color-schemes/BreezeDark.colors > /usr/share/color-schemes/ZenysDark.colors
# Flathub се добавя при първото включване с интернет (zenys-flathub.service)
systemctl enable zenys-flathub.service
systemctl enable sddm.service || true
# NVIDIA: модерният режим за Wayland
grep -q nvidia-drm /etc/modprobe.d/zenys-nvidia.conf 2>/dev/null || \
    echo 'options nvidia-drm modeset=1 fbdev=1' > /etc/modprobe.d/zenys-nvidia.conf
# zram вместо голям swap файл
printf 'ALGO=zstd\nPERCENT=50\n' > /etc/default/zramswap

step "Инсталатор (Calamares)"
bash /usr/share/zenys/calamares-brand.sh

step "Почистване"
# По-лека система: махаме тежки пакети, дошли като препоръки
$APT purge fonts-noto-extra fonts-noto-cjk-extra fonts-noto-ui-extra fonts-noto-unhinted \
    vlc-l10n bpftrace bpfcc-tools python3-bpfcc libbpfcc 2>/dev/null || true
systemctl enable zenys-drivers.service
$APT autoremove --purge
apt-get clean
rm -rf /var/lib/apt/lists/* /var/cache/apt/*.bin /tmp/* /var/tmp/*
mkdir -p /var/lib/apt/lists/partial
rm -f "/boot/initrd.img-$(/usr/bin/uname -r)"   # остатък за ядрото на машината за сглобяване
update-initramfs -u -k all
rm -f /usr/sbin/policy-rc.d /usr/local/sbin/uname
: > /etc/machine-id
rm -f /var/lib/dbus/machine-id
rm -f /etc/resolv.conf && ln -s ../run/systemd/resolve/stub-resolv.conf /etc/resolv.conf
find /var/log -type f -exec truncate -s 0 {} +
echo "Zenys OS: chroot готов"
