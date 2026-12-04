#!/usr/bin/env python3
"""Move the game's writable data into sections of its own (docs/netstate.md).

A whole-game snapshot (src/game/netstate.c) copies the decomp's .data and
.bss, and nothing of the platform layer, SDL or the C runtime beside them.
This renames those sections in the game's static libraries after they are
built, so the linker gathers them into ranges of their own:

  MSVC (COFF .lib): .data -> gdld$m, .bss -> gdlb$m. The linker merges
      every gdld$* into an image section "gdld" (and gdlb into "gdlb"),
      which netstate.c finds in its own PE headers.
  GNU (ELF .a): .data and .data.* (but .data.rel.ro*) -> gdl_data, .bss
      and .bss.* -> gdl_bss, objcopy and the section headers' name fields.
      ld places them next to .data and .bss and defines __start_gdl_data /
      __stop_gdl_data and the same for gdl_bss.

  Mach-O (arm64 macOS .a, docs/macos.md): __DATA,__data -> __gdl_data,
      __DATA,__bss and __common (clang's external zero-initialised data,
      with -fno-common) -> __gdl_bss, in the section headers in place (16-byte
      name fields, no string table). ld64 gathers each into one output
      section of __DATA, which netstate.c finds with getsectiondata.

The game's sound engine and texture manager keep state that follows the
platform's mixer and GL objects rather than the game (SIDE below): their
objects go to gdsd/gdsb (gdl_side_data, gdl_side_bss; __gdl_side_data,
__gdl_side_bss on Mach-O) instead, which a
snapshot leaves alone, as it leaves the mixer and the renderer.

The rename is in place and idempotent. Whatever writable data is left
outside (MSVC communal symbols, other ELF sections) is printed, since a
snapshot would miss it.

  gamedata_sections.py coff <lib>...
  gamedata_sections.py elf --objcopy <objcopy> <lib>...
  gamedata_sections.py macho <lib>...
"""
import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile

# Units whose data is the platform's business (docs/netstate.md, "What
# the game's state is"), by the object's file name: the sound engine
# (code/iop, code/game/audio*, the Audio* data units, dcs_ps2 and the 10 MB
# sound RAM, sTempARAMSimulation), the texture manager (mb/pb_texture*) and
# the vertex scratch (mb/pb_objregs), with their data and bss units.
SIDE = re.compile(r"^(bank|adstream|buffile|dcs|intq|mempool|audio|Audio[A-Za-z]*|sTempARAMSimulation|"
                  r"pb_texture[A-Za-z_]*|pb_objregs[A-Za-z_]*)"
                  r"([._][^\\/]*)?\.(o|obj)$")

COFF_NAMES = {
    False: {b".data": b"gdld$m", b".bss": b"gdlb$m", b"gdsd$m": b"gdld$m", b"gdsb$m": b"gdlb$m"},
    True: {b".data": b"gdsd$m", b".bss": b"gdsb$m", b"gdld$m": b"gdsd$m", b"gdlb$m": b"gdsb$m"},
}
BIGOBJ_CLASSID = bytes.fromhex("c7a1bad1eebaa94baf20faf66aa4dcb8")


def is_side(member_name):
    base = re.split(r"[\\/]", member_name)[-1]
    return bool(SIDE.match(base))


def ar_members(data):
    if data[:8] != b"!<arch>\n":
        raise SystemExit("not an archive")
    off = 8
    while off + 60 <= len(data):
        hdr = data[off:off + 60]
        name = hdr[:16].rstrip()
        size = int(hdr[48:58].decode().strip())
        yield name, off + 60, size
        off += 60 + size + (size & 1)


def member_names(data):
    """(raw name, start, size, full name) with long names looked up (both
    the MSVC "/<offset>" and the GNU "/<offset>" forms, "name/" for short)."""
    longnames = b""
    out = []
    for name, start, size in ar_members(data):
        if name == b"//":
            longnames = data[start:start + size]
        full = name
        if name[:1] == b"/" and name[1:].isdigit():
            o = int(name[1:])
            end = len(longnames)
            for stop in (b"\0", b"/\n"):
                e = longnames.find(stop, o)
                if e >= 0:
                    end = min(end, e)
            full = longnames[o:end]
        elif name.endswith(b"/") and name not in (b"/", b"//"):
            full = name[:-1]
        out.append((name, start, size, full.decode(errors="replace")))
    return out


