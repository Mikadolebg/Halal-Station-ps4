"""Makes the catalog the consoles read: catalog/catalog.json and
catalog/images/, from the folders of catalog/apps/.

    python tools/catalog.py              asks GitHub for the last releases
    python tools/catalog.py --offline    keeps those it knew
    python tools/catalog.py check        what each language lacks

It needs nothing but Python. Push what it makes: every console that has
Halal Station shows it the next time it starts. docs/catalog.md tells what
goes in the folder of an app.
"""
import hashlib
import json
import os
import re
import shutil
import sys
import urllib.error
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "catalog"
APPS = CATALOG / "apps"
IMAGES = CATALOG / "images"
OUT = CATALOG / "catalog.json"
FORMAT = "halal-station/1"
API = "https://api.github.com/repos"
NAME_MOST = 55       # as common/archive.h
NOTES_MOST = 1500    # characters of what is new
FIRST = ("quran", "mushaf", "rules-of-medinah")  # the order on the screen; the others come after, by name
KINDS = ("android", "web", "pdf")
URL_MOST = 213       # what the code on the screen can hold


def fail(what: str):
    sys.exit(f"catalog: {what}")


def load(path: Path):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        fail(f"{path.relative_to(ROOT)}: {e}")


def languages() -> list[str]:
    return [lang["code"] for lang in load(ROOT / "i18n" / "languages.json")]


def texts_of(folder: Path) -> dict[str, dict]:
    """What the app says, by language. English is wanted."""
    texts = {code: load(folder / f"{code}.json") for code in languages() if (folder / f"{code}.json").exists()}
    if "en" not in texts:
        fail(f"{folder.name}/en.json is missing")
    return texts


def picked(texts: dict[str, dict], *path: str):
    """That text in every language that has it."""
    out = {}
    for code, all_of in texts.items():
        value = all_of
        for key in path:
            value = value.get(key) if isinstance(value, dict) else None
        if value:
            out[code] = value
    return out


def image(app: str, path: Path) -> str:
    """Copies it under a name that says what it holds, and gives the name."""
    data = path.read_bytes()
    if data[:4] != b"RIFF" or data[8:12] != b"WEBP":
        fail(f"{path.relative_to(ROOT)} is not a WebP image")
    name = f"{app}-{path.stem}-{hashlib.sha256(data).hexdigest()[:10]}.webp"
    if len(name) > NAME_MOST:
        fail(f"{name}: too long a name")
    IMAGES.mkdir(exist_ok=True)
    (IMAGES / name).write_bytes(data)
    return name


def ask(url: str):
    """GitHub's answer, or None for a 404. GITHUB_TOKEN allows more questions
    an hour; it isn't needed."""
    head = {"User-Agent": "Halal-Station-catalog", "Accept": "application/vnd.github+json"}
    if os.environ.get("GITHUB_TOKEN"):
        head["Authorization"] = "Bearer " + os.environ["GITHUB_TOKEN"]
    try:
        with urllib.request.urlopen(urllib.request.Request(url, headers=head), timeout=20) as answer:
            return json.load(answer)
    except urllib.error.HTTPError as e:
        if e.code == 404:
            return None
        fail(f"{url}: {e}")
    except OSError as e:
        fail(f"{url}: {e}")


def last_release(repo: str):
    """The last release that has a package, or None."""
    found = ask(f"{API}/{repo}/releases/latest")
    for asset in (found or {}).get("assets", []):
        if not asset["name"].endswith(".pkg"):
            continue
        release = {"version": found["tag_name"].lstrip("vV"), "url": asset["browser_download_url"], "size": asset["size"]}
        if not (asset.get("digest") or "").startswith("sha256:"):
            fail(f"{repo}: GitHub gives no SHA-256 for {asset['name']}: the consoles would refuse it")
        release["sha256"] = asset["digest"][7:]
        if found.get("body"):
            release["notes"] = found["body"][:NOTES_MOST]
        return release
    return None


