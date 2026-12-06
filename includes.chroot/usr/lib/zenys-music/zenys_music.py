#!/usr/bin/env python3
# Zenys Музика - музикалният плейър на Zenys OS.
# Ядрото е на Python (PySide6): библиотека, метаданни, опашка, визуализатор.
# Интерфейсът е в QML: /usr/share/zenys/music/Main.qml
import hashlib
import json
import math
import os
import random
import shutil
import subprocess
import sys
import threading
import time
from array import array
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

os.environ.setdefault("QT_QUICK_CONTROLS_STYLE", "Basic")

from PySide6.QtCore import (QObject, Property, QStandardPaths, Qt, QTimer, QUrl,
                            Signal, Slot)
from PySide6.QtGui import QGuiApplication, QIcon, QImage, QPainter, QPainterPath
from PySide6.QtMultimedia import (QAudioBufferOutput, QAudioFormat,
                                  QAudioOutput, QMediaPlayer)
from PySide6.QtQml import QQmlApplicationEngine

APP_ID = "zenys-music"
AUDIO_EXT = {".mp3", ".flac", ".ogg", ".oga", ".opus", ".m4a", ".aac", ".wav",
             ".wma", ".aiff", ".aif", ".ape", ".mka", ".webm"}
COVER_NAMES = ("cover", "folder", "front", "album", "albumart")
HERE = Path(__file__).resolve().parent
QML_DIRS = [Path("/usr/share/zenys/music"), HERE.parent.parent / "share/zenys/music", HERE]

CONFIG = Path(os.environ.get("XDG_CONFIG_HOME", Path.home() / ".config")) / APP_ID
CACHE = Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache")) / APP_ID
COVERS = CACHE / "covers"


def _load_json(path, default):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except Exception:
        return default


def _save_json(path, data):
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        tmp = path.with_suffix(".tmp")
        tmp.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
        tmp.replace(path)
    except Exception as e:  # пълен диск, права и т.н. - плейърът продължава
        print("zenys-music: не мога да запиша", path, e, file=sys.stderr)


def _tag(tags, *names):
    low = {k.lower(): v for k, v in (tags or {}).items()}
    for n in names:
        v = low.get(n)
        if v:
            return str(v).strip()
    return ""


def _folder_cover(d):
    try:
        imgs = [p for p in Path(d).iterdir()
                if p.suffix.lower() in (".jpg", ".jpeg", ".png", ".webp") and p.is_file()]
    except OSError:
        return ""
    for name in COVER_NAMES:
        for p in imgs:
            if p.stem.lower() == name:
                return str(p)
    return str(imgs[0]) if len(imgs) == 1 else ""


def rounded_thumb(src, dst, size=400, radius=0.085):
    """Квадратна обложка със заоблени ъгли (работи и без видеокарта)."""
    img = QImage(str(src))
    if img.isNull():
        return False
    s = min(img.width(), img.height())
    img = img.copy((img.width() - s) // 2, (img.height() - s) // 2, s, s).scaled(
        size, size, mode=Qt.SmoothTransformation)
    out = QImage(size, size, QImage.Format_ARGB32_Premultiplied)
    out.fill(0)
    p = QPainter(out)
    p.setRenderHint(QPainter.Antialiasing)
    path = QPainterPath()
    path.addRoundedRect(0, 0, size, size, size * radius, size * radius)
    p.setClipPath(path)
    p.drawImage(0, 0, img)
    p.end()
    Path(dst).parent.mkdir(parents=True, exist_ok=True)
    return out.save(str(dst), "PNG")