def coff_object(buf, start, side, report):
    """Renames in buf (a bytearray) the sections of the object at start."""
    sig1, sig2 = struct.unpack_from("<HH", buf, start)
    if sig1 == 0 and sig2 == 0xFFFF:
        version, = struct.unpack_from("<H", buf, start + 4)
        if version < 2 or bytes(buf[start + 12:start + 28]) != BIGOBJ_CLASSID:
            return 0  # an import object or other anonymous object
        nsec, symptr, nsym = struct.unpack_from("<III", buf, start + 44)
        sec0, symsize = start + 56, 20
    else:
        machine, nsec16, _, symptr, nsym, optsize, _ = struct.unpack_from("<HHIIIHH", buf, start)
        if machine not in (0x8664, 0x14C, 0xAA64):
            return 0
        nsec, sec0, symsize = nsec16, start + 20 + optsize, 18
    names = COFF_NAMES[side]
    renamed = 0
    for i in range(nsec):
        h = sec0 + 40 * i
        name = bytes(buf[h:h + 8]).rstrip(b"\0")
        if name in names:
            buf[h:h + 8] = names[name].ljust(8, b"\0")
            renamed += 1
    # Communal symbols (C tentative definitions): the linker puts them in
    # .bss, outside the game's range.
    strtab = start + symptr + symsize * nsym
    i = 0
    while i < nsym:
        s = start + symptr + symsize * i
        raw = bytes(buf[s:s + 8])
        if symsize == 20:
            value, secnum, _, cls, naux = struct.unpack_from("<IiHBB", buf, s + 8)
        else:
            value, secnum, _, cls, naux = struct.unpack_from("<IhHBB", buf, s + 8)
        if cls == 2 and secnum == 0 and value > 0:
            if raw[:4] == b"\0\0\0\0":
                o, = struct.unpack_from("<I", raw, 4)
                end = buf.index(b"\0", strtab + o)
                name = bytes(buf[strtab + o:end])
            else:
                name = raw.rstrip(b"\0")
            report.append((name.decode(errors="replace"), value))
        i += 1 + naux
    return renamed


def do_coff(libs):
    for lib in libs:
        with open(lib, "rb") as f:
            buf = bytearray(f.read())
        renamed = objs = sides = 0
        commons = []
        for name, start, size, full in member_names(bytes(buf)):
            if name in (b"/", b"//", b"/<ECSYMBOLS>"):
                continue
            side = is_side(full)
            n = coff_object(buf, start, side, commons)
            if n:
                objs += 1
                sides += side
                renamed += n
        with open(lib, "wb") as f:
            f.write(buf)
        print("gamedata_sections: %s: %d sections renamed in %d objects (%d of them the sound engine's "
              "or the texture manager's)" % (lib, renamed, objs, sides))
        if commons:
            uniq = dict(commons)
            print("gamedata_sections: %d communal symbols (%d bytes) stay outside: %s" %
                  (len(uniq), sum(uniq.values()), ", ".join(sorted(uniq)[:20])))


def elf_sections(path, objdump):
    out = subprocess.run([objdump, "-h", path], capture_output=True, text=True, check=True).stdout
    names = set()
    lines = out.splitlines()
    for i, line in enumerate(lines):
        parts = line.split()
        if len(parts) >= 7 and parts[0].isdigit():
            flags = lines[i + 1] if i + 1 < len(lines) else ""
            names.add((parts[1], "READONLY" not in flags and "ALLOC" in flags))
    return names


