# Zenys OS

Чиста и красива операционна система за всеки ден, изградена върху **Ubuntu 26.04 LTS** и **KDE Plasma 6**.
Версия **2.0 „Изгрев“**.

## Какво има вътре

- **Визия Zenys:** тъмно нощно синьо, лого Z в кръг „Изгрев“ (синьо към оранжево), тапет „Злато“ (тъмносини вълни със златни линии; „Изгрев“ остава като втори тапет), лента отдолу: старт меню Z и програмите в центъра, час и системни икони вдясно.
- **Собствени екрани:** меню при стартиране (GRUB), екран при зареждане (Plymouth), вход (SDDM) и инсталатор (Calamares).
- **Програми:** Firefox (официалният, не snap), LibreOffice, Dolphin, Konsole, Kate, Okular, Gwenview, Elisa, VLC и Haruna.
- **Магазин:** Discover + Flathub (Flatpak). Snap няма.
- **Драйвери:** NVIDIA 620 (open), подписан за Secure Boot – слага се сам при първото включване с интернет (`zenys-drivers` с ubuntu-drivers – само ако компютърът има такава карта), за да е ISO-то под 2 GB; фърмуер за Wi-Fi и Bluetooth.
- **Език:** български по подразбиране, клавиатура US + BG (фонетична), превключване с Alt+Shift, часова зона Europe/Sofia.

## Изтегляне на готово ISO

GitHub сглобява ISO-то автоматично (около 1 час):

1. Отвори раздела **Actions** в хранилището.
2. Избери последното успешно (зелено ✅) „Сглобяване на Zenys OS ISO“.
3. Най-долу, в **Artifacts**, изтегли `zenys-os-iso` и разархивирай ZIP файла.

Ново сглобяване се пуска ръчно от **Actions → Сглобяване на Zenys OS ISO → Run workflow**.

## Сглобяване на ISO на собствен компютър

Нужна е машина с Ubuntu 24.04+ или Debian 12+, около 25 GB свободно място и интернет.

```bash
sudo apt install debootstrap xorriso squashfs-tools mtools dosfstools grub-pc-bin grub-efi-amd64-bin grub-common python3-pil
sudo ./build.sh
```

Резултатът е в `out/zenys-os-2.0-amd64.iso`.

Етапите могат да се пускат и поотделно: `bootstrap`, `chroot`, `iso`, `clean`.

## Структура

| Път | Какво е |
|---|---|
| `build.sh` | Сглобява ISO-то |
| `config/zenys.conf` | Версия, име, основа на Ubuntu |
| `config/packages.list` | Списък с пакетите в системата |
| `config/chroot-setup.sh` | Настройки вътре в системата |
| `includes.chroot/` | Файлове, които се копират директно в системата (теми, лого, тапети, настройки) |
| `iso/grub/grub.cfg` | Меню на инсталационната флашка |
| `tools/make-artwork.py` | Генерира тапетите, логото и екрана при стартиране |

## Запис на флашка

Използвай [Ventoy](https://www.ventoy.net), balenaEtcher или Rufus (в режим DD), или в Linux:

```bash
sudo dd if=out/zenys-os-2.0-amd64.iso of=/dev/sdX bs=4M status=progress oflag=sync
```

## Права и марки

Zenys OS е независим проект и **не е свързан** с Canonical, KDE, Mozilla или NVIDIA, нито е одобрен от тях.

- Изградена е от свободен софтуер с отворен код от хранилищата на **Ubuntu**. Изходният код на всеки пакет е публично достъпен там (`apt source <пакет>`) и се разпространява под собствения си лиценз (GPL, LGPL, MPL и др.).
- Ubuntu® е търговска марка на Canonical Ltd. Логото и името на Ubuntu не се ползват в брандинга на Zenys OS; „на базата на Ubuntu“ само описва произхода.
- Firefox® е търговска марка на Mozilla Foundation. Включен е непроменен, официалният пакет от хранилището на Mozilla.
- Драйверът на NVIDIA не е в ISO-то: инсталира се непроменен от хранилищата на Ubuntu при първото включване.
- Логото, тапетите и темите на Zenys OS са създадени за проекта.

## Актуализации на Zenys

Всички файлове на Zenys (`includes.chroot/`) се събират в пакета **zenys-desktop**
(`tools/make-deb.sh`). Той е и в ISO-то, и в канала за актуализации:

- при всеки push в `main` workflow-ът `pages.yml` сглобява пакета и го публикува заедно
  със сайта на https://nakataz6.github.io/zenys-os/apt/ (Settings → Pages → Source: **GitHub Actions**);
- инсталираните системи го получават като обикновена актуализация в Discover;
- след инсталиране `/usr/share/zenys/apply.sh` прилага настройките (лого при стартиране,
  цветове, без надписи на Ubuntu).

Хранилището засега е без подпис и се ползва само през HTTPS (`Trusted: yes`). Ако в
Settings → Secrets → Actions се добави GPG ключ `ZENYS_APT_KEY`, workflow-ът започва
да подписва `Release`; тогава системите се преминават на `Signed-By` с актуализация.

Подредбата на лентата (Windows 11 стил) важи за нови потребители. Тапетът, логото и
останалите файлове се обновяват при всички.
