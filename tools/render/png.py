"""Turns the .ppm images of a folder into .png ones in another: png.py IN OUT"""
import struct
import sys
import zlib
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path


def convert(job: tuple[Path, Path]) -> str:
    source, folder = job
    data = source.read_bytes()
    _, size, _, pixels = data.split(b"\n", 3)
    width, height = map(int, size.split())
    rows = b"".join(b"\0" + pixels[y * width * 3:(y + 1) * width * 3] for y in range(height))
    def chunk(tag: bytes, body: bytes) -> bytes:
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))
    out = folder / (source.stem + ".png")
    out.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                    + chunk(b"IDAT", zlib.compress(rows, 4)) + chunk(b"IEND", b""))
    return out.name


def main() -> None:
    source, folder = Path(sys.argv[1]), Path(sys.argv[2])
    with ProcessPoolExecutor() as pool:
        print(len(list(pool.map(convert, [(p, folder) for p in sorted(source.glob("*.ppm"))]))), "images in", folder)


if __name__ == "__main__":
    main()
