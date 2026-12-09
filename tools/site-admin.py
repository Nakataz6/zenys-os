#!/usr/bin/env python3
"""Zenys OS Control Center - обработва заявките от страницата за управление.

Пуска се от .github/workflows/site-admin.yml, когато се отвори issue, чието заглавие
започва с „[zenys-admin]“. Ключът за GitHub (GITHUB_TOKEN) е само в GitHub Actions:
страницата за управление няма достъп до него.

Какво прави:
  1. взема заявката от текста на issue-то (блок ```zenys ... ```);
  2. проверява дали авторът е администратор (.github/zenys-admins.json);
  3. проверява всяка стойност (позволени полета, дължини, линкове само към
     Releases на това хранилище, SHA-256, дати);
  4. записва docs/site.json (rev + 1) и добавя ред в docs/site-history.json;
  5. записва резултата в $RESULT (JSON) за коментара в issue-то.

Действия (op): update (промяна на полета), rollback (връщане към стара версия),
admins (списък с администратори – само собственикът на хранилището).

Само стандартната библиотека на Python. Локална проверка:
  python3 tools/site-admin.py selftest
"""
import base64
import copy
import datetime
import gzip
import json
import os
import re
import subprocess
import sys
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SITE = os.path.join(ROOT, "docs", "site.json")
HIST = os.path.join(ROOT, "docs", "site-history.json")
ADMINS = os.path.join(ROOT, ".github", "zenys-admins.json")
REPO = os.environ.get("GITHUB_REPOSITORY", "Nakataz6/zenys-os")

EDITIONS = ("home", "pro", "lite", "lyptto", "security")
EDITION_NAMES = {"home": "Zenys Home", "pro": "Zenys Pro", "lite": "Zenys Lite", "lyptto": "Zenys Lyptto",
                 "security": "Zenys Lyppo Security"}
STATUSES = {"available": "налична", "paused": "спряна",
            "development": "в разработка", "maintenance": "поддръжка"}
LEVELS = {"info": "информация", "success": "успех", "warning": "предупреждение",
          "danger": "важно"}
ZENI_MODES = {"auto": "автоматично", "on": "винаги", "off": "скрит"}
# Текстове на началната страница, които могат да се сменят (ключ: най-много знаци)
TEXT_KEYS = {
    "hero_tagline": 160, "hero_pill": 160,
    "features_title": 80, "features_sub": 300,
    "updates_title": 80, "updates_sub": 300,
    "download_title": 80, "download_sub": 300,
    "pro_desc": 300, "lite_desc": 300, "lyptto_desc": 300, "security_desc": 300,
}
TEXT_LABELS = {
    "hero_tagline": "Начало: ред под бутоните", "hero_pill": "Начало: лентата „Ново“",
    "features_title": "„Защо Zenys“: заглавие", "features_sub": "„Защо Zenys“: описание",
    "updates_title": "„Какво ново“: заглавие", "updates_sub": "„Какво ново“: описание",
    "download_title": "Изтегляне: заглавие", "download_sub": "Изтегляне: описание",
    "pro_desc": "Pro: описание", "lite_desc": "Lite: описание", "lyptto_desc": "Lyptto: описание",
    "security_desc": "Lyppo Security: описание",
}

ISO_RE = re.compile(r"^https://github\.com/" + re.escape(REPO)
                    + r"/releases/download/([A-Za-z0-9._-]{1,40})/([A-Za-z0-9._-]{1,120}\.iso)$")
LINK_RE = re.compile(r"^(#[A-Za-z0-9_-]{1,40}|https://github\.com/" + re.escape(REPO)
                     + r"(/[A-Za-z0-9._/#?=&-]{0,200})?|https://nakataz6\.github\.io/zenys-os/"
                     r"[A-Za-z0-9._/#?=&-]{0,200})$")
USER_RE = re.compile(r"^[A-Za-z0-9](?:[A-Za-z0-9-]{0,38})$")


