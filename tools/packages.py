"""Brings the packages the complete edition carries: the last release of
each app of the catalog, into data/packages/.

    python tools/packages.py                      those of catalog/catalog.json
    python tools/packages.py ID=FILE...           the same, and a package of
                                                  yours for that app: one that
                                                  is not released, or a later one
    python tools/packages.py project IN OUT       adds them to a project file of
                                                  PkgTool (the Makefile's)

What is there already, and right, is not downloaded again.
"""
import hashlib
import json
import shutil
import struct
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FOLDER = ROOT / "data" / "packages"
CATALOG = ROOT / "catalog" / "catalog.json"


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for part in iter(lambda: f.read(1 << 20), b""):
            digest.update(part)
    return digest.hexdigest()


def version_of(path: Path) -> str:
    """What its param.sfo says, as a release writes it: 01.10 is 1.1, 00.92
    is 0.9.2."""
    with open(path, "rb") as f:
        head = f.read(0x1000)
        if head[:4] != b"\x7fCNT":
            sys.exit(f"packages: {path} is not a package")
        count, table = struct.unpack(">I", head[0x10:0x14])[0], struct.unpack(">I", head[0x18:0x1c])[0]
        f.seek(table)
        entries = [struct.unpack(">6I", f.read(32)[:24]) for _ in range(count)]
        at, size = next((e[4], e[5]) for e in entries if e[0] == 0x1000)
        f.seek(at)
        sfo = f.read(size)
    keys, data, n = struct.unpack("<3I", sfo[8:20])
    for i in range(n):
        name, _, length, _, place = struct.unpack("<HHIII", sfo[20 + 16 * i:36 + 16 * i])
        if sfo[keys + name:].split(b"\0", 1)[0] == b"APP_VER":
            major, rest = sfo[data + place:data + place + length].rstrip(b"\0").decode().split(".")
            digits = [str(int(major)), rest[0]] + ([rest[1]] if rest[1] != "0" else [])
            return ".".join(digits)
    sys.exit(f"packages: {path} has no version")


def download(url: str, path: Path) -> None:
    part = path.with_suffix(".part")
    request = urllib.request.Request(url, headers={"User-Agent": "Halal-Station-packages"})
    with urllib.request.urlopen(request, timeout=60) as answer, open(part, "wb") as f:
        shutil.copyfileobj(answer, f, 1 << 20)
    part.replace(path)


def bring(own: dict[str, Path]) -> None:
    apps = json.loads(CATALOG.read_text(encoding="utf-8"))["apps"]
    unknown = set(own) - {a["id"] for a in apps}
    if unknown:
        sys.exit(f"packages: no app {', '.join(sorted(unknown))} in the catalog")
    FOLDER.mkdir(parents=True, exist_ok=True)
    lines, kept = [], {"list"}
    for app in apps:
        name, path, release = f"{app['id']}.pkg", FOLDER / f"{app['id']}.pkg", app.get("release")
        if app["id"] in own:
            shutil.copyfile(own[app["id"]], path)
            version = version_of(path)
        elif release:
            version = release["version"]
            if not release["url"].startswith("https://") or not release.get("sha256"):
                sys.exit(f"packages: {app['id']}: no https address, or no SHA-256")
            if not path.exists() or path.stat().st_size != release["size"] or (release.get("sha256") and sha256(path) != release["sha256"]):
                print(f"{app['id']} {version}: downloading {release['size'] / 1e6:.1f} MB")
                download(release["url"], path)
            if path.stat().st_size != release["size"] or (release.get("sha256") and sha256(path) != release["sha256"]):
                sys.exit(f"packages: {name} is not what the catalog says")
        else:
            print(f"{app['id']}: not released, left out")
            continue
        kept.add(name)
        lines.append(f"{app['id']} {version} {path.stat().st_size} {sha256(path)} {name}")
        print(lines[-1])
    for path in FOLDER.iterdir():
        if path.name not in kept:
            path.unlink()
    (FOLDER / "list").write_bytes(("\n".join(lines) + "\n").encode("ascii"))


def project(source: Path, out: Path) -> None:
    text = source.read_text(encoding="utf-8")
    names = ["list"] + [line.split()[4] for line in (FOLDER / "list").read_text(encoding="ascii").splitlines()]
    files = "".join(f'    <file targ_path="packages/{n}" orig_path="../data/packages/{n}" />\n' for n in names)
    text = text.replace("  </files>", files + "  </files>").replace("  </rootdir>", '    <dir targ_name="packages" />\n  </rootdir>')
    out.write_bytes(text.encode("utf-8"))


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "project":
        project(Path(sys.argv[2]), Path(sys.argv[3]))
    elif all("=" in a for a in sys.argv[1:]):
        bring({k: Path(v) for k, v in (a.split("=", 1) for a in sys.argv[1:])})
    else:
        sys.exit(__doc__)
