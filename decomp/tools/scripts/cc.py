"""Compile one C unit with cl.exe, run objfix.py on it, then move its .bss
into .data's zero fill.

The XDK linker merged uninitialised data into .data, after all initialised
data and in link order. A stock linker keeps .bss as its own output section
(and /MERGE:.bss=.data puts it first), so this renames the object's .bss
section to `.data$zz` (splits.BSS_OBJ_SECTION): the linker groups it after
every plain .data contribution, in command-line order, which is where
split.py's asm .bss units go too. Communal variables (C's `int x[N];` with no
initialiser) are not in any section; the linker allocates them after
everything else, so a unit that owns a .bss range defines its uninitialised
globals with an explicit `= {0}` or as `static` (docs/build.md).

    python tools/scripts/cc.py [--text-size=0xN] [--unit=UNIT] CL.EXE [cl arguments...] /Foout.obj in.c

With --text-size, the padding cl adds after the unit's last function is cut
so its .text comes to that size (configure.py passes the unit's .text range).
With --unit, objfix.py drops this object's copies of functions symbols.txt
places outside the unit, which another unit already defines.
"""

import os
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import splits as sp  # noqa: E402


def rename_bss(path):
    with open(path, "rb") as f:
        b = bytearray(f.read())
    nsec, = struct.unpack_from("<H", b, 2)
    opt, = struct.unpack_from("<H", b, 16)
    changed = False
    for i in range(nsec):
        o = 20 + opt + 40 * i
        name = b[o:o + 8].rstrip(bytes(1))
        if name == sp.BSS.encode():
            b[o:o + 8] = sp.BSS_OBJ_SECTION.encode().ljust(8, bytes(1))
            changed = True
        elif name.startswith(b".xdata"):
            # /GX tables: the XDK link merged .xdata into .rdata, in its x group.
            b[o:o + 8] = (b".rdata" + name[6:]).ljust(8, bytes(1))
            changed = True
    if changed:
        with open(path, "wb") as f:
            f.write(b)


def trim_text(path, size):
    """Cut the padding cl puts after a unit's last function, so the unit's
    .text is `size` bytes (its splits.txt range) and the next unit can start
    unaligned, as it did in the original link."""
    with open(path, "rb") as f:
        b = bytearray(f.read())
    nsec, = struct.unpack_from("<H", b, 2)
    opt, = struct.unpack_from("<H", b, 16)
    end, last = 0, None
    for i in range(nsec):
        o = 20 + opt + 40 * i
        if b[o:o + 8].rstrip(bytes(1)) != b".text":
            continue
        raw, = struct.unpack_from("<I", b, o + 16)
        code = (struct.unpack_from("<I", b, o + 36)[0] >> 20) & 0xF
        al = 1 << (code - 1) if code else 16
        end = (end + al - 1) // al * al + raw
        last = i
    excess = end - size
    if last is None or excess <= 0:
        return
    o = 20 + opt + 40 * last
    raw, ptr, rptr = struct.unpack_from("<III", b, o + 16)
    nrel, = struct.unpack_from("<H", b, o + 32)
    keep = raw - excess
    tail = b[ptr + keep:ptr + raw]
    if keep <= 0 or any(c not in (0xCC, 0x90) for c in tail) or any(
            struct.unpack_from("<I", b, rptr + 10 * k)[0] + 4 > keep for k in range(nrel)):
        sys.exit(f"cc.py: {path}: .text is {end:#x} bytes, the unit {size:#x}, "
                 "and the excess isn't padding")
    struct.pack_into("<I", b, o + 16, keep)
    # The section's symbol carries its length in an aux record; keep it in step.
    symptr, nsym = struct.unpack_from("<II", b, 8)
    k = 0
    while k < nsym:
        e = symptr + 18 * k
        sec, = struct.unpack_from("<h", b, e + 12)
        cls, naux = b[e + 16], b[e + 17]
        if cls == 3 and sec == last + 1 and naux and b[e:e + 5] == b".text":
            struct.pack_into("<I", b, e + 18, keep)
        k += 1 + naux
    with open(path, "wb") as f:
        f.write(b)


def elsewhere(unit):
    """symbols.txt names that lie outside the unit's ranges: another unit
    (asm or C) defines them, so this object's copies are dropped."""
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    cfg = os.path.join(root, "config", "xbox")
    mine = [r for u in sp.load_splits(os.path.join(cfg, "splits.txt")) if u.name == unit
            for r in u.ranges]
    out = set()
    with open(os.path.join(cfg, "symbols.txt"), encoding="utf-8") as f:
        for line in f:
            m = sp.SYMBOL_RE.match(line)
            if m and "type:function" in line:
                va = int(m.group(2), 16)
                if not any(r.start <= va < r.end for r in mine):
                    out.add(m.group(1))
    return frozenset(out)