def elf_section_names(body):
    """[(index, name field position, name, name offset)] of an ELF64 LE object."""
    shoff, = struct.unpack_from("<Q", body, 0x28)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", body, 0x3A)
    stroff, = struct.unpack_from("<Q", body, shoff + shentsize * shstrndx + 0x18)
    out = []
    for i in range(shnum):
        h = shoff + shentsize * i
        name_off, = struct.unpack_from("<I", body, h)
        end = body.index(b"\0", stroff + name_off)
        out.append((i, h, body[stroff + name_off:end].decode(errors="replace"), name_off))
    return out


def elf_target(name, side):
    """The section a writable one goes to, else None. With -fdata-sections
    each variable has its own (.data.<name>, .bss.<name>); .data.rel.ro is
    read-only once relocated."""
    data, bss = ("gdl_side_data", "gdl_side_bss") if side else ("gdl_data", "gdl_bss")
    if name in (".data", "gdl_data", "gdl_side_data") or (
            name.startswith(".data.") and not name.startswith(".data.rel.ro")):
        return data
    if name in (".bss", "gdl_bss", "gdl_side_bss") or name.startswith(".bss."):
        return bss
    return None


def elf_rename_member(path, objcopy, side):
    """One section of each kind renamed by objcopy (which puts the new
    name in the string table), then every other one of that kind pointed
    at the same name. Renaming each by objcopy would pass one argument per
    variable, past Windows' command-line limit for the data units."""
    with open(path, "rb") as f:
        body = f.read()
    first = {}
    for _, _, name, _ in elf_section_names(body):
        t = elf_target(name, side)
        if t and t not in first and name != t:
            first[t] = name
    if not first:
        return
    args = []
    for t, name in first.items():
        args += ["--rename-section", "%s=%s" % (name, t)]
    subprocess.run([objcopy] + args + [path], check=True)
    with open(path, "rb") as f:
        body = bytearray(f.read())
    names = elf_section_names(bytes(body))
    target_off = {name: off for _, _, name, off in names if name.startswith("gdl_")}
    for _, h, name, _ in names:
        t = elf_target(name, side)
        if t and t in target_off:
            struct.pack_into("<I", body, h, target_off[t])
    with open(path, "wb") as f:
        f.write(body)


def elf_rename_archive(lib, objcopy):
    """objcopy on each member, the archive written again around them.
    devkitA64's objcopy can't take the archive itself on Windows ("cannot
    create tempdir for archive copying"), and members may share a name
    (main.c.o from two folders), so they aren't extracted by name."""
    with open(lib, "rb") as f:
        data = f.read()
    out = [b"!<arch>\n"]
    sides = 0
    with tempfile.TemporaryDirectory() as tmp:
        for i, (name, start, size, full) in enumerate(member_names(data)):
            if name == b"/":
                continue  # the symbol index: ranlib makes it again
            body = data[start:start + size]
            if name != b"//" and body[:4] == b"\x7fELF":
                path = os.path.join(tmp, "m%d.o" % i)
                with open(path, "wb") as f:
                    f.write(body)
                side = is_side(full)
                sides += side
                elf_rename_member(path, objcopy, side)
                with open(path, "rb") as f:
                    body = f.read()
            hdr = bytearray(data[start - 60:start])
            hdr[48:58] = str(len(body)).ljust(10).encode()
            out.append(bytes(hdr) + body + (b"\n" if len(body) & 1 else b""))
    with open(lib, "wb") as f:
        f.write(b"".join(out))
    ranlib = objcopy.replace("objcopy", "ranlib")
    subprocess.run([ranlib, lib], check=True)
    return sides


def do_elf(objcopy, libs):
    objdump = objcopy.replace("objcopy", "objdump")
    for lib in libs:
        sides = elf_rename_archive(lib, objcopy)
        left = sorted(n for n, writable in elf_sections(lib, objdump)
                      if writable and not n.startswith((".data.rel.ro", ".init_array", ".fini_array",
                                                        ".tdata", ".tbss", "gdl_", ".text", ".rodata",
                                                        ".eh_frame", ".gcc_except", ".note", ".comment")))
        print("gamedata_sections: %s: renamed (%d objects the sound engine's or the texture manager's)"
              % (lib, sides))
        if left:
            print("gamedata_sections: writable sections left outside: %s" % ", ".join(left[:30]))


