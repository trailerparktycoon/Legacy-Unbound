#!/usr/bin/env python3
"""Draft .rdata units: the game's constants in .rdata written as C, at their
exact bytes.

    python tools/scripts/rdataunit.py --lo 0x1142D8 --hi 0x115104 [--write]
    python tools/scripts/rdataunit.py --selftest

The owner's rule for data: numeric and pointer tables become C, text stays
in asm. The game objects' .rdata (docs/data.md, "Layout of .rdata") holds
the float and double literals cl emits as `__real@<hex>` COMDATs, which the
linker kept once each, in the first object that used it; file-static const
tables (stvals, sOldWeight, ...); header constants C++ objects carry
(kPI, the D3D encode tables in g3dmain); and a few const strings.

Each item in the range starts at a symbols.txt name, a recovered reference
target, or a PDB variable or contribution start (PDB .rdata offset plus the
object's delta, from its literals). Its object is the PDB contribution it
falls in. Items are written as:

- `__real_<hex>` literals as `const float _real_<hex> = <literal>;` (or
  double), the name objfix.py gives every code unit's reference to it, so
  no code unit defines a second copy;
- other items as const words, floats in their PDB type, or pointers through
  the target's name when the recovered relocation lands on a name (a
  symbols.txt name or the asm's `lbl_<VA>`);
- text (a NUL-terminated run of 4+ printable characters) and C++ vtables
  stay asm and end a run.

Each run of an object's items becomes a unit, src/rdata/<source path>
(then <stem>.2.c, ...), whose .rdata range is checked by compiling it and
comparing bytes and relocation offsets with the XBE. --write then adds the
files, their splits.txt ranges, a symbols_manual.txt block naming each
referenced item that has no name (`_lbl_<VA>`, so asm refers to the item
itself rather than to an unrelated name below it plus an addend), and a
`= none` line in config/xbox/relocs.txt for each recovered "pointer" that
is really a number (a float, a push-buffer method word). Rerun pdbmap.py
afterwards to merge the names into symbols.txt.

    python tools/scripts/rdataunit.py --gen DIR --xbe X --dia D --relocs R [--cl CL]

--gen is what configure.py runs when a src/rdata unit splits.txt names has
no file in the checkout (a public copy, which leaves them out): it drafts
the game objects' .rdata (GAME_RDATA) from the player's XBE and writes each
missing unit to DIR/<unit path>, and fails unless every one of them drafts,
checks and covers the range splits.txt gives it. A committed unit is never
written or replaced. Files are written only when their text changes.
"""

import argparse
import bisect
import collections
import os
import re
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
sys.path.insert(0, ROOT)
from dataunit import c_float, looks_like_text  # noqa: E402

DIA = os.path.join(os.path.dirname(ROOT), "gdl-decomp", "analysis", "pdb", "dia")
XBE = os.path.join(os.path.dirname(ROOT), "gdl-decomp", "orig", "xbox", "default.xbe")
PDB_SECTION = "0008"  # .rdata in shell3D.pdb
REAL_RE = re.compile(r"^__real_([0-9a-f]{8}|[0-9a-f]{16})$")
CFG = os.path.join(ROOT, "config", "xbox")
GAME_RDATA = (0x1142D8, 0x115104)  # the game objects' .rdata (docs/data.md)
RDATA_DIR = "src/rdata/"
CL = None  # --cl; else GDL_CL or tools/msvc7.0
INIT_DATA = (0x116320, 0x132AB8)  # .data's raw part (docs/data.md)


# ---------------------------------------------------------------- inputs

def rdata_of(path):
    """(VA, bytes) of the XBE's .rdata."""
    from xbe import Xbe
    with open(path, "rb") as f:
        x = Xbe(f.read())
    for s in x.sections:
        if s.name == ".rdata":
            return s.vaddr, bytes(s.data[:s.raw_size])
    sys.exit("rdataunit: no .rdata in " + path)


def load_symbols():
    """{VA: COFF name} for every symbols.txt line (first name at an address)."""
    out = {}
    pat = re.compile(r"^(\S+) = [^:\s]+:0x([0-9A-Fa-f]+);")
    for line in open(os.path.join(CFG, "symbols.txt"), encoding="utf-8"):
        m = pat.match(line)
        if m:
            out.setdefault(int(m.group(2), 16), m.group(1))
    return out


