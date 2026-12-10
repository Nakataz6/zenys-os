#!/bin/bash
# Zenys OS: събира файловете от includes.chroot в пакета zenys-desktop.
# Употреба: tools/make-deb.sh <изходна папка>
# Версията е ZENYS_VERSION + датата на последния commit, за да е еднаква
# за ISO-то и за канала за актуализации от един и същи commit.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
source "$HERE/config/zenys.conf"
OUT="${1:?изходна папка}"
mkdir -p "$OUT"
stamp="$(git -C "$HERE" log -1 --format=%cd --date=format-local:%Y%m%d%H%M 2>/dev/null || date -u +%Y%m%d%H%M)"
ver="${ZENYS_VERSION}.${stamp}"

stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
cp -a "$HERE/includes.chroot/." "$stage/"
mkdir -p "$stage/DEBIAN"
cat > "$stage/DEBIAN/control" <<CTRL
Package: zenys-desktop
Version: ${ver}
Architecture: all
Maintainer: Zenys OS <https://github.com/Nakataz6/zenys-os>
Section: misc
Priority: optional
Depends: dpkg (>= 1.20), python3, python3-pyside6.qtquick, python3-pyside6.qtmultimedia, qml6-module-qtquick, qml6-module-qtquick-controls, qml6-module-qtquick-layouts, qml6-module-qtquick-dialogs, qml6-module-qtquick-effects, qml6-module-org-kde-layershell, libglib2.0-bin, preload, ffmpeg, kdialog, alsa-utils
Description: Zenys OS – визия и настройки
 Тапет, лого, лента като в Windows 11, екран при стартиране и за вход,
 инсталатор, драйвери при първото включване и канал за актуализации.
CTRL
# версията на системата в пакета: Zenys Update Center я записва в os-release след
# актуализация, за да се обнови системата без преинсталиране от ISO
mkdir -p "$stage/usr/share/zenys"
cat > "$stage/usr/share/zenys/release" <<REL
# Zenys OS: версия, която носи този пакет zenys-desktop (прави се от tools/make-deb.sh)
ZENYS_VERSION="${ZENYS_VERSION}"
ZENYS_CODENAME="${ZENYS_CODENAME}"
ZENYS_PACKAGE_VERSION="${ver}"
REL
# всичко под /etc е конфигурация: промените на потребителя се пазят
( cd "$stage" && find etc -type f | sed 's#^#/#' ) > "$stage/DEBIAN/conffiles"
cat > "$stage/DEBIAN/postinst" <<'POST'
#!/bin/sh
set -e
if [ "$1" = configure ]; then
    /usr/share/zenys/apply.sh || true
fi
# plasma-desktop е обновен: само връщаме „Обнови работния плот“ в менюто
if [ "$1" = triggered ]; then
    /usr/lib/zenys/desktop-refresh-patch || true
fi
exit 0
POST
chmod 755 "$stage/DEBIAN/postinst"
echo "interest-noawait /usr/share/plasma/plasmoids/org.kde.desktopcontainment" > "$stage/DEBIAN/triggers"
find "$stage" -path "$stage/DEBIAN" -prune -o -type d -exec chmod 755 {} +
deb="$OUT/zenys-desktop_${ver}_all.deb"
dpkg-deb --root-owner-group -Zxz --build "$stage" "$deb" >/dev/null
echo "$deb"
