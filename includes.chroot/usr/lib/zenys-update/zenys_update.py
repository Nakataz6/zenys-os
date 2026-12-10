#!/usr/bin/env python3
# Zenys Update Center (тестова версия) - проверява за нова версия на Zenys OS
# и я инсталира без преинсталиране от ISO.
#
# Откъде знае за нова версия:
#   * каналът за актуализации https://nakataz6.github.io/zenys-os/apt/ (пакетът
#     zenys-desktop - същият, който Discover обновява);
#   * GitHub Releases на Nakataz6/zenys-os (име на изданието и бележки).
# Промените в системата прави /usr/lib/zenys-update/zenys-update-helper през
# pkexec, винаги след резервно копие. Прозорецът сам не пипа системни файлове.
import json
import os
import re
import subprocess
import sys
import threading
import urllib.request
from pathlib import Path

os.environ.setdefault("QT_QUICK_CONTROLS_STYLE", "Basic")

from PySide6.QtCore import QObject, QProcess, Property, QUrl, Signal, Slot
from PySide6.QtGui import QGuiApplication, QIcon
from PySide6.QtQml import QQmlApplicationEngine

APP_ID = "zenys-update"
REPO = "Nakataz6/zenys-os"
CHANNEL = os.environ.get("ZENYS_UPDATE_CHANNEL", "https://nakataz6.github.io/zenys-os/apt/Packages")
RELEASES_API = f"https://api.github.com/repos/{REPO}/releases/latest"
RELEASES_PAGE = f"https://github.com/{REPO}/releases"
HERE = Path(__file__).resolve().parent
HELPER = Path(os.environ.get("ZENYS_UPDATE_HELPER", "/usr/lib/zenys-update/zenys-update-helper"))
QML_DIRS = [Path("/usr/share/zenys/update"), HERE.parent.parent / "share/zenys/update", HERE]
OS_RELEASE = Path(os.environ.get("ZENYS_OS_RELEASE", "/etc/os-release"))
UA = "zenys-update-center"


