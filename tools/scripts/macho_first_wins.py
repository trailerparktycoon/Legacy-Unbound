#!/usr/bin/env python3
"""The GNU linker's --allow-multiple-definition for a Mach-O archive
(arm64 macOS, docs/macos.md).

The decomp's units define some names more than once (a function split
over several units, each with a copy of a helper: adstream's
adsAssignVoices, vsprintf's cvt). The Switch, Linux and Windows links
take the first definition in link order and drop the rest. Apple's
linker has no such option and stops on a duplicate, so this marks every
definition after the first one of each name weak (N_WEAK_DEF): the first
stays strong and wins, and every reference, the later units' own
included (arm64 Mach-O relocations name the symbol), binds to it, as on
ELF. The order is the archive's, which is the order -force_load reads it.

The change is in place and idempotent (a first definition already weak is
left weak).

  macho_first_wins.py <lib>...
"""
import struct
import sys

from gamedata_sections import bsd_members

N_STAB, N_TYPE, N_EXT, N_SECT = 0xE0, 0x0E, 0x01, 0x0E
N_WEAK_DEF = 0x0080


def symbols(buf, start):
    """[(name, nlist offset)] of the external definitions in the arm64
    Mach-O object at start."""
    magic, _, _, ftype, ncmds = struct.unpack_from("<IiiII", buf, start)
    if magic != 0xFEEDFACF or ftype != 1:   # MH_MAGIC_64, MH_OBJECT
        return []
    out = []
    lc = start + 32
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from("<II", buf, lc)
        if cmd == 0x2:   # LC_SYMTAB
            symoff, nsyms, stroff, _ = struct.unpack_from("<IIII", buf, lc + 8)
            for i in range(nsyms):
                e = start + symoff + 16 * i
                strx, ntype = struct.unpack_from("<IB", buf, e)
                if ntype & N_STAB or ntype & N_TYPE != N_SECT or not ntype & N_EXT:
                    continue
                end = buf.index(b"\0", start + stroff + strx)
                out.append((bytes(buf[start + stroff + strx:end]), e))
        lc += cmdsize
    return out


def first_wins(lib):
    with open(lib, "rb") as f:
        buf = bytearray(f.read())
    seen = {}
    weakened = 0
    for name, start, _ in bsd_members(bytes(buf)):
        if name.startswith("__.SYMDEF"):
            continue
        for sym, e in symbols(buf, start):
            if sym not in seen:
                seen[sym] = name
                continue
            desc, = struct.unpack_from("<H", buf, e + 6)
            if not desc & N_WEAK_DEF:
                struct.pack_into("<H", buf, e + 6, desc | N_WEAK_DEF)
                weakened += 1
    with open(lib, "wb") as f:
        f.write(buf)
    print("macho_first_wins: %s: %d later definitions made weak, the first of each name wins"
          % (lib, weakened))


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    for lib in sys.argv[1:]:
        first_wins(lib)


if __name__ == "__main__":
    sys.exit(main())
