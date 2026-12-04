#!/usr/bin/env python3
"""Turn the thread sanitizer's read hooks into no-ops (GDL_WRITE_TRACK).

The write tracker (src/game/netstate_track.c) needs only the stores GCC's
-fsanitize=thread instruments; it instruments every load too, and GCC has
no switch to leave them out. Each load's call costs as much as a store's
and does nothing. This rewrites a built AArch64 static library in place:
every BL to a __tsan_read* or __tsan_unaligned_read* hook becomes a NOP
(a tail call's B a RET) and its relocation R_AARCH64_NONE. Stores, and everything else, stay as
compiled. Idempotent; the library keeps its size.

  tsan_strip_reads.py <lib.a>...
"""
import struct
import sys

NOP = struct.pack("<I", 0xD503201F)
RET = struct.pack("<I", 0xD65F03C0)  # a tail call (B) to a hook that does nothing returns
R_AARCH64_NONE, R_AARCH64_JUMP26, R_AARCH64_CALL26 = 0, 282, 283
EM_AARCH64 = 183


def is_read_hook(name):
    return name.startswith(b"__tsan_read") or name.startswith(b"__tsan_unaligned_read")


def patch_elf(buf, base):
    """Patch the ELF object at buf[base:]. Returns (calls turned off, kept)."""
    if buf[base:base + 4] != b"\x7fELF" or buf[base + 4] != 2 or buf[base + 5] != 1:
        return 0, 0
    if struct.unpack_from("<H", buf, base + 18)[0] != EM_AARCH64:
        return 0, 0
    shoff = struct.unpack_from("<Q", buf, base + 0x28)[0]
    shentsize, shnum = struct.unpack_from("<HH", buf, base + 0x3A)
    secs = []
    for i in range(shnum):
        o = base + shoff + i * shentsize
        name, typ, flags, addr, off, size, link, info, align, entsize = struct.unpack_from("<IIQQQQIIQQ", buf, o)
        secs.append((typ, off, size, link, info, entsize))
    off_n = kept = 0
    for typ, off, size, link, info, entsize in secs:
        if typ != 4 or not entsize:  # SHT_RELA
            continue
        symtab = secs[link]
        strtab = secs[symtab[3]]
        target = secs[info]
        for k in range(size // entsize):
            ro = base + off + k * entsize
            r_off, r_info, r_add = struct.unpack_from("<QQq", buf, ro)
            rtype, rsym = r_info & 0xFFFFFFFF, r_info >> 32
            if rtype not in (R_AARCH64_CALL26, R_AARCH64_JUMP26):
                continue
            so = base + symtab[1] + rsym * symtab[5]
            st_name = struct.unpack_from("<I", buf, so)[0]
            no = base + strtab[1] + st_name
            name = bytes(buf[no:buf.index(b"\0", no)])
            if not name.startswith(b"__tsan_"):
                continue
            if not is_read_hook(name):
                kept += 1
                continue
            io = base + target[1] + r_off
            buf[io:io + 4] = NOP if rtype == R_AARCH64_CALL26 else RET
            struct.pack_into("<Q", buf, ro + 8, (rsym << 32) | R_AARCH64_NONE)
            off_n += 1
    return off_n, kept


def patch_archive(path):
    buf = bytearray(open(path, "rb").read())
    if buf[:8] != b"!<arch>\n":
        sys.exit("tsan_strip_reads: %s isn't an archive" % path)
    pos, total, kept = 8, 0, 0
    while pos + 60 <= len(buf):
        size = int(buf[pos + 48:pos + 58].decode().strip())
        n, k = patch_elf(buf, pos + 60)
        total += n
        kept += k
        pos += 60 + size + (size & 1)
    open(path, "wb").write(buf)
    print("tsan_strip_reads: %s: %d read hook calls turned off, %d store hook calls kept" % (path, total, kept))


if __name__ == "__main__":
    for p in sys.argv[1:]:
        patch_archive(p)
