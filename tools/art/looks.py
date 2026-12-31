"""The small pictures of the themes, art/look-*.webp.

    build/build.sh render themes
    python tools/art/looks.py
"""
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SHOWN = {"day": 1, "cinema": 2, "room": 1, "paper": 3, "glass": 1, "pixel": 1, "summit": 3, "poster": 2, "waves": 1}

for theme, shot in SHOWN.items():
    image = Image.open(ROOT / "out" / "renders" / f"{theme}-{shot}.png").convert("RGB")
    out = ROOT / "art" / f"look-{theme}.webp"
    image.resize((840, 473), Image.Resampling.LANCZOS).save(out, quality=88, method=6)
    print(out.name, out.stat().st_size // 1000, "KB")