def probe(path):
    """Чете заглавие, изпълнител, албум, продължителност и обложка с ffprobe/ffmpeg."""
    p = Path(path)
    stem = p.stem
    title, artist = stem, ""
    if " - " in stem:  # "Изпълнител - Заглавие.mp3"
        artist, title = [s.strip() for s in stem.split(" - ", 1)]
    info = {"path": str(p), "title": title, "artist": artist, "album": "",
            "albumArtist": "", "track": 0, "duration": 0, "cover": ""}
    has_pic = False
    if shutil.which("ffprobe"):
        try:
            out = subprocess.run(
                ["ffprobe", "-v", "quiet", "-print_format", "json",
                 "-show_format", "-show_streams", str(p)],
                capture_output=True, timeout=15, check=False).stdout
            j = json.loads(out or b"{}")
            fmt = j.get("format", {})
            tags = dict(fmt.get("tags", {}))
            for s in j.get("streams", []):
                if s.get("codec_type") == "audio":
                    for k, v in (s.get("tags") or {}).items():
                        tags.setdefault(k, v)
                if s.get("codec_type") == "video" and (s.get("disposition") or {}).get("attached_pic"):
                    has_pic = True
            info["title"] = _tag(tags, "title") or info["title"]
            info["artist"] = _tag(tags, "artist", "album_artist") or info["artist"]
            info["album"] = _tag(tags, "album")
            info["albumArtist"] = _tag(tags, "album_artist", "albumartist")
            tr = _tag(tags, "track").split("/")[0]
            info["track"] = int(tr) if tr.isdigit() else 0
            info["duration"] = int(float(fmt.get("duration") or 0) * 1000)
        except Exception:
            pass
    if info["album"]:
        key = (info["albumArtist"] or info["artist"]) + "\x1f" + info["album"]
    else:  # без таг за албум: албумът е папката
        info["album"] = p.parent.name
        key = "dir\x1f" + str(p.parent)
    info["albumKey"] = key
    h = hashlib.sha1(key.encode()).hexdigest()
    raw = COVERS / (h + ".jpg")      # оригинал (за размития фон)
    thumb = COVERS / (h + ".png")    # заоблена миниатюра
    if not raw.exists() and has_pic and shutil.which("ffmpeg"):
        try:
            COVERS.mkdir(parents=True, exist_ok=True)
            subprocess.run(
                ["ffmpeg", "-v", "quiet", "-y", "-i", str(p), "-map", "0:v:0", "-frames:v", "1",
                 "-vf", "scale=600:600:force_original_aspect_ratio=increase,crop=600:600",
                 "-q:v", "3", str(raw)], timeout=20, check=False)
        except Exception:
            pass
    if not (raw.exists() and raw.stat().st_size > 0):
        fc = _folder_cover(p.parent)
        if fc and not raw.exists():
            try:
                COVERS.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(fc, raw)
            except OSError:
                pass
    if raw.exists() and raw.stat().st_size > 0:
        if not thumb.exists() or thumb.stat().st_mtime < raw.stat().st_mtime:
            rounded_thumb(raw, thumb)
        info["coverRaw"] = str(raw)
        info["cover"] = str(thumb) if thumb.exists() else str(raw)
    return info