def one(folder: Path, known: dict, offline: bool) -> dict:
    app, texts, ident = load(folder / "app.json"), texts_of(folder), folder.name
    if not re.fullmatch(r"[A-Z]{4}\d{5}", app["title_id"]):
        fail(f"{ident}: {app['title_id']} is not a title ID")
    out = {"id": ident, "title_id": app["title_id"], "repo": app["repo"], "name": app["name"], "arabic": app.get("arabic", ""), "color": app.get("color", "#c9a24b")}
    if app.get("later"):
        out["later"] = app["later"]
    out["line"], out["about"], out["features"] = (picked(texts, key) for key in ("line", "about", "features"))
    if not (folder / "icon.webp").exists():
        fail(f"{ident}/icon.webp is missing: the icon of its package, 512 by 512")
    out["icon"] = image(ident, folder / "icon.webp")
    out["screens"] = [{"image": image(ident, folder / "screens" / f"{name}.webp"), "says": picked(texts, "screens", name)} for name in app.get("screens", [])]
    out["companions"] = []
    for c in app.get("companions", []):
        if c["kind"] not in KINDS or not c["url"].startswith("https://") or len(c["url"]) > URL_MOST:
            fail(f"{ident}: companion {c['id']}: its kind, or its address ({URL_MOST} characters at most)")
        got = {"name": c["name"], "kind": c["kind"], "url": c["url"], "says": picked(texts, "companions", c["id"])}
        if c.get("image"):
            got["image"] = image(ident, folder / "screens" / f"{c['image']}.webp")
        out["companions"].append(got)
    release = known.get(ident) if offline else last_release(app["repo"])
    if not release and ident in known and not app.get("coming"):
        release = known[ident]  # GitHub had no answer that time
    if release:
        out["release"] = release
    elif app.get("coming"):
        out["coming"] = True
    else:
        fail(f'{ident}: {app["repo"]} has no release with a .pkg (add "coming": true to announce it)')
    print(f"{ident}: {release['version'] if release else 'coming'}, {len(out['screens'])} pictures, {len(texts)} languages")
    return out


def lacks(a, b, where: str) -> list[str]:
    """What b has not of what a says."""
    if isinstance(a, dict):
        return [x for k, v in a.items() for x in (lacks(v, b[k], f"{where}.{k}") if isinstance(b, dict) and k in b else [f"{where}.{k}"])]
    if isinstance(a, list):
        return [] if isinstance(b, list) and len(a) == len(b) else [where]
    return [] if isinstance(b, str) and b.strip() else [where]


def check() -> int:
    missing = 0
    for folder in sorted(p for p in APPS.iterdir() if p.is_dir()):
        english = load(folder / "en.json")
        for code in languages():
            path = folder / f"{code}.json"
            for what in [f"{folder.name}/{code}.json"] if not path.exists() else lacks(english, load(path), f"{folder.name}/{code}.json"):
                print("lacks", what)
                missing += 1
    print(f"{missing} texts missing")
    return 1 if missing else 0


def main() -> None:
    if sys.argv[1:] == ["check"]:
        sys.exit(check())
    if sys.argv[1:] not in ([], ["--offline"]):
        sys.exit(__doc__)
    offline = bool(sys.argv[1:])
    before = load(OUT) if OUT.exists() else {"apps": []}
    known = {a["id"]: a["release"] for a in before["apps"] if "release" in a}
    folders = {p.name: p for p in APPS.iterdir() if (p / "app.json").exists()}
    order = [n for n in FIRST if n in folders] + sorted(n for n in folders if n not in FIRST)
    if IMAGES.exists():
        shutil.rmtree(IMAGES)
    apps = [one(folders[name], known, offline) for name in order]
    date = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    if apps == before["apps"]:
        date = before.get("date", date)  # nothing new
    text = json.dumps({"format": FORMAT, "date": date, "apps": apps}, ensure_ascii=False, indent=1) + "\n"
    OUT.write_bytes(text.encode("utf-8"))
    print(f"catalog.json: {len(text.encode()) // 1024} KB, of {date}")


if __name__ == "__main__":
    main()
