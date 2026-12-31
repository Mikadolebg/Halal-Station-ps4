"""The backgrounds of the themes, in art/.

    python tools/art/pictures.py room ROOM.EXE LIGHT.BIN
    python tools/art/pictures.py summit SUMMIT.EXE LAND.BIN
    python tools/art/pictures.py silk | pixel

ROOM.EXE and SUMMIT.EXE are built by room/build.cmd and summit/build.cmd (an
NVIDIA card, CUDA, Visual Studio); `room.exe bake LIGHT.BIN 192 1` and
`summit.exe land LAND.BIN 111 60` make what they read. Everything is computed:
no photograph, nobody's picture. Needs numpy and Pillow.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

ART = Path(__file__).resolve().parents[2] / "art"
W, H = 1920, 1080


def srgb(s):
    s = np.clip(s, 0, 1)
    return np.where(s <= 0.0031308, s * 12.92, 1.055 * np.maximum(s, 1e-9) ** (1 / 2.4) - 0.055)


def filmed(s):
    return srgb(s * (2.51 * s + 0.03) / (s * (2.43 * s + 0.59) + 0.14))


def grain(shape):
    """Less than a step of colour: no bands in the skies."""
    r = np.random.default_rng(1)
    return r.random(shape) - r.random(shape)


def save(name: str, picture, **how) -> None:
    data = np.clip(picture * 255 + 0.5 + 0.7 * grain(picture.shape), 0, 255).astype(np.uint8) if picture.dtype != np.uint8 else picture
    Image.fromarray(data).save(ART / name, method=6, **how)
    print(name, (ART / name).stat().st_size // 1000, "KB")


def room(exe: str, light: str) -> None:
    """What the lamps give, and what each third of the television adds to it
    (app/maker.c puts them together again). The television's picture is 1000
    pixels wide, at 460, 142."""
    seen = 1920 * 1920 / 1000
    x, y = -460 * seen / W, -142 * seen / W
    with tempfile.TemporaryDirectory() as folder:
        way = Path(folder) / "way.txt"
        way.write_text(f"{4.25 / (seen * .00075)}\n{x + seen / 2} {y + seen * H / W / 2} {seen} .17\n")
        raw = subprocess.run([exe, "frames", light, str(way), str(W), str(H), "64"], capture_output=True, check=True).stdout
    a = np.frombuffer(raw, np.uint8).reshape(2 * H, 2 * W, 3)
    for name, part in zip(("lamps", "left", "middle", "right"), (a[:H, :W], a[:H, W:], a[H:, :W], a[H:, W:])):
        whole = name == "lamps"  # the light of the television is soft: half the size will do
        part = part.copy() if whole else np.asarray(Image.fromarray(part.copy()).resize((W // 2, H // 2), Image.Resampling.LANCZOS))
        save(f"room-{name}.webp", part, quality=93)


# The hour of each app: where the sun is, the mist, the exposure, the grade.
HOURS = [
    dict(hour=0, az=-58, el=4.5, mist=.30, top=720, ex=.37, haze=1.5, tint=(1.02, .98, 1.04), sat=1.12),
    dict(hour=0, az=-78, el=34, mist=.10, top=640, ex=.27, haze=.7, tint=(.97, 1, 1.04), sat=1.12),
    dict(hour=0, az=26, el=2.4, mist=.42, top=760, ex=.50, haze=2.2, tint=(1.02, .97, 1.06), sat=1.15),
    dict(hour=3, az=-52, el=26, mist=.22, top=700, ex=8.5, haze=.6, tint=(.62, .80, 1.25), sat=.9)]


def summit(exe: str, land: str, samples: int = 48) -> None:
    side = 24000
    for i, k in enumerate(HOURS):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder) / "o"
            way = [.405 * side, 640, .86 * side, .15 * side, 1180, .45 * side, 50, k["hour"], k["az"], k["el"], k["mist"], k["top"], k["ex"], k["haze"]]
            subprocess.run([exe, "see", land, str(out), str(W), str(H), str(samples), *map(str, way)], check=True, stderr=subprocess.DEVNULL)
            a = np.fromfile(out, np.float32).reshape(H, W, 3) * np.array(k["tint"], np.float32)
        grey = (a * np.array((.2126, .7152, .0722), np.float32)).sum(-1, keepdims=True)
        a = np.maximum(grey + (a - grey) * k["sat"], 0)
        # Darker at the foot, where one reads, and a little at the top.
        y = np.linspace(0, 1, H)[:, None, None]
        t = np.clip((y - .50) / .50, 0, 1)
        a = a * (1 - .70 * t * t * (3 - 2 * t)) * (.80 + .20 * np.clip(y / .16, 0, 1))
        save(f"summit-{i}.webp", filmed(a), quality=90)


def main() -> None:
    what = sys.argv[1:]
    if what[:1] == ["room"] and len(what) == 3:
        room(*what[1:])
    elif what[:1] == ["summit"] and len(what) == 3:
        summit(*what[1:])
    elif what == ["silk"]:
        import silk
        for i, (seed, (back, sheets)) in enumerate(zip((3, 8, 5), silk.SETS.values())):
            save(f"silk-{i}.webp", srgb(silk.silk(W, H, seed, sheets, back) * .86), quality=92)
    elif what == ["pixel"]:
        import pixel
        for i, (name, seed) in enumerate((("dusk", 9), ("day", 4), ("night", 2))):
            save(f"pixel-{i}.webp", pixel.make(name, seed), lossless=True, quality=100)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
