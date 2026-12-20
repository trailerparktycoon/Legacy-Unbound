#!/usr/bin/env python3
"""Build gdl.canon into the program it describes (docs/livecopy.md, "The
table built in"), so an updater that installs only gdl.exe or gdl carries
it: the 0.9.7 launcher and Linux updater install a fixed list of files
that has no gdl.canon.

    python tools/scripts/canon_embed.py add <program> <gdl.canon>
    python tools/scripts/canon_embed.py get <program> [-o FILE]
    python tools/scripts/canon_embed.py --self-test

`add` appends the table after the program's last byte, then a 24-byte
trailer: b"GDLCANON", the table's length (64 bits), its CRC-32 and the
trailer's version (1), little-endian. A table added before is replaced.
Nothing before the old end moves: a PE's sections, headers, CodeView
record (the PDB GUID and age) and size of image, an ELF's segments and
GNU build-id note, stay as they were, so the table still matches the
program (canon.c checks the build id). Bytes past a PE's last section (an
overlay) and past an ELF's last section header are never loaded.

Run it after the last step that rewrites the program (link, strip):
`strip` and `objcopy` drop what is past the ELF's end, so
package_linux.py adds the table again after `cmake --install --strip`.

The game reads the table from gdl.canon beside it when there is one, and
from the program's own bytes when not (src/game/canon.c, table_bytes).
"""

import argparse
import os
import struct
import sys
import tempfile
import zlib

MAGIC = b"GDLCANON"
TRAILER = 24
VERSION = 1


class EmbedError(Exception):
    pass


def split(data):
    """(program bytes, table bytes or None) of a program's bytes."""
    if len(data) >= TRAILER and data[-TRAILER:-TRAILER + 8] == MAGIC:
        n, crc, ver = struct.unpack_from("<QII", data, len(data) - TRAILER + 8)
        if ver != VERSION or n > len(data) - TRAILER:
            raise EmbedError("a GDLCANON trailer of another version (%d) or length" % ver)
        table = data[len(data) - TRAILER - n:len(data) - TRAILER]
        if zlib.crc32(table) & 0xFFFFFFFF != crc:
            raise EmbedError("the built-in table's CRC doesn't match: add it again")
        return data[:len(data) - TRAILER - n], table
    return data, None


def join(program, table):
    return program + table + MAGIC + struct.pack("<QII", len(table), zlib.crc32(table) & 0xFFFFFFFF, VERSION)


def table_of(path):
    """The table built into the program at path, or None."""
    with open(path, "rb") as f:
        return split(f.read())[1]


def program_of(path):
    """The program at path without a built-in table."""
    with open(path, "rb") as f:
        return split(f.read())[0]


def check_untouched(before, after):
    """The bytes the loader and the build id see are the same."""
    if after[:len(before)] != before:
        raise EmbedError("adding the table changed the program's own bytes")
    if before[:2] == b"MZ":
        e = struct.unpack_from("<I", before, 0x3C)[0]
        if before[e:e + 4] != b"PE\0\0":
            raise EmbedError("not a PE")
        nsec, opt = struct.unpack_from("<H", before, e + 6)[0], struct.unpack_from("<H", before, e + 20)[0]
        end = 0
        for i in range(nsec):
            raw_size, raw_ptr = struct.unpack_from("<II", before, e + 24 + opt + 40 * i + 16)
            end = max(end, raw_ptr + raw_size)
        if end > len(before):
            raise EmbedError("a section past the file's end")
    elif before[:4] == b"\x7fELF":
        if before[4] != 2:
            raise EmbedError("not a 64-bit ELF")
        phoff, shoff = struct.unpack_from("<QQ", before, 0x20)
        phentsize, phnum, shentsize, shnum = struct.unpack_from("<HHHH", before, 0x36)
        for i in range(phnum):
            typ, _fl, off, _va, _pa, filesz = struct.unpack_from("<IIQQQQ", before, phoff + i * phentsize)
            if typ == 1 and off + filesz > len(before):
                raise EmbedError("a loaded segment past the file's end")


def add(program_path, table_path):
    with open(table_path, "rb") as f:
        table = f.read()
    if not table.startswith(b"canon 2\n"):
        raise EmbedError("%s isn't a canon 2 table" % table_path)
    with open(program_path, "rb") as f:
        prog, _old = split(f.read())
    out = join(prog, table)
    check_untouched(prog, out)
    tmp = program_path + ".canon-tmp"
    with open(tmp, "wb") as f:
        f.write(out)
    try:
        st = os.stat(program_path)
        os.chmod(tmp, st.st_mode)
    except OSError:
        pass
    os.replace(tmp, program_path)
    return len(table)


def self_test():
    table = b"canon 2\nanchor 1000\nbuild 00\nD 1000 4 0123456789abcdef\n"
    with tempfile.TemporaryDirectory() as d:
        pe = bytearray(0x400)
        pe[0:2] = b"MZ"
        struct.pack_into("<I", pe, 0x3C, 0x80)
        pe[0x80:0x84] = b"PE\0\0"
        struct.pack_into("<HH", pe, 0x86, 1, 0)  # one section, no optional header
        struct.pack_into("<II", pe, 0x80 + 24 + 16, 0x200, 0x200)
        p, t = os.path.join(d, "gdl.exe"), os.path.join(d, "gdl.canon")
        with open(p, "wb") as f:
            f.write(bytes(pe))
        with open(t, "wb") as f:
            f.write(table)
        add(p, t)
        assert table_of(p) == table and program_of(p) == bytes(pe)
        add(p, t)  # again: replaced, not stacked
        with open(p, "rb") as f:
            assert len(f.read()) == len(pe) + len(table) + TRAILER
        with open(p, "r+b") as f:  # a damaged table is refused
            f.seek(len(pe) + 3)
            f.write(b"X")
        try:
            table_of(p)
            raise AssertionError("a damaged table was taken")
        except EmbedError:
            pass
        with open(p, "wb") as f:
            f.write(bytes(pe))
        assert table_of(p) is None
        try:
            with open(t, "wb") as f:
                f.write(b"not a table")
            add(p, t)
            raise AssertionError("a file that isn't a table was added")
        except EmbedError:
            pass
    print("canon_embed self-test: ok")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("cmd", nargs="?", choices=("add", "get"))
    ap.add_argument("program", nargs="?")
    ap.add_argument("table", nargs="?")
    ap.add_argument("-o", "--out")
    a = ap.parse_args()
    if a.self_test:
        self_test()
        return 0
    try:
        if a.cmd == "add" and a.program and a.table:
            n = add(a.program, a.table)
            print("canon_embed: %s carries its table (%d bytes)" % (a.program, n))
            return 0
        if a.cmd == "get" and a.program:
            t = table_of(a.program)
            if t is None:
                print("canon_embed: %s carries no table" % a.program, file=sys.stderr)
                return 1
            if a.out:
                with open(a.out, "wb") as f:
                    f.write(t)
            else:
                sys.stdout.write(t.decode("ascii", "replace"))
            return 0
    except (OSError, EmbedError) as e:
        print("canon_embed: %s" % e, file=sys.stderr)
        return 1
    ap.print_usage()
    return 2


if __name__ == "__main__":
    sys.exit(main())
