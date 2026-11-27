"""Compile a C file and compare its functions with default.xbe, by bytes.

    python tools/scripts/fncmp.py asm NAME...         target disassembly
    python tools/scripts/fncmp.py cmp FILE.c [-v]     compile, then compare

`cmp` compiles FILE.c with the build's flags (configure.py CFLAGS) into
build/fncmp/, reads the object's functions and relocations, and checks each
function against the XBE bytes at its address from config/xbox/symbols.txt.
A relocation must resolve, through symbols.txt, to the address the original
code uses; a symbol symbols.txt does not know is reported and its field is
compared as unknown. This is the function-level gate until relocated asm
units let objdiff do it (docs/build.md). With -v, or on a mismatch, it
prints both disassemblies side by side.
"""

import argparse
import os
import re
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import objfix  # noqa: E402
import splits as sp  # noqa: E402
from xbe import Xbe  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, ROOT)
import configure  # noqa: E402

SYMBOLS = os.path.join(ROOT, "config", "xbox", "symbols.txt")
SIZE_RE = re.compile(r"\bsize:0x([0-9A-Fa-f]+)")

REL_DIR32 = 0x06
REL_REL32 = 0x14


def load_symbols():
    """name -> (va, size); va -> name."""
    by_name, by_va = {}, {}
    with open(SYMBOLS, encoding="utf-8") as f:
        for line in f:
            m = sp.SYMBOL_RE.match(line)
            if not m:
                continue
            va = int(m.group(2), 16)
            s = SIZE_RE.search(line)
            by_name.setdefault(m.group(1), (va, int(s.group(1), 16) if s else 0))
            by_va.setdefault(va, m.group(1))
    return by_name, by_va


class Obj:
    """The parts of an i386 COFF object fncmp needs."""

    def __init__(self, path):
        b = open(path, "rb").read()
        _, nsec, _, symoff, nsym, opt, _ = struct.unpack_from("<HHIIIHH", b, 0)
        strtab = symoff + nsym * 18
        self.sections = []
        for i in range(nsec):
            o = 20 + opt + i * 40
            name = b[o:o + 8].rstrip(b"\0").decode("latin1")
            size, raw, relo, _, nrel, _, flags = struct.unpack_from("<IIIIHHI", b, o + 16)
            relocs = [struct.unpack_from("<IIH", b, relo + k * 10) for k in range(nrel)]
            data = b[raw:raw + size] if raw else bytes(size)
            self.sections.append((name, data, relocs, flags))
        self.symbols = []   # index -> (name, value, section number, type, class)
        i = 0
        while i < nsym:
            o = symoff + i * 18
            if b[o:o + 4] == b"\0\0\0\0":
                p = strtab + struct.unpack_from("<I", b, o + 4)[0]
                name = b[p:b.index(b"\0", p)].decode("latin1")
            else:
                name = b[o:o + 8].rstrip(b"\0").decode("latin1")
            value, sec, typ, cls, aux = struct.unpack_from("<IhHBB", b, o + 8)
            self.symbols.append((name, value, sec, typ, cls))
            for _ in range(aux):
                self.symbols.append(None)
            i += 1 + aux

    def functions(self):
        """[(name, section index, offset, size)]: external functions in code sections."""
        out = []
        for s in self.symbols:
            if s and s[2] > 0 and s[3] == 0x20 and s[4] in (2, 3):
                name, data, _, flags = self.sections[s[2] - 1]
                if flags & 0x20:
                    out.append((s[0], s[2] - 1, s[1]))
        res = []
        for name, si, off in out:
            ends = [o for n, i, o in out if i == si and o > off] + [len(self.sections[si][1])]
            res.append((name, si, off, min(ends) - off))
        return res


def compile_c(src, out, flags=None, quiet=False, key=None, inc=()):
    """Compile src to out with the build's flags, or with `flags` in place of
    configure.CFLAGS (the unit's cflags.txt extras are added either way: `key`
    names the unit when src is a copy of it). `inc` adds include directories
    before the build's."""
    cl = configure.find_tool(None, "GDL_CL", os.path.join(ROOT, "tools", "msvc7.0", "Bin", "CL.EXE"))
    if not cl:
        sys.exit("fncmp: no cl.exe; run python tools/scripts/fetch_toolchain.py")
    inc = list(inc) + [os.path.join(ROOT, "include"), os.path.join(os.path.dirname(os.path.dirname(cl)), "Include")]
    # The unit's extra flags from cflags.txt (/GX), keyed by its path in the repo.
    rel = key or os.path.relpath(os.path.abspath(src), ROOT).replace("\\", "/")
    extra = configure.read_flags(os.path.join(ROOT, configure.CONFIG, "cflags.txt")).get(rel, "")
    cmd = [cl] + (flags if flags is not None else configure.CFLAGS).split() + extra.split() + [f"/I{p}" for p in inc] + [f"/Fo{out}", src]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        if quiet:
            return r.stdout + r.stderr
        sys.exit("fncmp: compile failed\n" + r.stdout + r.stderr)
    objfix.fix_file(out)  # as the build does: no dead statics, literals from .rdata