MACHO_NAMES = {
    False: {b"__data": b"__gdl_data", b"__bss": b"__gdl_bss", b"__common": b"__gdl_bss",
            b"__gdl_side_data": b"__gdl_data", b"__gdl_side_bss": b"__gdl_bss"},
    True: {b"__data": b"__gdl_side_data", b"__bss": b"__gdl_side_bss", b"__common": b"__gdl_side_bss",
           b"__gdl_data": b"__gdl_side_data", b"__gdl_bss": b"__gdl_side_bss"},
}


def bsd_members(data):
    """(name, object start, object size) of a BSD (Apple) archive: a
    "#1/<n>" name is the n bytes after the header, counted in the size."""
    for raw, start, size in ar_members(data):
        name = raw.decode(errors="replace")
        if name.startswith("#1/"):
            n = int(name[3:])
            name = data[start:start + n].rstrip(b"\0").decode(errors="replace")
            start, size = start + n, size - n
        yield name, start, size


def macho_object(buf, start, side, report):
    """Renames in buf the writable data sections of the arm64 Mach-O
    object at start; tentative definitions (commons) go to report."""
    magic, cpu, _, ftype, ncmds = struct.unpack_from("<IiiII", buf, start)
    if magic != 0xFEEDFACF or ftype != 1:   # MH_MAGIC_64, MH_OBJECT
        return 0
    names = MACHO_NAMES[side]
    renamed = 0
    lc = start + 32
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from("<II", buf, lc)
        if cmd == 0x19:   # LC_SEGMENT_64
            nsects, = struct.unpack_from("<I", buf, lc + 64)
            for k in range(nsects):
                h = lc + 72 + 80 * k
                sect = bytes(buf[h:h + 16]).rstrip(b"\0")
                seg = bytes(buf[h + 16:h + 32]).rstrip(b"\0")
                if seg == b"__DATA" and sect in names:
                    buf[h:h + 16] = names[sect].ljust(16, b"\0")
                    renamed += 1
        elif cmd == 0x2:   # LC_SYMTAB
            symoff, nsyms, stroff, _ = struct.unpack_from("<IIII", buf, lc + 8)
            for i in range(nsyms):
                e = start + symoff + 16 * i
                strx, ntype, _, _, value = struct.unpack_from("<IBBHQ", buf, e)
                if ntype & 0xE0 == 0 and ntype & 0x0E == 0 and ntype & 1 and value:
                    end = buf.index(b"\0", start + stroff + strx)
                    report.append((bytes(buf[start + stroff + strx:end]).decode(errors="replace"),
                                   value))
        lc += cmdsize
    return renamed


def do_macho(libs):
    for lib in libs:
        with open(lib, "rb") as f:
            buf = bytearray(f.read())
        renamed = objs = sides = 0
        commons = []
        for name, start, size in bsd_members(bytes(buf)):
            if name.startswith("__.SYMDEF"):
                continue
            side = is_side(name)
            n = macho_object(buf, start, side, commons)
            if n:
                objs += 1
                sides += side
                renamed += n
        with open(lib, "wb") as f:
            f.write(buf)
        print("gamedata_sections: %s: %d sections renamed in %d objects (%d of them the sound engine's "
              "or the texture manager's)" % (lib, renamed, objs, sides))
        if commons:
            uniq = dict(commons)
            print("gamedata_sections: %d common symbols (%d bytes) stay outside: %s" %
                  (len(uniq), sum(uniq.values()), ", ".join(sorted(uniq)[:20])))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("kind", choices=["coff", "elf", "macho"])
    ap.add_argument("--objcopy")
    ap.add_argument("libs", nargs="+")
    a = ap.parse_args()
    if a.kind == "coff":
        do_coff(a.libs)
    elif a.kind == "macho":
        do_macho(a.libs)
    else:
        if not a.objcopy:
            raise SystemExit("elf needs --objcopy")
        do_elf(a.objcopy, a.libs)


if __name__ == "__main__":
    sys.exit(main())