class Reject(Exception):
    """Заявката е отказана: съобщението отива в коментара."""


def clean_text(v, limit, path):
    if not isinstance(v, str):
        raise Reject(f"{path}: трябва да е текст")
    v = re.sub(r"[\x00-\x08\x0b-\x1f\x7f‪-‮⁦-⁩]", "", v).strip()
    if len(v) > limit:
        raise Reject(f"{path}: текстът е над {limit} знака ({len(v)})")
    return v


def v_enum(options):
    def f(v, path):
        if v not in options:
            raise Reject(f"{path}: непозната стойност „{v}“")
        return v
    return f


def v_bool(v, path):
    if not isinstance(v, bool):
        raise Reject(f"{path}: трябва да е да/не")
    return v


def v_text(limit):
    return lambda v, path: clean_text(v, limit, path)


def v_version(v, path):
    v = clean_text(v, 20, path)
    if not re.fullmatch(r"\d{1,3}(\.\d{1,4}){0,3}", v):
        raise Reject(f"{path}: версията трябва да е като 2.0.2")
    return v


def v_iso_url(v, path):
    v = clean_text(v, 250, path)
    if v and not ISO_RE.match(v):
        raise Reject(f"{path}: линкът трябва да е към .iso файл в Releases на {REPO}")
    return v


def v_size(v, path):
    if not isinstance(v, int) or isinstance(v, bool) or not 0 <= v < 2 ** 34:
        raise Reject(f"{path}: размерът трябва да е цяло число в байтове")
    return v


def v_sha(v, path):
    v = clean_text(v, 64, path).lower()
    if v and not re.fullmatch(r"[0-9a-f]{64}", v):
        raise Reject(f"{path}: SHA-256 трябва да е 64 знака (0-9, a-f) или празно за автоматично")
    return v


def v_date(v, path):
    v = clean_text(v, 10, path)
    if v:
        try:
            datetime.date.fromisoformat(v)
        except ValueError:
            raise Reject(f"{path}: датата трябва да е във вида 2026-12-07")
    return v


def v_link(v, path):
    v = clean_text(v, 250, path)
    if v and not LINK_RE.match(v):
        raise Reject(f"{path}: линкът може да води само към сайта на Zenys или към {REPO} в GitHub")
    return v


FIELDS = {}
for _e in EDITIONS:
    FIELDS.update({
        f"editions.{_e}.status": v_enum(STATUSES),
        f"editions.{_e}.version": v_version,
        f"editions.{_e}.iso_url": v_iso_url,
        f"editions.{_e}.iso_size": v_size,
        f"editions.{_e}.sha256": v_sha,
        f"editions.{_e}.date": v_date,
        f"editions.{_e}.message": v_text(400),
        f"editions.{_e}.message_level": v_enum(LEVELS),
    })
FIELDS.update({
    "messages.global.enabled": v_bool,
    "messages.global.level": v_enum(LEVELS),
    "messages.global.text": v_text(400),
    "messages.release.enabled": v_bool,
    "messages.release.level": v_enum(LEVELS),
    "messages.release.text": v_text(300),
    "messages.release.link": v_link,
    "messages.release.link_text": v_text(40),
    "zeni.mode": v_enum(ZENI_MODES),
    "zeni.bubble": v_text(40),
})
for _k, _n in TEXT_KEYS.items():
    FIELDS[f"texts.{_k}"] = v_text(_n)

FIELD_LABELS = {"status": "статус", "version": "версия", "iso_url": "линк към ISO",
                "iso_size": "размер", "sha256": "SHA-256", "date": "дата",
                "message": "съобщение", "message_level": "вид на съобщението"}