class Library(QObject):
    tracksChanged = Signal()
    viewChanged = Signal()
    scanningChanged = Signal()
    foldersChanged = Signal()
    favoritesChanged = Signal()
    _scanned = Signal(list)

    def __init__(self):
        super().__init__()
        st = _load_json(CONFIG / "library.json", {})
        music = QStandardPaths.writableLocation(QStandardPaths.MusicLocation) or str(Path.home() / "Music")
        self._folders = st.get("folders") or [music]
        self._favs = set(st.get("favorites", []))
        self._tracks = []
        self._view = []
        self._filter = ""
        self._mode = "songs"
        self._album = ""
        self._scanning = False
        self._progress = 0
        self._scanned.connect(self._on_scanned)

    # --- свойства за QML ---
    def _get_view(self): return self._view
    view = Property("QVariantList", _get_view, notify=viewChanged)

    def _get_count(self): return len(self._tracks)
    count = Property(int, _get_count, notify=tracksChanged)

    def _get_albums(self):
        groups = {}
        for t in self._tracks:
            g = groups.setdefault(t["albumKey"], {"key": t["albumKey"], "album": t["album"],
                                                  "artist": t["albumArtist"] or t["artist"],
                                                  "cover": t["cover"], "count": 0})
            g["count"] += 1
            if g["artist"] and (t["albumArtist"] or t["artist"]) != g["artist"]:
                g["artist"] = "Различни изпълнители"
            if not g["cover"] and t["cover"]:
                g["cover"] = t["cover"]
        return sorted(groups.values(), key=lambda g: (g["artist"].lower(), g["album"].lower()))
    albums = Property("QVariantList", _get_albums, notify=tracksChanged)

    def _get_scanning(self): return self._scanning
    scanning = Property(bool, _get_scanning, notify=scanningChanged)

    def _get_progress(self): return self._progress
    progress = Property(int, _get_progress, notify=scanningChanged)

    def _get_folders(self): return self._folders
    folders = Property("QVariantList", _get_folders, notify=foldersChanged)

    def _get_mode(self): return self._mode
    mode = Property(str, _get_mode, notify=viewChanged)

    def _get_album_title(self):
        for a in self._get_albums():
            if a["key"] == self._album:
                return a["album"]
        return ""
    albumTitle = Property(str, _get_album_title, notify=viewChanged)

    def _get_fav_count(self): return len(self._favs)
    favCount = Property(int, _get_fav_count, notify=favoritesChanged)

    # --- действия ---
    def _save(self):
        _save_json(CONFIG / "library.json", {"folders": self._folders, "favorites": sorted(self._favs)})

    def _rebuild(self):
        q = self._filter.lower()
        items = self._tracks
        if self._mode == "favs":
            items = [t for t in items if t["path"] in self._favs]
        elif self._mode == "album":
            items = sorted([t for t in items if t["albumKey"] == self._album],
                           key=lambda t: (t["track"] or 999, t["title"].lower()))
        if q:
            items = [t for t in items if q in t["title"].lower() or q in t["artist"].lower()
                     or q in t["album"].lower()]
        self._view = [dict(t, fav=t["path"] in self._favs) for t in items]
        self.viewChanged.emit()

    @Slot(str)
    def setFilter(self, text):
        self._filter = text
        self._rebuild()

    @Slot(str)
    def setMode(self, mode):
        self._mode = mode
        self._rebuild()

    @Slot(str)
    def openAlbum(self, key):
        self._album = key
        self._mode = "album"
        self._rebuild()

    @Slot(str, result=bool)
    def isFav(self, path):
        return path in self._favs

    @Slot(str)
    def toggleFav(self, path):
        if not path:
            return
        self._favs.symmetric_difference_update({path})
        self._save()
        self.favoritesChanged.emit()
        self._rebuild()

    @Slot(str)
    def addFolder(self, url):
        path = QUrl(url).toLocalFile() if "://" in url else url
        if path and os.path.isdir(path) and path not in self._folders:
            self._folders.append(path)
            self._save()
            self.foldersChanged.emit()
            self.rescan()

    @Slot(str)
    def removeFolder(self, path):
        if path in self._folders:
            self._folders.remove(path)
            self._save()
            self.foldersChanged.emit()
            self.rescan()

    @Slot()
    def rescan(self):
        if self._scanning:
            return
        self._scanning = True
        self._progress = 0
        self.scanningChanged.emit()
        threading.Thread(target=self._scan_thread, args=(list(self._folders),), daemon=True).start()

    def _scan_thread(self, folders):
        files = []
        for f in folders:
            for root, dirs, names in os.walk(f):
                dirs[:] = [d for d in dirs if not d.startswith(".")]
                for n in names:
                    if Path(n).suffix.lower() in AUDIO_EXT:
                        files.append(os.path.join(root, n))
        cache = _load_json(CACHE / "tracks.json", {})
        result, todo = [], []
        for f in files:
            try:
                st = os.stat(f)
            except OSError:
                continue
            sig = f"{st.st_mtime_ns}:{st.st_size}"
            c = cache.get(f)
            if c and c.get("sig") == sig and (not c.get("cover") or os.path.exists(c["cover"])):
                result.append(c)
            else:
                todo.append((f, sig))
        done = 0
        with ThreadPoolExecutor(max_workers=min(4, os.cpu_count() or 2)) as ex:
            for (f, sig), info in zip(todo, ex.map(lambda a: probe(a[0]), todo)):
                info["sig"] = sig
                result.append(info)
                done += 1
                if done % 20 == 0:
                    self._progress = int(done * 100 / max(1, len(todo)))
                    self.scanningChanged.emit()
        _save_json(CACHE / "tracks.json", {t["path"]: t for t in result})
        result.sort(key=lambda t: ((t["albumArtist"] or t["artist"]).lower(), t["album"].lower(),
                                   t["track"] or 999, t["title"].lower()))
        self._scanned.emit(result)

    def _on_scanned(self, tracks):
        self._tracks = tracks
        self._favs &= {t["path"] for t in tracks} | self._favs  # пазим любими и от извадени дискове
        self._scanning = False
        self.scanningChanged.emit()
        self.tracksChanged.emit()
        self._rebuild()

    def track_for(self, path):
        for t in self._tracks:
            if t["path"] == path:
                return t
        return None


