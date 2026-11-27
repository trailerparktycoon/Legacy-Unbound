"""Extract the game's files from the player's Xbox disc image.

Reads an XDVDFS image (an .iso dump of the disc, either the bare game
partition or a full dump with the video partition in front) and writes
every file under --out, which the boot path maps to D:\\ (GDL_DATA). The
output is the player's own data: keep it in assets/, which git ignores.

    python tools/scripts/extract_xiso.py --iso "<orig>/Game.iso" --out assets/disc [--list]

Format, from the public XDVDFS description: 2048-byte sectors; the volume
descriptor at sector 32 of the game partition starts and ends with
"MICROSOFT*XBOX*MEDIA" and gives the root directory's sector and size. A
directory is a binary tree of 4-byte-aligned entries (left and right
offsets in dwords, start sector, size, attributes, name length, name);
entries never cross a sector, and 0xFF fills the rest of one.
"""

import argparse
import os
import struct
import sys

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"
# Where the game partition starts in the dumps people make.
PARTITIONS = (0, 0x18300000, 0x0FD90000, 0x02080000)
ATTR_DIR = 0x10
CHUNK = 1 << 20


def find_partition(f):
    for base in PARTITIONS:
        f.seek(base + 32 * SECTOR)
        if f.read(len(MAGIC)) == MAGIC:
            return base
    sys.exit("extract_xiso: no XDVDFS volume found; is this an Xbox disc image?")


def walk(f, base, sector, size, path, out):
    """Yield (path, start sector, size) for every file under a directory."""
    if size == 0:
        return
    f.seek(base + sector * SECTOR)
    table = f.read(size)
    seen = set()
    todo = [0]
    while todo:
        off = todo.pop()
        if off in seen or off + 14 > len(table):
            continue
        seen.add(off)
        left, right, start, length, attr, nlen = struct.unpack_from("<HHIIBB", table, off)
        if left == 0xFFFF and right == 0xFFFF:
            continue  # padding
        name = table[off + 14: off + 14 + nlen].decode("latin-1")
        if left:
            todo.append(left * 4)
        if right:
            todo.append(right * 4)
        if not name or name in (".", "..") or "/" in name or "\\" in name:
            continue
        sub = path + [name]
        if attr & ATTR_DIR:
            out.append(("dir", sub, 0, 0))
            walk(f, base, start, length, sub, out)
        else:
            out.append(("file", sub, start, length))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--iso", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--list", action="store_true", help="print the files, write nothing")
    a = ap.parse_args()

    with open(a.iso, "rb") as f:
        base = find_partition(f)
        f.seek(base + 32 * SECTOR + len(MAGIC))
        root, root_size = struct.unpack("<II", f.read(8))
        entries = []
        walk(f, base, root, root_size, [], entries)
        files = [e for e in entries if e[0] == "file"]
        total = sum(e[3] for e in files)
        if a.list:
            for _, p, start, length in files:
                print(f"{length:>11} {'/'.join(p)}")
            print(f"{len(files)} files, {total / 1e6:.1f} MB")
            return 0
        out = os.path.abspath(a.out)
        written = 0
        for kind, p, start, length in entries:
            dst = os.path.join(out, *p)
            if kind == "dir":
                os.makedirs(dst, exist_ok=True)
                continue
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            if os.path.exists(dst) and os.path.getsize(dst) == length:
                continue
            f.seek(base + start * SECTOR)
            with open(dst, "wb") as g:
                left = length
                while left:
                    b = f.read(min(CHUNK, left))
                    if not b:
                        sys.exit(f"extract_xiso: image ends inside {'/'.join(p)}")
                    g.write(b)
                    left -= len(b)
            written += 1
        print(f"extract_xiso: {len(files)} files ({total / 1e6:.1f} MB), {written} written to {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
