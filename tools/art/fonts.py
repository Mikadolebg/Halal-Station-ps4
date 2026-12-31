"""The letters of the themes: art/*.ttf and art/pixel.font.

    python tools/art/fonts.py FOLDER

FOLDER holds the fonts as their authors give them, all under the SIL Open Font
License but DejaVu, under its own free one (art/FONTS.md): geist.woff2,
archivo.woff2, fraunces.woff2, fraunces-ext.woff2, fraunces-italic.woff2,
fraunces-italic-ext.woff2, sourceserif.ttf, readex.ttf, dejavu-bold.ttf.
It needs fontTools (and brotli), and Pillow for the pixels.

Each one is set to the weight its theme uses, and keeps the letters of the
languages of the app. They are given names of their own, as the license asks
of a font that was changed.
"""
import io
import struct
import sys
import tempfile
from pathlib import Path

from fontTools.merge import Merger
from fontTools.subset import Options, Subsetter
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

ART = Path(__file__).resolve().parents[2] / "art"
LETTERS = [*range(0x20, 0x7F), *range(0xA0, 0x180), 0x18F, 0x192, 0x218, 0x219, 0x21A, 0x21B, 0x259, *range(0x400, 0x460),
           0x2010, 0x2011, 0x2013, 0x2014, 0x2018, 0x2019, 0x201A, 0x201C, 0x201D, 0x201E, 0x2020, 0x2022, 0x2026, 0x2039, 0x203A, 0x20AC,
           0x2116, 0x2190, 0x2192, 0x2212, 0x1E9E]
PIXELS = (9, 10, 11, 16)  # the sizes in which DejaVu's hints draw the cleanest letters


def shaped(path: Path, **axes) -> TTFont:
    font = TTFont(path)
    if axes:
        font = instantiateVariableFont(font, axes)
    font.flavor = None
    options = Options(layout_features=[], hinting=False, notdef_outline=True, name_IDs=[1, 2], glyph_names=False, drop_tables=["GSUB", "GPOS", "GDEF", "STAT", "DSIG", "avar", "meta"])
    options.recalc_bounds = True
    cut = Subsetter(options)
    cut.populate(unicodes=LETTERS)
    cut.subset(font)
    return font


def save(font: TTFont, name: str, family: str) -> None:
    for record in font["name"].names:
        record.string = "Regular" if record.nameID == 2 else family
    font.save(ART / name)
    print(name, (ART / name).stat().st_size // 1000, "KB,", len(font.getBestCmap()), "letters")


def merged(first: TTFont, second: TTFont) -> TTFont:
    with tempfile.TemporaryDirectory() as folder:
        paths = [Path(folder) / "a.ttf", Path(folder) / "b.ttf"]
        first.save(paths[0])
        second.save(paths[1])
        return Merger().merge([str(p) for p in paths])


def drawn(font, size: int, text: str):
    from PIL import Image, ImageDraw
    image = Image.new("1", (5 * size, 3 * size))
    draw = ImageDraw.Draw(image)
    draw.fontmode = "1"
    draw.text((size, 2 * size), text, font=font, fill=1, anchor="ls")
    return image


def pixels(path: Path) -> None:
    from PIL import ImageChops, ImageFont
    have = TTFont(path).getBestCmap()
    letters = [c for c in LETTERS if c in have]
    out, bits = b"", b""
    for size in PIXELS:
        font = ImageFont.truetype(io.BytesIO(path.read_bytes()), size)
        before = round(font.getlength("H", mode="1"))
        for c in letters:
            # After another letter: alone, Pillow may move it by a pixel.
            image = drawn(font, size, "H" + chr(c))
            first = drawn(font, size, "H")
            image = ImageChops.subtract(image.convert("L"), first.convert("L")).convert("1")
            box = image.getbbox()
            advance = round(font.getlength("H" + chr(c), mode="1")) - before
            x0, y0, x1, y1 = box or (size + before, 2 * size, size + before, 2 * size)
            x0, x1, shift = x0 - before, x1 - before, before
            out += struct.pack("<IBbbBBBHI", c, size, x0 - size, 2 * size - y0, x1 - x0, y1 - y0, advance, 0, len(bits))
            if box:
                bits += bytes(255 if v else 0 for v in image.crop((x0 + shift, y0, x1 + shift, y1)).getdata())
    data = b"HPIX" + struct.pack("<I", len(letters) * len(PIXELS)) + out + bits
    (ART / "pixel.font").write_bytes(data)
    print("pixel.font", len(data) // 1000, "KB,", len(letters), "letters")


def main() -> None:
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    at = Path(sys.argv[1])
    save(shaped(at / "geist.woff2", wght=600), "day.ttf", "Halal Station Day")
    save(shaped(at / "archivo.woff2", wght=900, wdth=112), "poster.ttf", "Halal Station Poster")
    soft = {"opsz": 144, "SOFT": 0, "WONK": 0}
    save(merged(shaped(at / "fraunces.woff2", wght=430, **soft), shaped(at / "fraunces-ext.woff2", wght=430, **soft)), "serif.ttf", "Halal Station Serif")
    soft = {"opsz": 36, "SOFT": 0, "WONK": 0}
    save(merged(shaped(at / "fraunces-italic.woff2", wght=400, **soft), shaped(at / "fraunces-italic-ext.woff2", wght=400, **soft)), "italic.ttf", "Halal Station Italic")
    save(shaped(at / "sourceserif.ttf"), "text.ttf", "Halal Station Text")
    save(shaped(at / "readex.ttf", wght=200, HEXP=0), "air.ttf", "Halal Station Air")
    pixels(at / "dejavu-bold.ttf")


if __name__ == "__main__":
    main()