def load_relocs(path):
    """{site: target} for the recovered dir32 sites (build/xbox/relocs.txt)."""
    out = {}
    for line in open(path):
        p = line.split()
        if len(p) == 3 and p[0].startswith("0x") and p[1] == "dir32":
            out[int(p[0], 16)] = int(p[2], 16)
    return out


def contributions(dia):
    out = []
    for line in open(os.path.join(dia, "c.txt"), encoding="latin-1"):
        p = line.split(None, 3)
        if len(p) == 4 and p[1].startswith(PDB_SECTION + ":"):
            out.append((int(p[1].split(":")[1], 16), int(p[2], 16), p[3].strip()))
    return sorted(out)


def pdb_literals(dia):
    """{'__real_<hex>': PDB offset}."""
    out = {}
    pat = re.compile(r"PublicSymbol: \[[0-9A-F]+\]\[" + PDB_SECTION +
                     r":([0-9A-F]+)\] __real@([0-9a-f]+)\(")
    for line in open(os.path.join(dia, "p.txt"), encoding="latin-1"):
        m = pat.match(line)
        if m:
            out.setdefault("__real_" + m.group(2), int(m.group(1), 16))
    return out


def pdb_variables(dia):
    """{PDB offset: (name, type)} for section-8 data in s.txt, and the
    vftables p.txt names."""
    out = {}
    pat = re.compile(r"Data\s*:\s+\w+, \[[0-9A-F]+\]\[" + PDB_SECTION +
                     r":([0-9A-F]+)\], [^,]+, Type: (.*), (\S+)$")
    for line in open(os.path.join(dia, "s.txt"), encoding="latin-1"):
        m = pat.match(line.strip())
        if m:
            out.setdefault(int(m.group(1), 16), (m.group(3), m.group(2)))
    pat = re.compile(r"PublicSymbol: \[[0-9A-F]+\]\[" + PDB_SECTION + r":([0-9A-F]+)\] (\?\?_7\S+?)\(")
    for line in open(os.path.join(dia, "p.txt"), encoding="latin-1"):
        m = pat.match(line)
        if m:
            out[int(m.group(1), 16)] = (m.group(2), "vftable")
    return out


def source_of(dia, module):
    """src/... path of an object's C or C++ source, from f.txt."""
    cur = None
    for line in open(os.path.join(dia, "f.txt"), encoding="latin-1"):
        if line.startswith("Compiland = "):
            cur = line.split("=", 1)[1].strip().replace("\\", "/").split("/")[-1].upper()
            continue
        m = re.match(r"\s+c:\\proj\\gauntlet\\(.*\.(c|cpp)) ", line, re.I)
        if m and cur == module.upper():
            return m.group(1).replace("\\", "/").lower()
    return None


# ---------------------------------------------------------------- layout

# Objects whose retail .rdata differs from the PDB's, placed by hand:
# (VA, object, name or None, PDB type or "vftable"). g3dmain: retail kept
# kPI, kWORLD_METER and four D3D header tables (not kMAX_SAVED_MODES or
# D3DTEXTUREDIRECTENCODE); each table starts where code refers to it or
# where the one before it ends at its PDB size (0x58, 0x8C, 0x148, 0x58).
# The shell3D objects after pb_window kept little more than kPI each, in
# the PDB's object order, and one vftable (code at 0xAC3B0, next to the
# list<Gob *> code, which .data at 0x130894 points to).
PLACED = [
    (0x1142D8, "g3dmain.obj", "kPI", "const float"),
    (0x1142DC, "g3dmain.obj", "kWORLD_METER", "const float"),
    (0x1142E0, "g3dmain.obj", "D3DDIRTYFROMTEXTURESTATE", "const unsigned int[0x16]"),
    (0x114338, "g3dmain.obj", "D3DDIRTYFROMRENDERSTATE", "const unsigned int[0x23]"),
    (0x1143C8, "g3dmain.obj", "D3DSIMPLERENDERSTATEENCODE", "const unsigned int[0x52]"),
    (0x114510, "g3dmain.obj", "D3DPRIMITIVETOVERTEXCOUNT", "const unsigned int[0xB][0x2]"),
    (0x115030, "pb_texture.obj", "kPI", "const float"),
    (0x115034, "pb_window.obj", None, None),
    (0x11503C, "g3d.obj", "kPI", "const float"),
    (0x115040, "g3dUtils.obj", "kPI", "const float"),
    (0x115044, "g3dWorld.obj", "kPI", "const float"),
    (0x115048, "gcontrolpads.obj", "kPI", "const float"),
    (0x115050, "g3dFile.obj", "kPI", "const float"),
    (0x115054, "g3dFrustum.obj", "kPI", "const float"),
    (0x115058, "g3dMath3D.obj", "kPI", "const float"),
    (0x11505C, "g3dMath3D.obj", None, "const float"),
    (0x115060, "g3dMath3D.obj", "a vftable", "vftable"),
    (0x115064, "g3dModel.obj", "kPI", "const float"),
    (0x115068, "g3dObj.obj", "kPI", "const float"),
    (0x11506C, "g3dRenderContext.obj", "kPI", "const float"),
    (0x115070, "ADSTREAM.OBJ", "flagGOD", "const int"),
    (0x115100, "wmvplayer.obj", "kPI", "const float"),
]
PLACED_RANGES = [(0x1142D8, 0x114568), (0x115030, 0x115078)]