class Player(QObject):
    stateChanged = Signal()
    trackChanged = Signal()
    positionChanged = Signal()
    levelsChanged = Signal()
    settingsChanged = Signal()
    message = Signal(str)

    BANDS = 32

    def __init__(self, lib):
        super().__init__()
        self.lib = lib
        st = _load_json(CONFIG / "player.json", {})
        self.mp = QMediaPlayer(self)
        self.ao = QAudioOutput(self)
        self.mp.setAudioOutput(self.ao)
        self.ao.setVolume(float(st.get("volume", 0.7)))
        self._shuffle = bool(st.get("shuffle", False))
        self._repeat = int(st.get("repeat", 0))  # 0 - не, 1 - всички, 2 - една
        self._queue, self._order, self._pos = [], [], -1
        self._track = {}
        self._levels = [0.0] * self.BANDS
        self._last_fft = 0.0
        self._init_analyzer()
        self.mp.playbackStateChanged.connect(lambda *_: self.stateChanged.emit())
        self.mp.positionChanged.connect(lambda *_: self.positionChanged.emit())
        self.mp.durationChanged.connect(lambda *_: self.positionChanged.emit())
        self.mp.mediaStatusChanged.connect(self._status)
        self.mp.errorOccurred.connect(self._error)
        self._decay = QTimer(self, interval=40)
        self._decay.timeout.connect(self._fade)
        self._decay.start()

    # --- визуализатор: честотни ленти от звука, който реално свири ---
    def _init_analyzer(self):
        try:
            import numpy  # по-бързо, ако го има
            self._np = numpy
        except Exception:
            self._np = None
        fmt = QAudioFormat()
        fmt.setSampleRate(22050)
        fmt.setChannelCount(1)
        fmt.setSampleFormat(QAudioFormat.SampleFormat.Float)
        try:
            self.bo = QAudioBufferOutput(fmt, self)
            self.mp.setAudioBufferOutput(self.bo)
            self.bo.audioBufferReceived.connect(self._buffer)
        except Exception as e:
            print("zenys-music: без визуализатор:", e, file=sys.stderr)
        self._N = 512
        self._coef = []

    def _goertzel_setup(self, sr):
        lo, hi = 50.0, min(9000.0, sr / 2.2)
        self._coef = [2 * math.cos(2 * math.pi * (lo * (hi / lo) ** (i / (self.BANDS - 1))) / sr)
                      for i in range(self.BANDS)]
        self._sr = sr

    def _buffer(self, buf):
        now = time.monotonic()
        if now - self._last_fft < 0.033:
            return
        self._last_fft = now
        fmt = buf.format()
        ch = max(1, fmt.channelCount())
        sr = fmt.sampleRate() or 22050
        cd = buf.constData() if buf.isValid() else None
        if not cd:
            return
        raw = bytes(cd)
        sf = fmt.sampleFormat()
        if sf == QAudioFormat.SampleFormat.Float:
            data = array("f", raw[: len(raw) // 4 * 4])
        elif sf == QAudioFormat.SampleFormat.Int16:
            a = array("h", raw[: len(raw) // 2 * 2])
            data = [x / 32768.0 for x in a]
        elif sf == QAudioFormat.SampleFormat.Int32:
            a = array("i", raw[: len(raw) // 4 * 4])
            data = [x / 2147483648.0 for x in a]
        else:
            return
        data = data[::ch][-self._N:]
        n = len(data)
        if n < 64:
            return
        if self._np is not None:
            np = self._np
            x = np.asarray(data, dtype=np.float32) * np.hanning(n).astype(np.float32)
            spec = np.abs(np.fft.rfft(x)) / n * 4
            freqs = np.fft.rfftfreq(n, 1.0 / sr)
            lo, hi = 50.0, min(9000.0, sr / 2.2)
            edges = lo * (hi / lo) ** (np.arange(self.BANDS + 1) / self.BANDS)
            mags = [float(spec[(freqs >= edges[i]) & (freqs < edges[i + 1])].max(initial=0.0))
                    for i in range(self.BANDS)]
        else:
            if not self._coef or sr != getattr(self, "_sr", 0):
                self._goertzel_setup(sr)
            step = 2 if n > 256 else 1  # по-малко изчисления на слаби компютри
            d = data[::step]
            m = len(d)
            mags = []
            for c in self._coef:
                s1 = s2 = 0.0
                for v in d:
                    s0 = v + c * s1 - s2
                    s2 = s1
                    s1 = s0
                p = s1 * s1 + s2 * s2 - c * s1 * s2
                mags.append(math.sqrt(max(p, 0.0)) / m * 4)
        lv = self._levels
        for i, mg in enumerate(mags):
            db = 20 * math.log10(mg + 1e-6)
            v = min(1.0, max(0.0, (db + 50) / 46)) * (0.8 + 0.4 * i / self.BANDS)
            lv[i] = max(min(v, 1.0), lv[i] * 0.82)
        self.levelsChanged.emit()

    def _fade(self):
        if self.mp.playbackState() == QMediaPlayer.PlayingState and time.monotonic() - self._last_fft < 0.2:
            return
        if any(v > 0.01 for v in self._levels):
            self._levels = [v * 0.8 for v in self._levels]
            self.levelsChanged.emit()

    # --- свойства ---
    def _get_levels(self): return self._levels
    levels = Property("QVariantList", _get_levels, notify=levelsChanged)

    def _get_bass(self): return sum(self._levels[:5]) / 5
    bass = Property(float, _get_bass, notify=levelsChanged)

    def _get_playing(self): return self.mp.playbackState() == QMediaPlayer.PlayingState
    playing = Property(bool, _get_playing, notify=stateChanged)

    def _get_track(self): return self._track
    track = Property("QVariantMap", _get_track, notify=trackChanged)

    def _get_path(self): return self._track.get("path", "")
    path = Property(str, _get_path, notify=trackChanged)

    def _get_position(self): return self.mp.position()
    position = Property(int, _get_position, notify=positionChanged)

    def _get_duration(self): return self.mp.duration() or self._track.get("duration", 0)
    duration = Property(int, _get_duration, notify=positionChanged)

    def _get_volume(self): return self.ao.volume()
    def _set_volume(self, v):
        self.ao.setVolume(max(0.0, min(1.0, v)))
        self.settingsChanged.emit()
        self._save()
    volume = Property(float, _get_volume, _set_volume, notify=settingsChanged)

    def _get_shuffle(self): return self._shuffle
    shuffle = Property(bool, _get_shuffle, notify=settingsChanged)

    def _get_repeat(self): return self._repeat
    repeat = Property(int, _get_repeat, notify=settingsChanged)

    def _get_has(self): return bool(self._track)
    hasTrack = Property(bool, _get_has, notify=trackChanged)

    def _save(self):
        _save_json(CONFIG / "player.json", {"volume": round(self.ao.volume(), 3),
                                            "shuffle": self._shuffle, "repeat": self._repeat})

    # --- опашка ---
    def _make_order(self, first=None):
        idx = list(range(len(self._queue)))
        if self._shuffle:
            random.shuffle(idx)
            if first is not None and first in idx:
                idx.remove(first)
                idx.insert(0, first)
        self._order = idx

    def _load(self, pos, autoplay=True):
        if not self._order or not (0 <= pos < len(self._order)):
            return
        self._pos = pos
        t = self._queue[self._order[pos]]
        self._track = dict(t)
        self.mp.setSource(QUrl.fromLocalFile(t["path"]))
        self.trackChanged.emit()
        self.positionChanged.emit()
        if autoplay:
            self.mp.play()

    @Slot("QVariantList", int)
    def playList(self, tracks, index):
        self._queue = [dict(t) for t in tracks]
        self._make_order(first=index)
        self._load(0 if self._shuffle else index)

    @Slot("QVariantList")
    def playShuffled(self, tracks):
        if not tracks:
            return
        self._shuffle = True
        self.settingsChanged.emit()
        self._save()
        self._queue = [dict(t) for t in tracks]
        self._make_order()
        self._load(0)

    def play_files(self, paths):
        tracks = [self.lib.track_for(p) or probe(p) for p in paths]
        if tracks:
            self.playList(tracks, 0)

    @Slot("QVariantList")
    def playUrls(self, urls):
        files = [QUrl(u).toLocalFile() if "://" in str(u) else str(u) for u in urls]
        files = [f for f in files if os.path.isfile(f) and Path(f).suffix.lower() in AUDIO_EXT]
        if files:
            self.play_files(files)

    @Slot()
    def toggle(self):
        if not self._track:
            v = self.lib.view
            if v:
                self.playList(v, 0)
            return
        self.mp.pause() if self._get_playing() else self.mp.play()

    @Slot()
    def next(self):
        if not self._order:
            return
        if self._pos + 1 < len(self._order):
            self._load(self._pos + 1)
        elif self._repeat == 1:
            if self._shuffle:
                self._make_order()
            self._load(0)
        else:
            self.mp.stop()
            self.mp.setPosition(0)

    @Slot()
    def previous(self):
        if self.mp.position() > 3000 or self._pos <= 0:
            self.mp.setPosition(0)
            return
        self._load(self._pos - 1)

    @Slot(int)
    def seek(self, ms):
        self.mp.setPosition(int(ms))

    @Slot()
    def toggleShuffle(self):
        self._shuffle = not self._shuffle
        cur = self._order[self._pos] if self._order and self._pos >= 0 else None
        self._make_order(first=cur)
        if cur is not None:
            self._pos = self._order.index(cur)
        self.settingsChanged.emit()
        self._save()

    @Slot()
    def cycleRepeat(self):
        self._repeat = (self._repeat + 1) % 3
        self.settingsChanged.emit()
        self._save()

    def _status(self, status):
        if status == QMediaPlayer.EndOfMedia:
            if self._repeat == 2:
                self.mp.setPosition(0)
                self.mp.play()
            else:
                self.next()

    def _error(self, err, text):
        name = self._track.get("title", "")
        self.message.emit(f"Не мога да пусна „{name}“. Пропускам я.")
        QTimer.singleShot(800, self.next)


def main():
    app = QGuiApplication(sys.argv)
    app.setApplicationName("Zenys Музика")
    app.setOrganizationName("Zenys")
    app.setDesktopFileName(APP_ID)
    app.setWindowIcon(QIcon.fromTheme(APP_ID, QIcon("/usr/share/icons/hicolor/256x256/apps/zenys-music.png")))
    lib = Library()
    player = Player(lib)
    engine = QQmlApplicationEngine()
    engine.rootContext().setContextProperty("lib", lib)
    engine.rootContext().setContextProperty("player", player)
    qml = next((d / "Main.qml" for d in QML_DIRS if (d / "Main.qml").exists()), None)
    if qml is None:
        print("zenys-music: липсва Main.qml", file=sys.stderr)
        return 1
    engine.load(QUrl.fromLocalFile(str(qml)))
    if not engine.rootObjects():
        return 1
    lib.rescan()
    files = [a for a in sys.argv[1:] if not a.startswith("-")]
    files = [QUrl(a).toLocalFile() if a.startswith("file:") else a for a in files]
    files = [f for f in files if os.path.isfile(f)]
    if files:
        QTimer.singleShot(300, lambda: player.play_files(files))
    shot = os.environ.get("ZENYS_MUSIC_SCREENSHOT")  # за снимки на екрана при разработка
    if shot:
        def grab():
            from PySide6.QtQuick import QQuickWindow  # noqa: F401 - за да е QQuickWindow
            win = engine.rootObjects()[0]
            setup = os.environ.get("ZENYS_MUSIC_SCREENSHOT_JS")
            if setup:
                for line in setup.split(";;"):
                    win.setProperty(*line.split("=", 1)) if "=" in line else None
            QTimer.singleShot(1500, lambda: (win.grabWindow().save(shot), app.quit()))
        QTimer.singleShot(int(os.environ.get("ZENYS_MUSIC_SCREENSHOT_DELAY", "4000")), grab)
    ret = app.exec()
    del engine  # първо интерфейсът, после ядрото - без грешки при затваряне
    return ret


if __name__ == "__main__":
    sys.exit(main())
