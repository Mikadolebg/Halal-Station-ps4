"""Takes the pictures of the catalog from the projects beside this one, as
their repositories publish them.

    python tools/shots.py

It needs Pillow. The pictures it makes are in the repository.
"""
import io
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
BESIDE = ROOT.parent
SIZE = (1280, 720)
TALL = (540, 960)

# project, what Git has of it (None: the files as they are), app, name -> file
SHOTS = [
    ("Quran-ps4", "origin/master", "quran", {"surahs": "surahs", "reciters": "reciters", "recent": "recent", "emerald": "theme-emerald", "night": "theme-night", "sand": "theme-sand"}),
    ("mushaf-tadjweed-ps4", "origin/master", "mushaf", {n: n for n in ("pages", "enlarged", "night", "verse", "memorise", "surahs", "khatmah", "search")}),
    ("rules-of-medinah-ps4", None, "rules-of-medinah", {n: n for n in ("page", "repeat", "quiz", "explanations", "contents", "languages")}),
]
# Those of the companions: a part of a picture, as wide and high as TALL.
COMPANIONS = [
    ("Quran-ps4-companion/docs/screenshots/remote.png", "quran", "companion"),
    ("rules-of-medinah/docs/google-play/phone-1-letters.png", "rules-of-medinah", "companion"),
    ("rules-of-medinah/docs/google-play/tablet-1-letters.png", "rules-of-medinah", "companion-web"),
]

PAGE = "mushaf-tadjweed-ps4/out/renders/pages.png"


def read(project: str, version, path: str) -> Image.Image:
    folder = BESIDE / project
    if version is None:
        data = (folder / path).read_bytes()
    else:
        data = subprocess.run(["git", "-C", str(folder), "show", f"{version}:{path}"], check=True, capture_output=True).stdout
    return Image.open(io.BytesIO(data)).convert("RGB")


def keep(im: Image.Image, app: str, name: str) -> None:
    path = ROOT / "catalog" / "apps" / app / "screens" / f"{name}.webp"
    path.parent.mkdir(parents=True, exist_ok=True)
    im.save(path, "WEBP", quality=86, method=5)
    print(f"{path.relative_to(ROOT)}  {path.stat().st_size // 1024} KB")


def shot(job) -> None:
    project, version, app, name, file = job
    im = read(project, version, f"docs/screenshots/{file}.png")
    keep(im if im.size == SIZE else im.resize(SIZE, Image.LANCZOS), app, name)


def companion(job) -> None:
    path, app, name = job
    im = Image.open(BESIDE / path).convert("RGB")
    if im.width * TALL[1] > im.height * TALL[0]:  # not tall enough: its ground goes on under it
        whole = Image.new("RGB", (im.width, im.width * TALL[1] // TALL[0]), im.getpixel((im.width // 2, im.height - 1)))
        whole.paste(im, (0, 0))
        im = whole
    h = min(im.height, im.width * TALL[1] // TALL[0])
    w = h * TALL[0] // TALL[1]
    x = (im.width - w) // 2
    keep(im.crop((x, 0, x + w, h)).resize(TALL, Image.LANCZOS), app, name)


def main() -> None:
    jobs = [(p, v, app, n, f) for p, v, app, names in SHOTS for n, f in names.items()]
    with ThreadPoolExecutor(4) as pool:
        list(pool.map(shot, jobs))
        list(pool.map(companion, COMPANIONS))
    # A page alone, for the PDF.
    im = Image.open(BESIDE / PAGE).convert("RGB")
    keep(im.crop((960, 8, 1608, 1072)).resize((585, 960), Image.LANCZOS), "mushaf", "companion")


if __name__ == "__main__":
    main()
