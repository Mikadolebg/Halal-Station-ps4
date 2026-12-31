"""Puts files together for the app to read at once (common/archive.h).

    python3 tools/archive.py OUT FILE...
"""
import struct
import sys
from pathlib import Path

NAME = 56


def pack(paths: list[Path]) -> bytes:
    head, body, at = b"", b"", 8 + len(paths) * (NAME + 8)
    names = [p.name.encode("ascii") for p in paths]
    if len(set(names)) != len(names) or any(len(n) >= NAME for n in names):
        sys.exit("archive: a name twice, or too long")
    for name, path in sorted(zip(names, paths)):
        data = path.read_bytes()
        head += name.ljust(NAME, b"\0") + struct.pack("<II", at, len(data))
        body += data
        at += len(data)
    return b"HSTN" + struct.pack("<I", len(paths)) + head + body


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    Path(sys.argv[1]).write_bytes(pack([Path(p) for p in sys.argv[2:]]))
