"""Writes a C file that holds another file, for the app to carry it.

    python3 tools/embed.py IN OUT.c NAME

`const unsigned char NAME[]`, ended by a 0 that `const size_t NAME_size` does
not count (Mozilla's roots, net/conn.c).
"""
import sys
from pathlib import Path


def main() -> None:
    if len(sys.argv) != 4:
        sys.exit("usage: embed.py IN OUT.c NAME")
    source, out, name = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3]
    data = source.read_bytes()
    lines = ["    " + ", ".join(map(str, data[i:i + 24])) + "," for i in range(0, len(data), 24)]
    text = [f"/* Generated from {source.name} by tools/embed.py. */", "#include <stddef.h>", "", f"const size_t {name}_size = {len(data)};",
            f"const unsigned char {name}[] = {{", *lines, "    0};", ""]
    out.write_bytes("\n".join(text).encode("ascii"))


if __name__ == "__main__":
    main()