def label(path):
    p = path.split(".")
    if p[0] == "editions":
        return f"{EDITION_NAMES[p[1]]}: {FIELD_LABELS[p[2]]}"
    if p[0] == "messages":
        what = "Съобщение до всички" if p[1] == "global" else "Банер за нова версия"
        sub = {"enabled": "показване", "level": "вид", "text": "текст", "link": "линк",
               "link_text": "текст на линка"}[p[2]]
        return f"{what}: {sub}"
    if p[0] == "zeni":
        return "Червеният Зени: " + ("кога се показва" if p[1] == "mode" else "надпис")
    return "Текст: " + TEXT_LABELS.get(p[1], p[1])


def show(path, v):
    if isinstance(v, bool):
        return "да" if v else "не"
    leaf = path.split(".")[-1]
    if leaf == "status":
        return STATUSES.get(v, v)
    if leaf in ("level", "message_level"):
        return LEVELS.get(v, v)
    if path == "zeni.mode":
        return ZENI_MODES.get(v, v)
    if leaf == "iso_size":
        return f"{v / 1024 ** 3:.2f} GB" if v else "автоматично"
    if v == "":
        return "(празно)"
    s = str(v)
    return s if len(s) <= 70 else s[:67] + "…"


def get(d, path):
    for k in path.split("."):
        d = d[k]
    return d


def put(d, path, v):
    p = path.split(".")
    for k in p[:-1]:
        d = d.setdefault(k, {})
    d[p[-1]] = v


def validate_full(cfg):
    """Проверява цяла конфигурация (при връщане назад) и я нормализира."""
    out = json.loads(json.dumps(DEFAULTS))
    for path, fn in FIELDS.items():
        try:
            v = get(cfg, path)
        except (KeyError, TypeError):
            continue
        put(out, path, fn(v, path))
    out["rev"] = int(cfg.get("rev", 0)) if str(cfg.get("rev", 0)).isdigit() else 0
    return out


DEFAULTS = {
    "schema": 1, "rev": 0, "updated": "", "updated_by": "",
    "editions": {e: {"status": "development", "version": "", "iso_url": "", "iso_size": 0,
                     "sha256": "", "date": "", "message": "", "message_level": "warning"}
                 for e in EDITIONS},
    "messages": {"global": {"enabled": False, "level": "info", "text": ""},
                 "release": {"enabled": False, "level": "success", "text": "", "link": "",
                             "link_text": ""}},
    "zeni": {"mode": "auto", "bubble": "Бъг! 🐞 Скоро ще се върнем"},
    "texts": {},
}


def decode_payload(body):
    m = re.search(r"```zenys\s*\n([A-Za-z0-9+/=:\s]+?)\n```", body or "")
    if not m:
        raise Reject("Не намирам заявката (блок ```zenys```). Отвори заявката от страницата за управление.")
    raw = re.sub(r"\s+", "", m.group(1))
    if len(raw) > 200_000:
        raise Reject("Заявката е твърде голяма.")
    kind, _, data = raw.partition(":")
    try:
        blob = base64.b64decode(data, validate=True)
        if kind == "gz":
            blob = gzip.decompress(blob)
        elif kind != "js":
            raise ValueError
        if len(blob) > 100_000:
            raise ValueError
        req = json.loads(blob.decode("utf-8"))
    except Exception:
        raise Reject("Заявката е повредена (не може да се прочете). Опитай пак от страницата.")
    if not isinstance(req, dict) or req.get("v") != 1:
        raise Reject("Непозната версия на заявката.")
    return req


def load(path, default):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except FileNotFoundError:
        return copy.deepcopy(default)


def save(path, data):
    with open(path, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, indent=2)
        f.write("\n")


def http_json(url):
    req = urllib.request.Request(url, headers={"Accept": "application/vnd.github+json",
                                               "User-Agent": "zenys-site-admin"})
    tok = os.environ.get("GITHUB_TOKEN")
    if tok:
        req.add_header("Authorization", "Bearer " + tok)
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.load(r)


