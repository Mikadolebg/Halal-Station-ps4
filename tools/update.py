"""Describes a version of the app piece by piece, for the console to update
itself without downloading the package again (update/manifest.h).

    python3 tools/update.py manifest OUT NAME=FILE...
    python3 tools/update.py pack OUT NAME=FILE...
    python3 tools/update.py compare OLD NEW

manifest writes what the version is made of: the package carries it, and a
release has it as Halal-Station.manifest. pack writes the pieces themselves, one
after the other, each of them once: Halal-Station.update. The console asks the
release for the only stretches it lacks. compare says how much an update
from a manifest to another downloads.

A file is cut where its content says so, not every so many bytes: when
something is added in the middle, the pieces after it stay the same ones, a
little further. A text is cut at the end of some of its lines, anything else
after a pair of bytes that comes by chance every 64 KB.
"""
import hashlib
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# The oldest package that can start this version (common/paths.h, update/
# install.h): a later number asks everyone to install the package by hand.
PACKAGE = 93

MARK = b"\x5a\xa5"
LEAST, MOST = 32 << 10, 512 << 10  # bytes in a piece; the console holds one of 1 MB
LINES = 256                        # one line in that many ends a piece


def version() -> tuple[str, int]:
    """"0.9.3" and 93, what versions are compared by."""
    text = (ROOT / "VERSION").read_text(encoding="ascii").strip()
    parts = text.split(".")
    if len(parts) != 3 or not all(p.isdigit() and len(p) == 1 for p in parts):
        sys.exit(f"VERSION: {text!r} is not three digits, as 0.9.3")
    return text, int("".join(parts))


def is_text(data: bytes) -> bool:
    try:
        data.decode("utf-8")
    except UnicodeDecodeError:
        return False
    return b"\0" not in data


def cuts(data: bytes) -> list[int]:
    """Where the pieces end."""
    ends, start = [], 0
    if is_text(data):
        at = 0
        for line in data.splitlines(keepends=True):
            at += len(line)
            if at - start >= MOST or (at - start >= LEAST and zlib.crc32(line) % LINES == 0):
                ends.append(at)
                start = at
    else:
        while start < len(data):
            at = data.find(MARK, start + LEAST, start + MOST)
            start = at + len(MARK) if at >= 0 else min(start + MOST, len(data))
            ends.append(start)
    return ends if ends and ends[-1] == len(data) else ends + [len(data)]


def pieces(files: dict[str, bytes]) -> tuple[dict[str, list], list[bytes], int]:
    """name -> [(size, place in the pack, SHA-256)], the pack's pieces, and
    its size."""
    places, pack, size, out = {}, [], 0, {}
    for name, data in files.items():
        out[name], start = [], 0
        for end in cuts(data) if data else []:
            piece = data[start:end]
            sha = hashlib.sha256(piece).hexdigest()
            if sha not in places:
                places[sha] = size
                pack.append(piece)
                size += len(piece)
            out[name].append((len(piece), places[sha], sha))
            start = end
    return out, pack, size


def manifest(files: dict[str, bytes]) -> str:
    text, build = version()
    parts, _, size = pieces(files)
    lines = ["halal-station-update 1", f"version {text}", f"build {build}", f"package {PACKAGE}", f"pack {size}"]
    for name, data in files.items():
        lines.append(f"file {name} {len(data)} {hashlib.sha256(data).hexdigest()}")
        lines += [f"{n} {at} {sha}" for n, at, sha in parts[name]]
    return "\n".join(lines + ["end", ""])


def read(path: str) -> dict[str, int]:
    """The pieces of a manifest: SHA-256 -> size."""
    rows = [line.split() for line in Path(path).read_text(encoding="ascii").splitlines()]
    return {row[2]: int(row[0]) for row in rows if len(row) == 3 and row[0].isdigit()}


def main() -> None:
    if len(sys.argv) == 4 and sys.argv[1] == "compare":
        old, new = read(sys.argv[2]), read(sys.argv[3])
        missing = [size for sha, size in new.items() if sha not in old]
        print(f"{len(new)} pieces, {len(missing)} to download: {sum(missing) / 1e6:.2f} MB of {sum(new.values()) / 1e6:.1f}")
        return
    if len(sys.argv) < 4 or sys.argv[1] not in ("manifest", "pack"):
        sys.exit("usage: update.py manifest|pack OUT NAME=FILE... | compare OLD NEW")
    files = {name: Path(path).read_bytes() for name, path in (arg.split("=", 1) for arg in sys.argv[3:])}
    if sys.argv[1] == "manifest":
        Path(sys.argv[2]).write_bytes(manifest(files).encode("ascii"))
    else:
        with open(sys.argv[2], "wb") as out:
            for piece in pieces(files)[1]:
                out.write(piece)


if __name__ == "__main__":
    main()