def module_spans(contribs, lits, syms, lo, hi):
    """[(VA, size, module)] for the game objects' contributions, each placed
    at its PDB offset plus the delta of the object's literals (the most
    common one), or of the object before it when it has none."""
    lit_va = {}
    for va, n in syms.items():
        if REAL_RE.match(n) and n in lits:
            lit_va[n] = va
    by_off = sorted((off, va - off) for n, off in lits.items() for va in [lit_va.get(n)] if va)
    offs = [o for o, _ in by_off]
    deltas = collections.defaultdict(collections.Counter)
    starts = [c[0] for c in contribs]
    for off, d in by_off:
        i = bisect.bisect_right(starts, off) - 1
        if i >= 0 and off < contribs[i][0] + contribs[i][1]:
            deltas[contribs[i][2]][d] += 1
    out, last = [], None
    for off, size, mod in contribs:
        if not mod.lower().startswith(".\\release\\"):
            continue
        d = deltas[mod].most_common(1)[0][0] if deltas[mod] else last
        if d is None:
            continue
        last = d
        va = off + d
        if lo <= va < hi:
            out.append((va, size, mod.split("\\")[-1]))
    return out


def type_size(t):
    """Bytes of a PDB type string of numbers, pointers or their arrays, else None."""
    if not t or t == "vftable":
        return None
    m = re.match(r"^(?:const )?(.*?)((?:\[0x[0-9A-F]+\])*)$", t)
    base, dims = m.group(1).strip(), re.findall(r"0x([0-9A-F]+)", m.group(2))
    size = 4 if base.endswith("*") or base.endswith("* const") else {
        "float": 4, "double": 8, "int": 4, "unsigned int": 4, "long": 4, "unsigned long": 4,
        "short": 2, "unsigned short": 2, "char": 1, "unsigned char": 1}.get(base)
    if size is None:
        return None
    for d in dims:
        size *= int(d, 16)
    return size


class Item:
    def __init__(self, va, end, name, kind, ctype=None):
        self.va, self.end, self.name, self.kind, self.ctype = va, end, name, kind, ctype
        self.module = None

    def __repr__(self):
        return f"Item({self.va:#x}-{self.end:#x} {self.name} {self.kind})"


