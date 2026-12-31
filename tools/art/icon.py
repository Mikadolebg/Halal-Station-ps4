"""The icon of Halal Station and the picture behind it on the console's home
screen: pkg/sce_sys/icon0.png and pic1.png.

    python tools/art/icon.py

Two bars, and what is between them: an H, and the app that is chosen among
the others. The same mark is drawn on the screen (app/ui.c, ui_mark()).
Needs numpy and Pillow.
"""
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
TWICE = 4  # drawn that many times larger
INK, GREEN = (17, 20, 25), (31, 196, 107)


def ground(w: int, h: int) -> Image.Image:
    """White, that turns to a light grey, with a light of the green of the
    mark; a grain hides the steps."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float64)
    t = (y / h * .8 + x / w * .2)[..., None]
    a = np.array((255, 255, 255)) * (1 - t) + np.array((226, 231, 238)) * t
    for cx, cy, r, colour, most in ((.80, .10, .75, (120, 170, 255), .20), (.15, 1.0, .70, (60, 214, 140), .20)):
        d = ((x - cx * w) ** 2 + (y - cy * h) ** 2) / (r * h) ** 2
        k = (np.clip(1 - d, 0, 1) ** 2 * most)[..., None]
        a = a * (1 - k) + np.array(colour) * k
    r = np.random.default_rng(3)
    return Image.fromarray(np.clip(a + r.random((h, w, 1)) - r.random((h, w, 1)) + .5, 0, 255).astype(np.uint8))


def put_mark(im: Image.Image, cx: float, cy: float, size: float) -> None:
    n = TWICE
    w, h = im.width * n, im.height * n
    x, y, s = (cx - size / 2) * n, (cy - size / 2) * n, size * n
    bar, r = s * .28, s * .14
    bars = Image.new("L", (w, h))
    d = ImageDraw.Draw(bars)
    for at in (x, x + s * .72):
        d.rounded_rectangle((at, y, at + bar, y + s), r, fill=255)
    dot = Image.new("L", (w, h))
    c, q = (x + s / 2, y + s / 2), s * .13
    ImageDraw.Draw(dot).ellipse((c[0] - q, c[1] - q, c[0] + q, c[1] + q), fill=255)
    small = lambda m: m.resize(im.size, Image.Resampling.LANCZOS)
    bars, dot = small(bars), small(dot)
    # Their shades: a wide one, lower, and a thin one.
    for mask, colour, reach, down, most in ((bars, (30, 42, 66), .11, .075, .34), (bars, (30, 42, 66), .02, .012, .30), (dot, (10, 120, 66), .06, .035, .55)):
        shade = Image.new("L", im.size)
        shade.paste(mask, (0, round(size * down)))
        shade = shade.filter(ImageFilter.GaussianBlur(size * reach)).point(lambda v: int(v * most))
        im.paste(colour, (0, 0), shade)
    # The bars catch a little light at their top.
    ramp = np.linspace(0, 1, im.height)[:, None]
    lit = np.clip(1 - (ramp * im.height - (cy - size / 2)) / size, 0, 1)
    body = np.array(INK) + (np.array((62, 70, 84)) - np.array(INK)) * (lit ** 2.2)[..., None]
    im.paste(Image.fromarray(np.broadcast_to(body, (im.height, im.width, 3)).astype(np.uint8)), (0, 0), bars)
    green = np.array(GREEN) + (np.array((104, 236, 164)) - np.array(GREEN)) * np.clip((cy + size * .13 - ramp * im.height) / (size * .26), 0, 1)[..., None]
    im.paste(Image.fromarray(np.broadcast_to(green, (im.height, im.width, 3)).astype(np.uint8)), (0, 0), dot)


def main() -> None:
    out = ROOT / "pkg" / "sce_sys"
    icon = ground(512, 512)
    put_mark(icon, 256, 256, 236)
    icon.save(out / "icon0.png", optimize=True)
    back = ground(1920, 1080)
    put_mark(back, 960, 470, 190)
    font = ImageFont.truetype(str(ROOT / "art" / "day.ttf"), 76)
    ImageDraw.Draw(back).text((960, 690), "Halal Station", font=font, fill=INK, anchor="mm")
    back.save(out / "pic1.png", optimize=True)
    for name in ("icon0.png", "pic1.png"):
        print(name, (out / name).stat().st_size // 1024, "KB")


if __name__ == "__main__":
    main()