def http_text(url):
    # публичен линк от Releases (без ключ: пренасочването е към друг сървър)
    req = urllib.request.Request(url, headers={"User-Agent": "zenys-site-admin"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return r.read(4096).decode("utf-8", "replace")


def check_iso(cfg, ed, notes, offline=False):
    """Проверява ISO-то в Releases; попълва размера и SHA-256, ако са празни."""
    e = cfg["editions"][ed]
    m = ISO_RE.match(e["iso_url"] or "")
    if not m:
        if e["status"] == "available":
            raise Reject(f"{EDITION_NAMES[ed]} е „налична“, но няма линк към ISO файл.")
        return
    if offline:
        return
    tag, name = m.groups()
    try:
        rel = http_json(f"https://api.github.com/repos/{REPO}/releases/tags/{tag}")
    except Exception:
        rel = None
    assets = {a["name"]: a for a in (rel or {}).get("assets", [])}
    if name not in assets:
        msg = f"{EDITION_NAMES[ed]}: файлът {name} го няма в изданието {tag} в GitHub Releases."
        if e["status"] == "available":
            raise Reject(msg + " Изтеглянето не може да е „налично“ с невалиден линк.")
        notes.append("⚠️ " + msg)
        return
    size = assets[name]["size"]
    if e["iso_size"] != size:
        if e["iso_size"]:
            notes.append(f"ℹ️ {EDITION_NAMES[ed]}: размерът е поправен според GitHub ({size} байта).")
        e["iso_size"] = size
    if name + ".sha256" in assets:
        try:
            txt = http_text(assets[name + ".sha256"]["browser_download_url"])
            real = re.match(r"\s*([0-9a-fA-F]{64})", txt).group(1).lower()
        except Exception:
            real = None
        if real and e["sha256"] and e["sha256"] != real:
            raise Reject(f"{EDITION_NAMES[ed]}: SHA-256 не съвпада с файла {name}.sha256 в Releases.")
        if real and not e["sha256"]:
            e["sha256"] = real
            notes.append(f"ℹ️ {EDITION_NAMES[ed]}: SHA-256 е попълнена автоматично.")
    if not e["date"] and rel and rel.get("published_at"):
        e["date"] = rel["published_at"][:10]


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True, check=True).stdout


def process(body, user, owner, issue, offline=False):
    req = decode_payload(body)
    op = req.get("op")
    admins_cfg = load(ADMINS, {"admins": [owner]})
    admins = {a.lower() for a in admins_cfg.get("admins", [])} | {owner.lower()}
    if user.lower() not in admins:
        raise Reject(f"@{user} не е администратор на сайта. Нищо не е променено.")

    cur = load(SITE, DEFAULTS)
    new = copy.deepcopy(cur)
    lines, notes = [], []

    if op == "update":
        patch = req.get("patch")
        if not isinstance(patch, dict) or not patch:
            raise Reject("Няма промени в заявката.")
        if len(patch) > 120:
            raise Reject("Твърде много промени наведнъж.")
        base = req.get("base_rev")
        if isinstance(base, int) and base != cur.get("rev"):
            notes.append(f"ℹ️ Докато редактираше, настройките бяха сменени (версия {base} → "
                         f"{cur.get('rev')}). Приложени са само полетата, които ти промени.")
        for path, value in patch.items():
            if path not in FIELDS:
                raise Reject(f"Полето „{path}“ не може да се променя.")
            value = FIELDS[path](value, path)
            try:
                old = get(cur, path)
            except (KeyError, TypeError):
                old = None
            if old == value:
                continue
            put(new, path, value)
            if path.startswith("editions.") and path.endswith(".iso_url"):
                # нов файл: размерът и сумата се взимат наново от GitHub
                ed = path.split(".")[1]
                if "editions." + ed + ".sha256" not in patch:
                    new["editions"][ed]["sha256"] = ""
                if "editions." + ed + ".iso_size" not in patch:
                    new["editions"][ed]["iso_size"] = 0
            lines.append(f"{label(path)}: {show(path, old) if old is not None else '—'} → {show(path, value)}")
        new["texts"] = {k: v for k, v in new.get("texts", {}).items() if v}
        touched = {p.split(".")[1] for p in patch if p.startswith("editions.")}
        for ed in EDITIONS:
            if ed in touched or new["editions"][ed]["status"] == "available":
                check_iso(new, ed, notes, offline)
        if not lines and new == cur:
            raise Reject("Няма разлика спрямо сегашните настройки: нищо не е променено.")
        title = "Промяна на настройките"

    elif op == "rollback":
        sha = str(req.get("sha", ""))
        if not re.fullmatch(r"[0-9a-f]{7,40}", sha):
            raise Reject("Невалиден номер на версия за връщане.")
        commits = git("log", "--format=%H", "--", "docs/site.json").split()
        full = next((c for c in commits if c.startswith(sha)), None)
        if not full:
            raise Reject("Тази версия не е в историята на настройките.")
        try:
            old = json.loads(git("show", f"{full}:docs/site.json"))
        except Exception:
            raise Reject("Тази стара версия не може да се прочете.")
        restored = validate_full(old)
        new = restored
        for ed in EDITIONS:
            if new["editions"][ed]["status"] == "available":
                check_iso(new, ed, notes, offline)
        lines.append(f"Върнати са настройките от версия {old.get('rev', '?')} ({full[:7]}).")
        title = "Връщане към предишна версия"

    elif op == "admins":
        if user.lower() != owner.lower():
            raise Reject("Само собственикът на хранилището може да сменя администраторите.")
        lst = req.get("admins")
        if not isinstance(lst, list) or not 1 <= len(lst) <= 10:
            raise Reject("Списъкът с администратори трябва да има от 1 до 10 имена.")
        clean = []
        for a in lst:
            if not isinstance(a, str) or not USER_RE.match(a):
                raise Reject(f"Невалидно име в GitHub: „{a}“")
            if a.lower() not in {c.lower() for c in clean}:
                clean.append(a)
        if owner.lower() not in {c.lower() for c in clean}:
            clean.insert(0, owner)
        before = admins_cfg.get("admins", [])
        if [c.lower() for c in clean] == [b.lower() for b in before]:
            raise Reject("Списъкът с администратори е същият: нищо не е променено.")
        admins_cfg["admins"] = clean
        save(ADMINS, admins_cfg)
        lines.append("Администратори: " + ", ".join(before) + " → " + ", ".join(clean))
        title = "Смяна на администраторите"
    else:
        raise Reject("Непознато действие.")

    now = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    new["schema"] = 1
    new["rev"] = int(cur.get("rev", 0)) + 1
    new["updated"] = now
    new["updated_by"] = user
    save(SITE, new)

    hist = load(HIST, [])
    hist.insert(0, {"rev": new["rev"], "time": now, "user": user, "op": op, "title": title,
                    "changes": lines[:40], "notes": notes[:10], "issue": issue})
    save(HIST, hist[:100])
    return {"ok": True, "title": title, "rev": new["rev"], "changes": lines, "notes": notes}


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if cmd == "process":
        res_path = os.environ["RESULT"]
        try:
            res = process(os.environ.get("ISSUE_BODY", ""), os.environ["ISSUE_USER"],
                          os.environ["REPO_OWNER"], int(os.environ.get("ISSUE_NUMBER", "0")))
        except Reject as e:
            res = {"ok": False, "error": str(e)}
        except Exception as e:  # неочаквана грешка: нищо не се записва
            res = {"ok": False, "error": f"Вътрешна грешка: {type(e).__name__}"}
            print(repr(e), file=sys.stderr)
        with open(res_path, "w", encoding="utf-8") as f:
            json.dump(res, f, ensure_ascii=False)
        print(json.dumps(res, ensure_ascii=False, indent=1))
    elif cmd == "selftest":
        selftest()
    else:
        print(__doc__)


def selftest():
    """Проверки без мрежа и без запис в истинските файлове."""
    import tempfile
    global SITE, HIST, ADMINS
    tmp = tempfile.mkdtemp()
    real_site = load(SITE, DEFAULTS)
    SITE, HIST, ADMINS = (os.path.join(tmp, n) for n in ("site.json", "hist.json", "admins.json"))
    save(SITE, real_site)
    save(ADMINS, {"admins": ["Nakataz6"]})

    def body(req, gz=True):
        js = json.dumps(req, ensure_ascii=False).encode()
        data = ("gz:" + base64.b64encode(gzip.compress(js)).decode()) if gz else \
            ("js:" + base64.b64encode(js).decode())
        return "Заявка\n\n```zenys\n" + data + "\n```\n"

    def expect_reject(req, user="Nakataz6", why=""):
        try:
            process(body(req), user, "Nakataz6", 1, offline=True)
        except Reject as e:
            print("  ✓ отказ:", why, "→", e)
            return
        raise AssertionError("очаквах отказ: " + why)

    r = process(body({"v": 1, "op": "update", "base_rev": real_site["rev"],
                      "patch": {"editions.home.status": "paused",
                                "editions.home.message": "Оправяме бъг 🐞",
                                "messages.global.enabled": True,
                                "messages.global.text": "Здравейте!"}}), "nakataz6", "Nakataz6", 7, offline=True)
    assert r["ok"] and r["rev"] == real_site["rev"] + 1, r
    s = load(SITE, {})
    assert s["editions"]["home"]["status"] == "paused" and s["messages"]["global"]["enabled"]
    print("  ✓ промяна:", *r["changes"], sep="\n    ")
    r = process(body({"v": 1, "op": "update", "patch": {"texts.hero_tagline": "Нов ред"}}, gz=False),
                "Nakataz6", "Nakataz6", 8, offline=True)
    assert load(SITE, {})["texts"]["hero_tagline"] == "Нов ред"
    print("  ✓ текст без компресия")
    expect_reject({"v": 1, "op": "update", "patch": {"editions.home.status": "paused"}}, "someone",
                  "чужд потребител")
    expect_reject({"v": 1, "op": "update", "patch": {"editions.home.iso_url": "https://evil.example/x.iso"}},
                  why="чужд линк")
    expect_reject({"v": 1, "op": "update", "patch": {"editions.home.status": "available",
                                                      "editions.home.iso_url": ""}}, why="налична без ISO")
    expect_reject({"v": 1, "op": "update", "patch": {"texts.evil": "<script>"}}, why="непознато поле")
    expect_reject({"v": 1, "op": "update", "patch": {"messages.global.text": "x" * 500}}, why="дълъг текст")
    expect_reject({"v": 1, "op": "update", "patch": {"editions.pro.sha256": "zz"}}, why="лоша SHA-256")
    expect_reject({"v": 1, "op": "admins", "admins": ["Nakataz6", "friend"]}, "friend", why="админи от не-собственик")
    r = process(body({"v": 1, "op": "admins", "admins": ["friend"]}), "Nakataz6", "Nakataz6", 9, offline=True)
    assert load(ADMINS, {})["admins"] == ["Nakataz6", "friend"], load(ADMINS, {})
    print("  ✓ админи:", r["changes"][0])
    r = process(body({"v": 1, "op": "update", "patch": {"zeni.bubble": "Здрасти"}}), "friend", "Nakataz6", 10,
                offline=True)
    print("  ✓ нов администратор може да променя")
    try:
        process("без блок", "Nakataz6", "Nakataz6", 11, offline=True)
        raise AssertionError
    except Reject as e:
        print("  ✓ отказ: без заявка →", e)
    assert len(load(HIST, [])) == 4
    print("selftest: всичко е наред")


if __name__ == "__main__":
    main()