def fetch(url, timeout=15):
    req = urllib.request.Request(url, headers={"User-Agent": UA,
                                               "Accept": "application/vnd.github+json"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read().decode("utf-8", "replace")


def read_os_release():
    data = {}
    try:
        for line in OS_RELEASE.read_text().splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                data[k] = v.strip().strip('"')
    except OSError:
        pass
    return data


def installed_version(pkg):
    r = subprocess.run(["dpkg-query", "-W", "-f=${Version}", pkg], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ""


def newer(a, b):
    """True, ако версия a е по-нова от b (по правилата на dpkg)."""
    if not a:
        return False
    if not b:
        return True
    return subprocess.run(["dpkg", "--compare-versions", a, "gt", b]).returncode == 0


def os_part(pkg_ver):
    """2.0.3.202612101702 -> 2.0.3 (версията на системата е без датата)."""
    m = re.match(r"^(\d+(?:\.\d+){1,2})(?:\.\d{8,})?$", pkg_ver or "")
    return m.group(1) if m else pkg_ver


def channel_latest():
    best = ""
    pkg = None
    for block in fetch(CHANNEL).split("\n\n"):
        fields = dict(l.split(": ", 1) for l in block.splitlines() if ": " in l)
        if fields.get("Package") == "zenys-desktop" and newer(fields.get("Version", ""), best):
            best, pkg = fields["Version"], fields
    return best, (int(pkg.get("Size", 0)) if pkg else 0)


def is_live():
    try:
        return "boot=casper" in Path("/proc/cmdline").read_text()
    except OSError:
        return False


def read_history():
    """Последните актуализации (пише ги помощникът), най-новата отгоре."""
    try:
        hist = json.loads(Path("/var/lib/zenys/update-history.json").read_text())
    except (OSError, ValueError):
        return []
    out = []
    for h in reversed(hist[-5:]):
        ident = Path(h.get("backup", "")).name
        if re.match(r"^\d{8}-\d{6}$", ident):
            out.append({"id": ident, "date": h.get("date", "")[:16].replace("T", " "),
                        "from": h.get("from", ""), "to": h.get("to", "")})
    return out


def ubuntu_upgradable():
    """Колко пакета от Ubuntu чакат обновяване (по последната проверка на apt)."""
    r = subprocess.run(["apt", "list", "--upgradable"], capture_output=True, text=True,
                       env=dict(os.environ, LC_ALL="C"))
    return sum(1 for l in r.stdout.splitlines() if "/" in l and "zenys-desktop" not in l)


class Updater(QObject):
    changed = Signal()
    _checked = Signal(dict)

    def __init__(self):
        super().__init__()
        osr = read_os_release()
        self._state = "idle"     # idle checking uptodate available working done error
        self._product = osr.get("NAME", "Zenys OS")
        self._edition = osr.get("VARIANT", "")
        self._current = osr.get("VERSION_ID", "?")
        self._codename = osr.get("VERSION", "").partition("(")[2].rstrip(")")
        self._cur_pkg = installed_version("zenys-desktop")
        self._new = ""
        self._new_pkg = ""
        self._size = 0
        self._rel_name = ""
        self._notes = ""
        self._rel_date = ""
        self._gh_version = ""
        self._ubuntu = 0
        self._percent = 0.0
        self._phase = ""
        self._status = ""
        self._message = ""
        self._changes = []
        self._backup = ""
        self._reboot = False
        self._with_system = True
        self._test = False
        self._live = is_live()
        self._proc = None
        self._buf = b""
        self._checked.connect(self._on_checked)

    def _set(self, **kw):
        for k, v in kw.items():
            setattr(self, "_" + k, v)
        self.changed.emit()

    # ---------- свойства за QML
    def _p(name, typ=str, sig=changed):
        return Property(typ, lambda s: getattr(s, "_" + name), notify=sig)
    state = _p("state")
    product = _p("product")
    edition = _p("edition")
    currentVersion = _p("current")
    codename = _p("codename")
    currentPkg = _p("cur_pkg")
    newVersion = _p("new")
    newPkg = _p("new_pkg")
    sizeBytes = _p("size", int)
    releaseName = _p("rel_name")
    notes = _p("notes")
    releaseDate = _p("rel_date")
    githubVersion = _p("gh_version")
    ubuntuUpdates = _p("ubuntu", int)
    percent = _p("percent", float)
    phase = _p("phase")
    status = _p("status")
    message = _p("message")
    changes = _p("changes", list)
    backup = _p("backup")
    rebootNeeded = _p("reboot", bool)
    live = _p("live", bool)
    history = Property(list, lambda s: read_history(), notify=changed)
    del _p
    releasesPage = Property(str, lambda s: RELEASES_PAGE, constant=True)

    def _get_ws(self):
        return self._with_system

    def _set_ws(self, v):
        self._set(with_system=bool(v))
    withSystem = Property(bool, _get_ws, _set_ws, notify=changed)

    def _get_test(self):
        return self._test

    def _set_test(self, v):
        self._set(test=bool(v))
    testMode = Property(bool, _get_test, _set_test, notify=changed)

    # ---------- проверка
    @Slot()
    def check(self):
        if self._state in ("checking", "working"):
            return
        self._set(state="checking", status="Свързване с GitHub…", message="")

        def work():
            res = {"ubuntu": 0}
            try:
                res["pkg"], res["size"] = channel_latest()
            except Exception as e:
                res["error"] = f"Каналът за актуализации не отговаря ({e.__class__.__name__})."
            try:
                rel = json.loads(fetch(RELEASES_API))
                res["gh"] = rel.get("tag_name", "").lstrip("vV")
                res["name"] = rel.get("name") or rel.get("tag_name", "")
                res["notes"] = (rel.get("body") or "").strip()
                res["date"] = (rel.get("published_at") or "")[:10]
            except Exception:
                pass             # без бележки: каналът е достатъчен
            try:
                res["ubuntu"] = ubuntu_upgradable()
            except Exception:
                pass
            self._checked.emit(res)
        threading.Thread(target=work, daemon=True).start()

    def _on_checked(self, res):
        self._cur_pkg = installed_version("zenys-desktop")
        if "error" in res and not res.get("pkg"):
            self._set(state="error", message=res["error"] + " Провери интернета и опитай пак.")
            return
        pkg = res.get("pkg", "")
        gh = res.get("gh", "")
        new_os = os_part(pkg)
        avail = newer(pkg, self._cur_pkg)
        # бележките от GitHub Releases са за изданието с този номер: към друга
        # версия от канала не ги показваме, за да не объркват
        name, notes, date = res.get("name", ""), res.get("notes", ""), res.get("date", "")
        if gh and gh != new_os:
            name, date = "", ""
            notes = (f"Версия {gh} вече е в GitHub, но още не е в канала за актуализации. "
                     "Ще я видиш тук, щом бъде публикувана.") if newer(gh, new_os) else ""
        self._set(new=new_os, new_pkg=pkg, size=res.get("size", 0), gh_version=gh,
                  rel_name=name, notes=notes, rel_date=date,
                  ubuntu=res.get("ubuntu", 0),
                  state="available" if avail or res.get("ubuntu", 0) else "uptodate",
                  status="")

    # ---------- инсталиране (през pkexec)
    @Slot()
    def install(self):
        if self._state == "working" or self._live:
            return
        args = [str(HELPER), "apply"]
        if self._with_system:
            args.append("--system")
        if self._test:
            args.append("--test")
        self._run(args, "Чакам паролата на администратора…")

    @Slot(str)
    def restore(self, ident):
        if self._state == "working" or not re.match(r"^\d{8}-\d{6}$", ident):
            return
        self._run([str(HELPER), "restore", ident], "Чакам паролата на администратора…")

    def _run(self, args, status):
        self._set(state="working", percent=0.0, phase="auth", status=status, message="",
                  changes=[], backup="", reboot=False)
        self._buf = b""
        self._result = None
        p = QProcess(self)
        p.setProgram(os.environ.get("ZENYS_UPDATE_PKEXEC", "pkexec"))
        p.setArguments(args)
        p.readyReadStandardOutput.connect(self._read)
        p.finished.connect(self._finished)
        self._proc = p
        p.start()

    def _read(self):
        self._buf += bytes(self._proc.readAllStandardOutput())
        *lines, self._buf = self._buf.split(b"\n")
        for raw in lines:
            try:
                ev = json.loads(raw.decode("utf-8", "replace"))
            except ValueError:
                continue
            if ev.get("done"):
                self._result = ev
            else:
                self._set(percent=float(ev.get("percent", self._percent)),
                          phase=ev.get("phase", ""), status=ev.get("text", ""))

    def _finished(self, code, _status):
        self._read()
        res = self._result
        if res is None:
            # 126/127: паролата е отказана или прозорецът е затворен
            msg = ("Не е дадено разрешение. Нищо не е променено."
                   if code in (126, 127) else "Актуализацията спря неочаквано. Нищо не е довършено.")
            self._set(state="error", message=msg, percent=0.0)
            return
        self._cur_pkg = installed_version("zenys-desktop")
        osr = read_os_release()
        self._set(state="done" if res.get("ok") else "error",
                  percent=100.0 if res.get("ok") else self._percent,
                  message=res.get("msg", ""), changes=res.get("changes", []),
                  backup=res.get("backup", ""), reboot=bool(res.get("reboot")),
                  current=osr.get("VERSION_ID", self._current), status="")

    @Slot()
    def reboot(self):
        subprocess.Popen(["qdbus6", "org.kde.LogoutPrompt", "/LogoutPrompt", "promptReboot"])

    @Slot(str)
    def openUrl(self, url):
        subprocess.Popen(["xdg-open", url])


def main():
    app = QGuiApplication(sys.argv)
    app.setApplicationName(APP_ID)
    app.setApplicationDisplayName("Zenys Update Center")
    app.setDesktopFileName(APP_ID)
    app.setWindowIcon(QIcon.fromTheme("zenys-logo"))
    upd = Updater()
    engine = QQmlApplicationEngine()
    engine.rootContext().setContextProperty("upd", upd)
    logo = next((p for p in (Path("/usr/share/pixmaps/zenys-logo.png"),
                             HERE.parent.parent / "share/pixmaps/zenys-logo.png") if p.exists()), None)
    engine.rootContext().setContextProperty("logoUrl", QUrl.fromLocalFile(str(logo)) if logo else "")
    qml = next(d / "Main.qml" for d in QML_DIRS if (d / "Main.qml").exists())
    engine.load(QUrl.fromLocalFile(str(qml)))
    if not engine.rootObjects():
        sys.exit(1)
    upd.check()
    sys.exit(app.exec())


if __name__ == "__main__":
    main()