def disasm(code, va, names):
    import capstone
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    out = []
    for ins in md.disasm(code, va):
        text = f"{ins.mnemonic} {ins.op_str}".strip()
        for m in re.findall(r"0x[0-9a-f]+", text):
            n = names(int(m, 16))
            if n:
                text = text.replace(m, n, 1)
        out.append((ins.address, ins.bytes.hex(), text))
    return out


def cmd_asm(args, x, by_name, by_va):
    for name in args.names:
        va, size = by_name.get(name) or by_name.get("_" + name) or (None, 0)
        if va is None:
            sys.exit(f"fncmp: no symbol {name}")
        s = x.section_at(va)
        code = s.data[va - s.vaddr: va - s.vaddr + size]
        print(f"{name} @ {va:#x} size {size:#x}")
        for a, hx, t in disasm(code, va, by_va.get):
            print(f"  {a:08x}  {hx:<20} {t}")


def lookup_name(by_name, n):
    # symbols.txt names file statics without the C underscore.
    if n not in by_name and n.startswith("_") and n[1:] in by_name:
        return n[1:]
    return n


def compare(obj, x, by_name):
    """Check each of obj's functions against the XBE. Yields dicts: name, va
    (None if symbols.txt lacks it), size, tsize, same, masked, notes, data
    (relocations resolved) and want (the original bytes)."""
    for name, si, off, size in obj.functions():
        name = lookup_name(by_name, name)
        if name not in by_name:
            yield dict(name=name, va=None)
            continue
        va, tsize = by_name[name]
        data = bytearray(obj.sections[si][1][off:off + size])
        s = x.section_at(va)
        # The object's size includes the compiler's nop padding up to the
        # next function, which the original has too.
        want = s.data[va - s.vaddr: va - s.vaddr + max(len(data), tsize)]
        mask = set()
        notes = []
        for roff, sym, typ in obj.sections[si][2]:
            if not off <= roff < off + size:
                continue
            p = roff - off
            sname = lookup_name(by_name, obj.symbols[sym][0])
            target = by_name[sname][0] if sname in by_name else None
            ssec, sval = obj.symbols[sym][2], obj.symbols[sym][1]
            if target is None and ssec - 1 == si and off <= sval < off + size:
                target = va + sval - off  # a label in this function: a switch table entry
            lbl = re.fullmatch(r"_lbl_([0-9A-Fa-f]{8})", sname)
            if target is None and lbl:
                target = int(lbl.group(1), 16)  # the asm units define these by address
            addend = struct.unpack_from("<i", data, p)[0]
            if target is None:
                mask.update(range(p, p + 4))
                notes.append(f"unresolved {sname}")
                continue
            if typ == REL_DIR32:
                v = target + addend
            elif typ == REL_REL32:
                v = target + addend - (va + p + 4)
            else:
                mask.update(range(p, p + 4))
                notes.append(f"reloc type {typ:#x} on {sname}")
                continue
            struct.pack_into("<I", data, p, v & 0xFFFFFFFF)
        same = len(data) >= tsize and all(i in mask or data[i] == want[i] for i in range(len(data)))
        yield dict(name=name, va=va, size=len(data), tsize=tsize, same=same, masked=bool(mask),
                   notes=sorted(set(notes)), data=bytes(data), want=bytes(want))


def listings(r, by_va):
    """Both disassemblies of a compare() record, trailing nop padding cut."""
    mine = disasm(r["data"], r["va"], by_va.get)
    theirs = disasm(r["want"], r["va"], by_va.get)
    while mine and theirs and mine[-1][2] == theirs[-1][2] == "nop":
        mine.pop()
        theirs.pop()
    return mine, theirs


def cmd_cmp(args, x, by_name, by_va):
    os.makedirs(os.path.join(ROOT, "build", "fncmp"), exist_ok=True)
    out = os.path.join(ROOT, "build", "fncmp", os.path.splitext(os.path.basename(args.file))[0] + ".obj")
    compile_c(args.file, out)
    obj = Obj(out)
    ok = bad = 0
    for r in compare(obj, x, by_name):
        name = r["name"]
        if r["va"] is None:
            print(f"?? {name}: not in symbols.txt")
            bad += 1
            continue
        same, mask = r["same"], r["masked"]
        tag = "OK" if same and not mask else ("OK?" if same else "XX")
        print(f"{tag} {name} @ {r['va']:#x}: {r['size']} of {r['tsize']} bytes" +
              (f" ({', '.join(r['notes'])})" if r["notes"] else ""))
        ok += same and not mask
        bad += not (same and not mask)
        if args.v or not same:
            mine, theirs = listings(r, by_va)
            for k in range(max(len(mine), len(theirs))):
                a = mine[k][2] if k < len(mine) else ""
                b = theirs[k][2] if k < len(theirs) else ""
                print(f"  {'  ' if a == b else '!='} {a:<44} {b}")
    print(f"{ok} matched, {bad} not")
    return 0 if not bad else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    a1 = sub.add_parser("asm")
    a1.add_argument("names", nargs="+")
    a2 = sub.add_parser("cmp")
    a2.add_argument("file")
    a2.add_argument("-v", action="store_true")
    ap.add_argument("--xbe")
    args = ap.parse_args()
    x = Xbe.load(configure.find_orig(args.xbe))
    by_name, by_va = load_symbols()
    return (cmd_asm if args.cmd == "asm" else cmd_cmp)(args, x, by_name, by_va)


if __name__ == "__main__":
    sys.exit(main())