def items_in(lo, hi, data, rva, syms, relocs, spans, pvars, delta_of):
    """Split [lo, hi) into items at every name, reference target and PDB start."""
    word = lambda va: struct.unpack_from("<I", data, va - rva)[0]
    targets = set(relocs.values())
    bounds = {lo, hi}
    bounds |= {va for va in syms if lo <= va < hi}
    bounds |= {t for t in targets if lo <= t < hi}
    bounds |= {va for va, _, _ in spans}
    pv = {}
    for off, (n, t) in pvars.items():
        if isinstance(off, tuple):  # placed by hand at a VA
            if lo <= off[1] < hi:
                pv[off[1]] = (n, t)
                bounds.add(off[1])
            continue
        d = delta_of(off)
        if d is not None and lo <= off + d < hi:
            pv[off + d] = (n, t)
            bounds.add(off + d)
    # A literal ends where its bytes do; what follows up to the next start
    # is padding, or an item of its own when it isn't zero.
    for va, n in syms.items():
        m = REAL_RE.match(n)
        if m and lo <= va < hi:
            e = va + len(m.group(1)) // 2
            if e < hi:
                bounds.add(e)
    inside = set()  # a literal or a typed variable is whole: no other start splits it
    for va, (n, t) in pv.items():
        size = type_size(t)
        if size:
            inside |= {b for b in range(va + 1, min(va + size, hi)) if b not in syms}
            if va + size < hi:
                bounds.add(va + size)  # what follows it is padding or another item
    for va, n in syms.items():
        m = REAL_RE.match(n)
        if m and lo <= va < hi:
            inside |= set(range(va + 1, va + len(m.group(1)) // 2))
    bounds = sorted(b for b in bounds if lo <= b <= hi and b not in inside)
    out = []
    for a, b in zip(bounds, bounds[1:]):
        raw = data[a - rva:b - rva]
        n = syms.get(a)
        if n and REAL_RE.match(n):
            out.append(Item(a, b, n, "real"))
            continue
        nxt = syms.get(b, "")
        if (not n and not any(raw) and a % 8 == 4 and b - a == 4 and a not in targets
                and a not in pv and REAL_RE.match(nxt) and len(nxt) == 23):
            # Zero padding before a double: cl's alignment makes it again
            # (unit_text writes it out where the unit starts off 8 bytes).
            out.append(Item(a, b, None, "pad"))
            continue
        pn, pt = pv.get(a, (None, None))
        if pt == "vftable":
            out.append(Item(a, b, n, "asm", pn))
            continue
        if looks_like_text(raw) or (pt and re.search(r"\bchar\[|short\[", pt)):
            out.append(Item(a, b, n, "asm", pn))
            continue
        it = Item(a, b, n, "words", pt)
        it.pdb_name = pn
        out.append(it)
    # Pointers: a word whose recovered target lands on a name C can spell.
    for it in out:
        it.ptrs = {}
        if it.kind != "words":
            continue
        for s in range(it.va, it.end - 3, 4):
            t = relocs.get(s)
            if t is None:
                continue
            tn = syms.get(t)
            # Recovery takes any word that looks like an address for one:
            # push-buffer method words (0x40260) land mid-function, float
            # bits in the zero fill. A pointer lands on a name, or the PDB
            # types the item as pointers, or it points into initialised data.
            if tn is None and "*" not in (it.ctype or "") and not INIT_DATA[0] <= t < INIT_DATA[1]:
                continue
            it.ptrs[s] = tn or f"_lbl_{t:08X}"
    return out, pv


# ---------------------------------------------------------------- C text

def c_name(coff):
    return coff[1:] if coff.startswith("_") else coff


def real_decl(it, data, rva, aligned8):
    h = REAL_RE.match(it.name).group(1)
    v = data[it.va - rva:it.va - rva + len(h) // 2]
    name = c_name(it.name)
    if len(h) == 8:
        lit = c_float(v, "f")
        if lit is None:
            return f"const unsigned int {name} = 0x{h};"
        return f"const float {name} = {lit};"
    lit = c_float(v, "d")
    if aligned8 and lit is not None:
        return f"const double {name} = {lit};"
    lo_, hi_ = struct.unpack("<II", v)
    note = f" /* {lit} */" if lit else ""
    return f"const unsigned int {name}[2] = {{0x{lo_:x}, 0x{hi_:x}}};{note}"


def words_decl(it, data, rva, ptr_targets):
    """C definition of a non-literal item. Returns (text, externs)."""
    name = c_name(it.name) if it.name else f"lbl_{it.va:08X}"
    raw = data[it.va - rva:it.end - rva]
    note = f" /* {it.pdb_name}: {it.ctype} */" if getattr(it, "pdb_name", None) else ""
    ext = set()
    if len(raw) % 4:
        body = ", ".join(f"0x{b:x}" for b in raw)
        return f"const unsigned char {name}[{len(raw)}] = {{{body}}};{note}", ext
    n = len(raw) // 4
    ws = struct.unpack(f"<{n}I", raw)
    if it.ptrs:
        if all(it.va + 4 * i in it.ptrs or w == 0 for i, w in enumerate(ws)):
            vals = []
            for i, w in enumerate(ws):
                t = it.ptrs.get(it.va + 4 * i)
                if t:
                    ext.add(c_name(t))
                    vals.append(f"&{c_name(t)}")
                else:
                    vals.append("0")
            dims = f"[{n}]" if n > 1 else ""
            body = "{" + ", ".join(vals) + "}" if n > 1 else vals[0]
            return f"const void *const {name}{dims} = {body};{note}", ext
        vals = []
        for i, w in enumerate(ws):
            t = it.ptrs.get(it.va + 4 * i)
            if t:
                ext.add(c_name(t))
                vals.append(f"(unsigned int)&{c_name(t)}")
            else:
                vals.append(f"0x{w:x}")
        return f"const unsigned int {name}[{n}] = {{{', '.join(vals)}}};{note}", ext
    base = re.sub(r"^const ", "", it.ctype or "")
    base = re.sub(r"\[0x[0-9A-F]+\]", "", base)
    if base in ("float", "double") and (base == "float" or it.va % 8 == 0):
        fmt = "f" if base == "float" else "d"
        k = 4 if fmt == "f" else 8
        lits = [c_float(raw[i:i + k], fmt) for i in range(0, len(raw), k)] if len(raw) % k == 0 else [None]
        if all(lits):
            if len(lits) == 1:
                return f"const {base} {name} = {lits[0]};{note}", ext
            return f"const {base} {name}[{len(lits)}] = {{{', '.join(lits)}}};{note}", ext
    if base in ("int", "unsigned int") and type_size(it.ctype) == len(raw):
        vals = [str(struct.unpack_from("<i", raw, 4 * i)[0]) if base == "int" else f"0x{w:x}"
                for i, w in enumerate(ws)]
        if n == 1:
            return f"const {base} {name} = {vals[0]};{note}", ext
        return f"const {base} {name}[{n}] = {{{', '.join(vals)}}};{note}", ext
    if n == 1:
        if not ws[0] and not note:
            note = " /* padding */"
        return f"const unsigned int {name} = 0x{ws[0]:x};{note}", ext
    return f"const unsigned int {name}[{n}] = {{{', '.join(f'0x{w:x}' for w in ws)}}};{note}", ext


COMDAT_HEAD = """/* Each constant is a COMDAT of its own, as the original's literals and
 * header constants were, so each is aligned for itself (cl aligns a plain
 * .rdata object of 64 bytes or more to 8). cl writes COMDATs in reverse
 * order of definition, so the definitions run from the highest address down. */
#ifdef _MSC_VER
#define RDATA_COMDAT __declspec(selectany)
#else
#define RDATA_COMDAT
#endif

"""


def unit_text(src, mod, run, data, rva, comdat=False):
    lo = run[0].va
    lines, ext = [], set()
    for it in run:
        if it.kind == "pad" and (lo % 8 == 0 or comdat):
            continue
        if it.kind == "pad":
            lines.append(f"const unsigned int lbl_{it.va:08X} = 0x0; /* padding */")
            continue
        if it.kind == "real":
            lines.append(real_decl(it, data, rva, comdat or ((it.va - lo) % 8 == 0 and lo % 8 == 0)))
        else:
            t, e = words_decl(it, data, rva, None)
            lines.append(t)
            ext |= e
    if comdat:
        lines = ["RDATA_COMDAT " + l for l in reversed(lines)]
    mine = {c_name(it.name) if it.name else f"lbl_{it.va:08X}" for it in run}
    decls = [f"extern char {e}[];" for e in sorted(ext - mine)]
    head = (f"/* Constants in .rdata of {src} ({mod}), from the retail XBE: the\n"
            " * float and double literals its code uses (named _real_<hex>, as objfix.py\n"
            " * names a code unit's reference to one) and its const tables. Text stays in\n"
            " * asm (docs/data.md, tools/scripts/rdataunit.py). */\n\n")
    if comdat:
        head += COMDAT_HEAD
    return head + ("\n".join(decls) + "\n\n" if decls else "") + "\n".join(lines) + "\n"


# ---------------------------------------------------------------- check

def compile_rdata(c_text):
    """[(.rdata bytes, alignment, {reloc offset})] of the compiled text in
    section order, or (None, error)."""
    sys.argv = [sys.argv[0]]
    import configure
    cl = CL or configure.find_tool(None, "GDL_CL", os.path.join("tools", "msvc7.0", "Bin", "CL.EXE"))
    with tempfile.TemporaryDirectory() as d:
        src, obj = os.path.join(d, "u.c"), os.path.join(d, "u.obj")
        with open(src, "w") as f:
            f.write(c_text)
        inc = [f"/I{os.path.join(ROOT, 'include')}",
               f"/I{os.path.join(os.path.dirname(os.path.dirname(cl)), 'Include')}"]
        p = subprocess.run([cl] + configure.CFLAGS.split() + inc + [f"/Fo{obj}", src],
                           capture_output=True, text=True)
        if p.returncode:
            return None, "cl failed: " + " ".join(l for l in p.stdout.splitlines() if "error" in l)[:300]
        b = open(obj, "rb").read()
    nsec, = struct.unpack_from("<H", b, 2)
    opt, = struct.unpack_from("<H", b, 16)
    found = []
    for k in range(nsec):
        o = 20 + opt + 40 * k
        name = b[o:o + 8].rstrip(bytes(1))
        if name.startswith((b".data", b".bss")):
            return None, "a .data or .bss section"
        if name == b".rdata":
            sz, ptr, rptr = struct.unpack_from("<III", b, o + 16)
            nrel, = struct.unpack_from("<H", b, o + 32)
            ch, = struct.unpack_from("<I", b, o + 36)
            align = 1 << (((ch >> 20) & 0xF) - 1) if (ch >> 20) & 0xF else 16
            found.append((b[ptr:ptr + sz], align,
                          {struct.unpack_from("<I", b, rptr + 10 * i)[0] for i in range(nrel)}))
    if not found:
        return None, "no .rdata section"
    return found, ""


def check(c_text, run, data, rva):
    """Link the object's .rdata sections from the run's start as the linker
    would (each at its alignment, zero padding) and compare with the XBE."""
    lo, hi = run[0].va, run[-1].end
    got, msg = compile_rdata(c_text)
    if got is None:
        return False, msg
    b, rel, pos = bytearray(), set(), lo
    for i, (sb, align, srel) in enumerate(got):
        if i:  # the unit's start is placed by splits.txt (cc.py lowers its alignment)
            while pos % align:
                b.append(0)
                pos += 1
        rel |= {len(b) + r for r in srel}
        b += sb
        pos += len(sb)
    want = data[lo - rva:hi - rva]
    if len(b) != len(want):
        return False, f".rdata is {len(b):#x} bytes, want {len(want):#x}"
    exp = {s - lo for it in run for s in it.ptrs} if run else set()
    if rel != exp:
        return False, "relocations at other offsets"
    for off in rel:  # stored bytes are addends; the XBE holds the address
        b[off:off + 4] = want[off:off + 4]
    if bytes(b) != want:
        i = next(i for i in range(len(b)) if b[i] != want[i])
        return False, f"byte {i:#x} differs"
    return True, ""


# ---------------------------------------------------------------- main

def plan(lo, hi, dia=DIA, xbe=XBE, relocs_path=None):
    rva, data = rdata_of(xbe)
    syms = load_symbols()
    relocs = load_relocs(relocs_path or os.path.join(ROOT, "build", "xbox", "relocs.txt"))
    contribs = contributions(dia)
    lits = pdb_literals(dia)
    spans = module_spans(contribs, lits, syms, lo, hi)
    placed_in = lambda va: any(a <= va < b for a, b in PLACED_RANGES)
    hand = {mod for _, mod, _, _ in PLACED}
    spans = sorted([s for s in spans if not placed_in(s[0]) and s[2] not in hand]
                   + [(va, 4, mod) for va, mod, _, _ in PLACED if lo <= va < hi])
    span_starts = [s[0] for s in spans]
    # The delta at a PDB offset: that of the placed contribution holding it.
    all_spans = module_spans(contribs, lits, syms, 0, 1 << 32)
    off_delta = {}
    game = [c for c in contribs if c[2].lower().startswith(".\\release\\")]
    assert len(game) == len(all_spans), "a game contribution before any literal"
    for (off, size, mod), (va, _, _) in zip(game, all_spans):
        off_delta[off] = va - off
    goff = sorted(off_delta)

    def delta_of(off):
        i = bisect.bisect_right(goff, off) - 1
        if i < 0:
            return None
        c = next((c for c in game if c[0] == goff[i]), None)
        if c and off < c[0] + c[1]:
            return off_delta[goff[i]]
        return None

    pvars = pdb_variables(dia)
    def delta_placed(off, d=delta_of):
        r = d(off)
        i = bisect.bisect_right(cstarts, off) - 1
        if r is None or placed_in(off + r) or (i >= 0 and contribs[i][2].split("\\")[-1] in hand):
            return None
        return r
    cstarts = [c[0] for c in contribs]
    pvars = dict(pvars)
    for va, mod, n, t in PLACED:
        pvars[("placed", va)] = (n, t)
    items, pv = items_in(lo, hi, data, rva, syms, relocs, spans, pvars, delta_placed)
    for it in items:
        i = bisect.bisect_right(span_starts, it.va) - 1
        it.module = spans[max(i, 0)][2]  # before the first placed start: the first object
    # Runs: neighbouring items of one object, broken by asm items.
    runs, cur = [], []
    for it in items:
        if it.kind == "asm" or (cur and it.module != cur[0].module):
            while cur and cur[-1].kind == "pad":
                cur.pop()
            if cur:
                runs.append(cur)
            cur = []
        if it.kind != "asm" and not (not cur and it.kind == "pad"):
            cur.append(it)
    while cur and cur[-1].kind == "pad":
        cur.pop()
    if cur:
        runs.append(cur)
    return runs, items, data, rva, relocs, syms


def selftest():
    """Literals, padding, words and a pointer: the C compiles to these bytes."""
    data = struct.pack("<fIdII", 1.0, 0, 0.5, 0x40260, 0x1000)
    rva = 0x1000
    r1 = Item(0x1000, 0x1004, "__real_3f800000", "real")
    pad = Item(0x1004, 0x1008, None, "pad")
    r2 = Item(0x1008, 0x1010, "__real_3fe0000000000000", "real")
    w = Item(0x1010, 0x1018, None, "words")
    p = Item(0x1014, 0x1018, None, "words")
    w.end = 0x1014
    for it in (r1, pad, r2, w, p):
        it.ptrs = {}
    p.ptrs = {0x1014: "_lbl_00002000"}
    run = [r1, pad, r2, w, p]
    text = unit_text("test.c", "TEST.OBJ", run, data, rva)
    assert "const double _real_3fe0000000000000 = 0.5;" in text, text
    assert "const void *const lbl_00001014 = &lbl_00002000;" in text, text
    ok, msg = check(text, run, data, rva)
    assert ok, msg + "\n" + text
    # Off an 8-byte boundary, a double becomes two words, so cl adds no padding.
    data2 = struct.pack("<fd", 1.0, 0.5)
    r1 = Item(0x1004, 0x1008, "__real_3f800000", "real")
    r2 = Item(0x1008, 0x1010, "__real_3fe0000000000000", "real")
    for it in (r1, r2):
        it.ptrs = {}
    text = unit_text("test.c", "TEST.OBJ", [r1, r2], data2, 0x1004)
    assert "_real_3fe0000000000000[2]" in text, text
    ok, msg = check(text, [r1, r2], data2, 0x1004)
    assert ok, msg
    print("rdataunit selftest: OK")
    return 0


def missing_units():
    """{unit: (lo, hi)} of the src/rdata units splits.txt names that have no
    file in this checkout."""
    import splits as sp
    out = {}
    for u in sp.load_splits(os.path.join(CFG, "splits.txt")):
        if u.name.startswith(RDATA_DIR) and not os.path.exists(os.path.join(ROOT, u.name)):
            r = [r for r in u.ranges if r.section == ".rdata"]
            out[u.name] = (r[0].start, r[-1].end) if len(r) == 1 else None
    return out


def gen(drafts, out_dir, stamp):
    """Write the missing units from the checked drafts [(unit, lo, hi, text)]."""
    want = missing_units()
    got = {unit: (lo, hi, text) for unit, lo, hi, text in drafts}
    bad = []
    for unit, rng in sorted(want.items()):
        if unit not in got:
            bad.append(f"{unit}: not drafted, or its draft failed the check")
        elif rng != got[unit][:2]:
            lo, hi = got[unit][:2]
            bad.append(f"{unit}: drafted as {lo:#x}-{hi:#x}, splits.txt has "
                       + (f"{rng[0]:#x}-{rng[1]:#x}" if rng else "another layout"))
    if bad:
        sys.exit("rdataunit: can't generate src/rdata from this XBE:\n  " + "\n  ".join(bad))
    for unit in sorted(want):
        path = os.path.join(out_dir, unit)
        text = got[unit][2].encode()
        try:
            with open(path, "rb") as f:
                if f.read() == text:
                    continue
        except OSError:
            pass
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(text)
    if stamp:
        with open(stamp, "w") as f:
            f.write(f"{len(want)} src/rdata units generated\n")
    print(f"rdataunit: generated {len(want)} src/rdata units in {out_dir}")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--lo", type=lambda s: int(s, 16))
    ap.add_argument("--hi", type=lambda s: int(s, 16))
    ap.add_argument("--dia", default=DIA)
    ap.add_argument("--xbe", default=XBE)
    ap.add_argument("--list", action="store_true", help="print the items and stop")
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--dump", help="write each draft here too, checked or not")
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--relocs", help="recovered relocations (default: build/xbox/relocs.txt)")
    ap.add_argument("--cl", help="cl.exe for the check (default: GDL_CL or tools/msvc7.0)")
    ap.add_argument("--gen", metavar="DIR", help="write the src/rdata units this checkout "
                    "lacks under DIR (configure.py)")
    ap.add_argument("--stamp", help="with --gen: file to write when done")
    a = ap.parse_args()
    global CL
    CL = a.cl
    if a.selftest:
        return selftest()
    if a.gen:
        a.lo, a.hi = (a.lo or GAME_RDATA[0]), (a.hi or GAME_RDATA[1])
    runs, items, data, rva, relocs, syms = plan(a.lo, a.hi, a.dia, a.xbe, a.relocs)
    if a.list:
        for it in items:
            print(f"{it.va:#010x}-{it.end:#010x} {it.kind:5} {it.module} {it.name or ''} "
                  f"{getattr(it, 'pdb_name', '') or ''} {it.ctype or ''} "
                  + " ".join(f"{s:#x}->{t}" for s, t in getattr(it, 'ptrs', {}).items()))
        return 0
    srcs = {}
    out = []
    for run in runs:
        mod = run[0].module
        src = source_of(a.dia, mod) or mod.lower().replace(".obj", ".c")
        src = re.sub(r"\.cpp$", ".c", src)
        k = srcs[src] = srcs.get(src, 0) + 1
        unit = "src/rdata/" + (src if k == 1 else src[:-2] + f".{k}.c")
        text = unit_text(src, mod, run, data, rva)
        ok, msg = check(text, run, data, rva)
        if not ok:
            text = unit_text(src, mod, run, data, rva, comdat=True)
            ok, msg2 = check(text, run, data, rva)
            msg = msg if ok else f"{msg}; as COMDATs, {msg2}"
        lo, hi = run[0].va, run[-1].end
        if not a.gen or not ok:
            print(f"// {unit} {lo:#x}-{hi:#x} ({hi - lo} bytes): {'OK' if ok else msg}")
        if a.dump:
            os.makedirs(a.dump, exist_ok=True)
            with open(os.path.join(a.dump, unit.replace("/", "_")), "w") as f:
                f.write(text)
        if ok:
            out.append((unit, lo, hi, text, run))
    if a.gen:
        return gen([o[:4] for o in out], a.gen, a.stamp)
    if not a.write:
        return 0
    targets = set(relocs.values())
    none_sites = []
    for unit, lo, hi, text, run in out:
        path = os.path.join(ROOT, unit)
        if os.path.exists(path):
            sys.exit(f"rdataunit: {unit} exists")
    for unit, lo, hi, text, run in out:
        path = os.path.join(ROOT, unit)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", newline="\n") as f:
            f.write(text)
        with open(os.path.join(CFG, "splits.txt"), "a", newline="\n") as f:
            f.write(f"\n{unit}:\n\t.rdata      start:0x{lo:08X} end:0x{hi:08X}\n")
        names = []
        for it in run:
            if it.kind != "pad" and it.name is None and it.va in targets:
                names.append(f"_lbl_{it.va:08X} = .rdata:0x{it.va:08X}; // type:object "
                             f"size:0x{it.end - it.va:X} scope:global area:game\n")
            for s in range(it.va, it.end - 3, 4):
                if s in relocs and s not in getattr(it, "ptrs", {}):
                    none_sites.append((s, relocs[s], it))
        if names:
            with open(os.path.join(CFG, "symbols_manual.txt"), "a", newline="\n") as f:
                f.write(f"\n// {unit}: items of {run[0].module}'s .rdata that code refers to\n"
                        + "".join(names))
        print(f"// wrote {unit}")
    if none_sites:
        with open(os.path.join(CFG, "relocs.txt"), "a", newline="\n") as f:
            f.write("\n# .rdata units (rdataunit.py): numbers recovery took for pointers\n")
            for s, t, it in sorted(none_sites, key=lambda x: x[0]):
                what = "literal " + it.name if it.kind == "real" else "word"
                f.write(f"0x{s:08X} = none  # {what} {t:#x} in {it.module}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
