#!/bin/bash
# Zenys OS - проверка на стартирането (само чете, нищо не променя).
# Пусни я на инсталираната система, след като си влязъл в работния плот:
#   curl -fsSL nakataz6.github.io/zenys-os/boot-check.sh | sudo bash
# Пълният отчет се записва в ~/zenys-boot-report.txt
U="${SUDO_USER:-$USER}"
H="$(getent passwd "$U" | cut -d: -f6)"
OUT="$H/zenys-boot-report.txt"
J() { journalctl -b -o short-monotonic --no-pager "$@" 2>/dev/null; }
# време (секунди от включването) на първия ред, който съвпада
T() { J "${@:2}" | grep -m1 -E "$1" | sed -E 's/^\[ *([0-9]+)\.[0-9]+\].*/\1/'; }
U_T() { local v; v=$(systemctl show "$1" -p ActiveEnterTimestampMonotonic --value 2>/dev/null); [ -n "$v" ] && [ "$v" != 0 ] && echo $((v/1000000)); }

{
echo "=== Zenys OS: проверка на стартирането ($(date '+%F %T')) ==="
echo "Версия: $(. /etc/os-release; echo "$PRETTY_NAME")"
echo "zenys-desktop: $(dpkg-query -W -f='${Version}' zenys-desktop 2>/dev/null || echo 'няма')"
echo "Ядро: $(uname -r)"
echo "Команден ред: $(cat /proc/cmdline)"
echo
echo "--- Видеокарти (DRM)"
for c in /sys/class/drm/card[0-9]; do
    [ -e "$c" ] || continue
    echo "$(basename "$c"): $(basename "$(readlink -f "$c/device/driver")" 2>/dev/null)"
done
echo "simpledrm: $(T 'simpledrm|\[drm\] Initialized simpledrm' -k)s  amdgpu/i915/nouveau/nvidia: $(T '\[drm\] Initialized (amdgpu|i915|nouveau|nvidia|radeon|xe)' -k)s"
echo "framebuffer смяна: $(T 'fb0: switching to|fbcon: .* frame buffer device' -k)s"
echo
echo "--- Plymouth"
echo "тема: $(readlink -f /usr/share/plymouth/themes/default.plymouth)"
echo "plymouthd.conf:"; sed 's/^/   /' /etc/plymouth/plymouthd.conf 2>/dev/null
echo "работи ли сега: $(plymouth --ping 2>/dev/null && echo 'ДА (не би трябвало)' || echo 'не')"
echo "plymouth-quit: $(U_T plymouth-quit.service)s  plymouth-quit-wait: $(U_T plymouth-quit-wait.service)s"
echo "plymouth стартирания в това зареждане: $(J -u plymouth-start.service -u plymouth-switch-root.service | grep -c 'Started\|Starting')"
echo
echo "--- SDDM"
echo "sddm стартира: $(U_T sddm.service)s  graphical.target: $(U_T graphical.target)s"
echo "sddm стартирания: $(J -u sddm.service | grep -c 'Started sddm\|Started .*Display Manager')"
grep -h -v '^#' /etc/sddm.conf /etc/sddm.conf.d/*.conf 2>/dev/null | grep . | sed 's/^/   /'
echo
echo "--- Сесия на $U"
loginctl list-sessions --no-legend 2>/dev/null | while read -r s _ u _; do
    [ "$u" = "$U" ] && echo "сесия $s: тип=$(loginctl show-session "$s" -p Type --value) desktop=$(loginctl show-session "$s" -p Desktop --value)"
done
echo "KSplash тема: $(sudo -u "$U" kreadconfig6 --file ksplashrc --group KSplash --key Theme 2>/dev/null)"
for d in "$H/.local/share" /usr/share; do
    q="$d/plasma/look-and-feel/$(sudo -u "$U" kreadconfig6 --file ksplashrc --group KSplash --key Theme 2>/dev/null)/contents/splash/Splash.qml"
    [ -f "$q" ] && { echo "Splash.qml: $q ($(grep -c 'Image' "$q") Image, zeni: $(grep -ci zeni "$q"))"; break; }
done
P() { J | grep -oE "$1\[[0-9]+\]" | sort -u | wc -l; }
echo "стартирания: kwin_wayland=$(P kwin_wayland) (норма 2: вход + сесия), plasmashell=$(P plasmashell), ksplashqml=$(P ksplashqml)"
echo "сривове (coredump) днес:"; coredumpctl list --since today --no-legend 2>/dev/null | sed 's/^/   /' | tail -10
echo
echo "--- Хронология (секунди от включването)"
J | grep -E 'Initialized (simpledrm|amdgpu|i915|nouveau|radeon|xe)|plymouth|Started sddm|Display Manager|New session|kwin_wayland|ksplash|plasmashell.*(start|crash)|startplasma|Reached target (Graphical|Multi-User)' \
  | grep -v 'audit' | cut -c1-160 | head -60
echo
echo "--- Грешки на графичната сесия"
J -p err | grep -Ei 'kwin|plasma|sddm|drm|amdgpu|plymouth' | cut -c1-160 | tail -25
echo
systemd-analyze 2>/dev/null
} > "$OUT" 2>&1
chown "$U": "$OUT" 2>/dev/null

# Кратко резюме на екрана
echo
echo "=== Резюме (снимай този екран) ==="
grep -E '^(zenys-desktop|card[0-9]|simpledrm|framebuffer|тема|работи ли|plymouth|sddm |sddm стартирания|сесия|KSplash|Splash.qml|стартирания:|Startup finished)' "$OUT"
echo
echo "Пълният отчет е в: $OUT"
