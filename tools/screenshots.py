"""Makes docs/screenshots out of the screens drawn by the app's own code.

    build/build.sh render screenshots
    python tools/screenshots.py
"""
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
RENDERS, OUT = ROOT / "out" / "renders", ROOT / "docs" / "screenshots"
SIZE = (1280, 720)


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    script = (ROOT / "tools" / "render" / "screenshots.txt").read_text(encoding="utf-8")
    for name in (line.split()[1] for line in script.splitlines() if line.startswith("shot ")):
        image = Image.open(RENDERS / f"{name}.png").convert("RGB").resize(SIZE, Image.Resampling.LANCZOS)
        image.save(OUT / f"{name}.png", optimize=True)
        print(name, (OUT / f"{name}.png").stat().st_size // 1024, "KB")


if __name__ == "__main__":
    main()