def fit_start_alignment(path, unit):
    """Lower the alignment of the unit's first .bss, .data and .rdata section
    to what its splits.txt start allows. cl aligns a .bss holding an array
    to 8, but the original object may have started 4 bytes off that
    (worldcol.c at 0x1382E4): the original layout inside the section is the
    same, only where the linker may put the section differs."""
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ranges = {r.section: r for u in sp.load_splits(os.path.join(root, "config", "xbox", "splits.txt"))
              if u.name == unit for r in u.ranges}
    names = {sp.BSS: sp.BSS_OBJ_SECTION, ".data": ".data", ".rdata": ".rdata"}
    with open(path, "rb") as f:
        b = bytearray(f.read())
    nsec, = struct.unpack_from("<H", b, 2)
    opt, = struct.unpack_from("<H", b, 16)
    changed = False
    for sec, objname in names.items():
        r = ranges.get(sec)
        if r is None:
            continue
        room = min(r.start & -r.start, 8192)
        if sec == sp.BSS:
            # The linker aligns the start of the whole .data$zz group to its
            # widest member; .data's raw end (0x132AB8) is only 8-aligned.
            room = min(room, 8)
        for i in range(nsec):
            o = 20 + opt + 40 * i
            if b[o:o + 8].rstrip(bytes(1)) != objname.encode():
                continue
            flags, = struct.unpack_from("<I", b, o + 36)
            code = (flags >> 20) & 0xF
            al = 1 << (code - 1) if code else 16
            if al > room:
                code = room.bit_length()  # 1 -> 1 (1 byte), 4 -> 3 (4 bytes), ...
                struct.pack_into("<I", b, o + 36, flags & ~0x00F00000 | code << 20)
                changed = True
            break  # only the first: later ones keep the padding before them
    if changed:
        with open(path, "wb") as f:
            f.write(b)


def publish_statics(path, names):
    """Make the listed `static` symbols external. The compiler saw `static`
    (and scheduled stores as for a variable nothing else can alias, which is
    what the original code was compiled from), but asm in other units still
    reaches the variable by name. Names are C names (`blit_lastflags`) or
    COFF names; a C++ static's decorated name starts `?name@`."""
    with open(path, "rb") as f:
        b = bytearray(f.read())
    symptr, nsym = struct.unpack_from("<II", b, 8)
    strtab = symptr + 18 * nsym
    want = set(names)
    done, k = set(), 0
    while k < nsym:
        e = symptr + 18 * k
        raw = b[e:e + 8]
        if raw[:4] == bytes(4):
            off, = struct.unpack_from("<I", raw, 4)
            name = b[strtab + off:b.index(0, strtab + off)].decode("latin1")
        else:
            name = raw.rstrip(bytes(1)).decode("latin1")
        sec, = struct.unpack_from("<h", b, e + 12)
        cls, naux = b[e + 16], b[e + 17]
        c = name[1:] if name.startswith("_") else name.split("@")[0].lstrip("?")
        hit = name in want and name or c in want and c
        if cls == 3 and sec > 0 and hit and not name.startswith("."):
            b[e + 16] = 2
            done.add(hit)
        k += 1 + naux
    if want - done:
        sys.exit(f"cc.py: {path}: no static {', '.join(sorted(want - done))} to make external")
    with open(path, "wb") as f:
        f.write(b)


def unit_statics(unit):
    """statics.txt: `unit: name name ...`, static symbols to make external."""
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    path = os.path.join(root, "config", "xbox", "statics.txt")
    out = []
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            for line in f:
                line = line.split("#")[0].strip()
                u, _, names = line.partition(":")
                if u.strip() == unit:
                    out += names.split()
    return out


def alias_targets():
    """{second name: first name} for addresses symbols.txt names twice. C
    can't define a C++ name such as ??1gcontrolpad@@QAE@XZ inside a C unit,
    so a reference to it goes to the first name at its address instead."""
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    path = os.path.join(root, "config", "xbox", "symbols.txt")
    first = sp.load_symbols(path)
    out = {n: first[va] for va, names in sp.load_aliases(path).items() for n in names}
    # One chain can still call an address `lbl_XXXXXXXX` after another named it:
    # asm then defines only the name, so the placeholder goes to it as well.
    named = {n for names in sp.load_aliases(path).values() for n in names} | set(first.values())
    for va, n in first.items():
        lbl = f"_lbl_{va:08X}"
        if n != lbl and lbl not in named:
            out[lbl] = n
    return out


def main():
    args = sys.argv[1:]
    text_size, unit = None, None
    while args and args[0].startswith("--"):
        k, _, v = args.pop(0).partition("=")
        if k == "--text-size":
            text_size = int(v, 16) if v else None
        elif k == "--unit":
            unit = v or None
    if not args:
        sys.exit(__doc__)
    p = subprocess.run(args)
    if p.returncode:
        return p.returncode
    outs = [a[3:] for a in args if a[:3].lower() in ("/fo", "-fo")]
    if not outs:
        sys.exit("cc.py: no /Fo output given")
    statics = unit_statics(unit) if unit else []
    if statics:
        publish_statics(outs[-1], statics)  # before objfix, which drops unused statics
    import objfix
    objfix.fix_file(outs[-1], imports=elsewhere(unit) if unit else frozenset(),
                    rename=alias_targets())
    rename_bss(outs[-1])
    if unit:
        fit_start_alignment(outs[-1], unit)
    if text_size:
        trim_text(outs[-1], text_size)
    return 0


if __name__ == "__main__":
    sys.exit(main())
