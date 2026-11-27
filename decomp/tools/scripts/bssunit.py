#!/usr/bin/env python3
"""Draft a .bss data unit from shell3D.pdb: one object's own .bss, or a run
of communal variables, as C definitions at their exact sizes.

    python tools/scripts/bssunit.py --module BANK.OBJ [--write]
    python tools/scripts/bssunit.py --common sort_objects --at 0x00B93960 [--count 1]
        [--unit src/common/sort_objects.c] [--write]

An object's own .bss goes in src/bss/<its source path>, a unit of its own
until the file's code unit takes it over; a communal variable goes in
src/common/<name>.c (docs/build.md, "Data units").

Reads the DIA2Dump text dumps (analysis/pdb/dia of the main checkout, or
--dia): section contributions (c.txt) for each object's .bss size, module
data symbols (s.txt) and globals (g.txt) for names, and types (t.txt) for
sizes. The PDB comes from a slightly different link, so the XBE address is
checked against the recovered references (build/xbox/relocs.txt, from a
matching build): --module tries every offset near the usual PDB-to-XBE
delta and takes the one where the most variables start at a referenced
address; --common needs --at, found by hand (docs/data.md).

The C is compiled with configure.py's flags and each symbol's offset in the
object's .bss is compared with the PDB's; it stops if any differs. With
--write it writes the unit's file (refusing to overwrite one) and prints
the splits.txt and symbols_manual.txt lines to add. Struct types are
written as arrays of an integer type of the struct's alignment, with the
PDB type in a comment; the code that uses them declares the real types.
"""

import argparse
import bisect
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
sys.path.insert(0, ROOT)
import cdecl  # noqa: E402
import splits as sp  # noqa: E402

DATA_SECTION = "0009"  # .data in the PDB's section numbering
DELTA = 0x116218       # PDB .data offset to XBE VA in the per-object .bss (pbg, BANK.OBJ)
COMMONS = 0x1A8300     # XBE: where the linker's communal variables start
CFLAGS = None          # configure.py's

BASE = {"char": 1, "signed char": 1, "unsigned char": 1, "bool": 1, "short": 2,
        "unsigned short": 2, "wchar_t": 2, "int": 4, "unsigned int": 4, "long": 4,
        "unsigned long": 4, "float": 4, "double": 8, "__int64": 8, "unsigned __int64": 8}
ELEM = {1: "unsigned char", 2: "unsigned short", 4: "unsigned int", 8: "unsigned __int64"}


class Types:
    """Sizes and alignments of the PDB's types (t.txt)."""

    def __init__(self, path):
        self.udt = {}
        cur = None
        member = re.compile(r"Data\s*:\s+this\+0x([0-9A-F]+), Member, Type: (.*), (\S+)$")
        for line in open(path, encoding="latin-1"):
            line = line.rstrip("\n")
            if line.startswith("UserDefinedType: ") and not line.startswith("UserDefinedType:  "):
                name = line[len("UserDefinedType: "):].strip()
                cur = [] if name not in self.udt else None
                if cur is not None:
                    self.udt[name] = cur
                continue
            m = member.match(line.strip()) if cur is not None and not line.startswith(" ") else None
            if m:
                cur.append((int(m.group(1), 16), m.group(2)))
        self.cache = {}

    def layout(self, t):
        """(size, alignment) of a type name as DIA2Dump prints it, or None."""
        t = t.strip()
        if t in self.cache:
            return self.cache[t]
        self.cache[t] = None  # recursion guard
        r = None
        m = re.match(r"(.*)\[0x([0-9A-F]+)\]$", t)
        if m:
            e = self.layout(m.group(1))
            r = (e[0] * int(m.group(2), 16), e[1]) if e else None
        elif t.endswith("*") or t.startswith("enum "):
            r = (4, 4)
        elif t.replace("const ", "").replace("volatile ", "") in BASE:
            n = BASE[t.replace("const ", "").replace("volatile ", "")]
            r = (n, n)
        else:
            name = re.sub(r"^(const |volatile )*(struct|union|class) ", "", t)
            ms = self.udt.get(name)
            if ms:
                end, al = 0, 1
                for off, mt in ms:
                    e = self.layout(mt)
                    if e is None:
                        break
                    end, al = max(end, off + e[0]), max(al, e[1])
                else:
                    r = ((end + al - 1) // al * al, al)
        self.cache[t] = r
        return r


def contributions(dia):
    out = []
    for line in open(os.path.join(dia, "c.txt"), encoding="latin-1"):
        p = line.split(None, 3)
        if len(p) == 4 and p[1].startswith(DATA_SECTION + ":"):
            out.append((int(p[1].split(":")[1], 16), int(p[2], 16), p[3].strip()))
    return sorted(out)


def module_data(dia):
    """[(offset, name, type, module obj file name)] for .data symbols in s.txt."""
    out, mod = [], None
    env = re.compile(r'CompilandEnv\s*: obj = "(.*)"')
    data = re.compile(r"Data\s*:\s+\w+, \[[0-9A-F]+\]\[" + DATA_SECTION +
                      r":([0-9A-F]+)\], ([^,]+), Type: (.*), (\S+)$")
    for line in open(os.path.join(dia, "s.txt"), encoding="latin-1"):
        line = line.strip()
        m = env.match(line)
        if m:
            mod = m.group(1).replace("\\", "/").split("/")[-1].upper()
            continue
        m = data.match(line)
        if m:
            # A function's static gets its address as a suffix, like pdbmap's
            # repeated local names: it is a file-level name here.
            name = m.group(4) + ("@" if m.group(2) == "Static Local" else "")
            out.append((int(m.group(1), 16), name, m.group(3), mod))
    return out


def globals_at(dia):
    out = {}
    for line in open(os.path.join(dia, "g.txt"), encoding="latin-1"):
        m = re.match(r"Data: \[[0-9A-F]+\]\[" + DATA_SECTION + r":([0-9A-F]+)\] (\S+)$", line.strip())
        if m:
            out.setdefault(m.group(2), int(m.group(1), 16))
    return out


def source_of(dia, module):
    """src/... path of an object's C source, from f.txt."""
    cur = None
    for line in open(os.path.join(dia, "f.txt"), encoding="latin-1"):
        if line.startswith("Compiland = "):
            cur = line.split("=", 1)[1].strip().replace("\\", "/").split("/")[-1].upper()
            continue
        m = re.match(r"\s+c:\\proj\\gauntlet\\(.*\.(c|cpp)) ", line, re.I)
        if m and cur == module.upper():
            return "src/" + m.group(1).replace("\\", "/").lower()
    return None


def reloc_targets(path):
    out = set()
    for line in open(path):
        p = line.split()
        if len(p) == 3 and p[0].startswith("0x"):
            out.add(int(p[2], 16))
    return out


# cl starts a char array of 5 bytes or more on a 4- or 8-byte boundary; the
# arrays the drafts make up (placeholders, untyped stretches) must sit where
# the original's bytes were.
PACKED = "__declspec(align(1)) "


def declare(name, typ, types, span):
    """C definition of one variable, and its (size, alignment)."""
    lay = types.layout(typ)
    if lay is None:
        size, al = span, 4 if span % 4 == 0 else 1
        note = (f"{typ}; " if typ != "?" else "a global; type not in the PDB, ") +             "size from the next symbol"
        if span == 4:
            return f"unsigned int {name} = 0; /* {note} */", 4, 4
    else:
        size, al = lay
        note = typ
    bare = re.sub(r"^(const |volatile )*", "", typ)
    m = re.match(r"(.*)\[0x([0-9A-F]+)\]$", bare)
    if bare in BASE and lay:
        return f"{bare} {name} = 0;", size, al
    if m and m.group(1) in BASE and lay:
        return f"{m.group(1)} {name}[0x{m.group(2)}] = {{0}};", size, al
    if (bare.endswith("*") or bare.startswith("enum ")) and lay:
        return f"unsigned int {name} = 0; /* {note} */", size, al
    elem = ELEM[al] if al in ELEM and size % al == 0 else "unsigned char"
    n = size // (al if elem != "unsigned char" else 1)
    packed = PACKED if lay is None and elem == "unsigned char" else ""
    return f"{packed}{elem} {name}[{n:#x}] = {{0}}; /* {note} */", size, al


def c_externs():
    """{name: (C type, array suffix, header or None)} for data the game's C
    declares `extern` with an address in its type: where the PDB has no
    type, the C written against it does. include/ wins, with its header;
    a declaration in src/ counts only as a pointer, which needs no header."""
    out = {}
    decl = re.compile(r"^\s*extern\s+((?:const\s+|volatile\s+|unsigned\s+|signed\s+|struct\s+)*\w+)"
                      r"\s*([^;()=]+);")
    one = re.compile(r"^(\**)\s*(\w+)\s*((?:\[[^\]]*\]\s*)*)$")
    for top in ("include", "src"):
        base_dir = os.path.join(ROOT, top)
        for d, _, files in os.walk(base_dir):
            if top == "src" and re.search(r"[\\/]src[\\/](bss|data|common)\b", d):
                continue
            for f in sorted(files):
                if not f.endswith((".h", ".c", ".cpp")):
                    continue
                hdr = os.path.relpath(os.path.join(d, f), base_dir).replace(os.sep, "/") \
                    if top == "include" else None
                for line in open(os.path.join(d, f), encoding="utf-8", errors="replace"):
                    m = decl.match(line)
                    if not m:
                        continue
                    for part in m.group(2).split(","):
                        p = one.match(part.strip())
                        if not p:
                            continue
                        stars, name, dims = p.group(1), p.group(2), p.group(3).replace(" ", "")
                        ctype = m.group(1).strip() + (" " + stars if stars else "")
                        if not stars and (hdr is None or "struct " not in ctype):
                            continue
                        out.setdefault(name, (ctype, dims, hdr))
    return out


def typed_decl(cname, t, ptypes, cext, pdb_typed=True):
    """A definition in the variable's own type when it holds addresses:
    (text, struct definitions, header) or None."""
    if pdb_typed and t != "?" and ptypes.has_pointer(t):
        d = ptypes.declarator(t, cname)
        structs = ptypes.needed_structs(t)
        if d is None or structs is None:
            return None
        scalar = "[" not in d and not ptypes.tag(cdecl.strip_cv(t))
        return f"{d} = {'0' if scalar else '{0}'};", structs, None
    if (t == "?" or not pdb_typed) and cname in cext:
        ctype, dims, hdr = cext[cname]
        scalar = not dims and ctype.endswith("*")
        sep = "" if ctype.endswith("*") else " "
        return f"{ctype}{sep}{cname}{dims} = {'0' if scalar else '{0}'}; /* C's type ({hdr or 'as src/ declares it'}) */", [], hdr
    return None


def compile_offsets(c_text, fail_ok=False):
    """Offsets of external symbols in the compiled object's .bss, and its size
    (None, 0 if it doesn't compile and fail_ok)."""
    sys.argv = [sys.argv[0]]
    import configure
    cl = configure.find_tool(None, "GDL_CL", os.path.join("tools", "msvc7.0", "Bin", "CL.EXE"))
    dumpbin = os.path.join(os.path.dirname(cl), "DUMPBIN.EXE")
    with tempfile.TemporaryDirectory() as d:
        src, obj = os.path.join(d, "u.c"), os.path.join(d, "u.obj")
        with open(src, "w") as f:
            f.write(c_text)
        inc = [f"/I{os.path.join(ROOT, 'include')}", f"/I{os.path.join(os.path.dirname(os.path.dirname(cl)), 'Include')}"]
        p = subprocess.run([cl] + configure.CFLAGS.split() + inc + [f"/Fo{obj}", src],
                           capture_output=True, text=True)
        if p.returncode:
            if fail_ok:
                return None, 0
            sys.exit("bssunit: cl failed\n" + p.stdout + p.stderr)
        out = subprocess.run([dumpbin, "/nologo", "/symbols", "/headers", obj],
                             capture_output=True, text=True).stdout
    secs, size, cur = {}, None, None
    for line in out.splitlines():
        m = re.match(r"SECTION HEADER #(\d+)", line.strip())
        if m:
            cur = int(m.group(1))
            continue
        if line.strip().endswith(" name") and cur:
            secs[cur] = line.split()[0]
        m = re.match(r"\s*([0-9A-F]+) size of raw data", line)
        if m and secs.get(cur) == ".bss":
            size = int(m.group(1), 16)
    syms = {}
    for line in out.splitlines():
        m = re.match(r"[0-9A-F]+ ([0-9A-F]+) SECT(\d+)\s+notype\s+External\s+\| _(\S+)", line)
        if m and secs.get(int(m.group(2))) == ".bss":
            syms[m.group(3)] = int(m.group(1), 16)
    return syms, size or 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--dia", help="DIA2Dump folder (default: analysis/pdb/dia here or in the main checkout)")
    ap.add_argument("--module", help="object whose own .bss to define, e.g. BANK.OBJ")
    ap.add_argument("--common", help="first communal variable of the unit")
    ap.add_argument("--gap", nargs=2, metavar=("START", "END"),
                    help="a stretch the PDB can't place: a variable at each referenced address")
    ap.add_argument("--count", type=int, default=1, help="communal variables in the unit (PDB order)")
    ap.add_argument("--at", help="XBE address of the first communal variable")
    ap.add_argument("--unit", help="unit path (default for --module: its source file)")
    ap.add_argument("--relocs", default="build/xbox/relocs.txt")
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--replace", action="store_true",
                    help="remove the module's existing units and their config first (unitcfg.py)")
    a = ap.parse_args()
    os.chdir(ROOT)
    import configure
    dia = a.dia or next((p for p in (os.path.join(ROOT, "analysis", "pdb", "dia"),
                                     os.path.join(configure.main_checkout(), "analysis", "pdb", "dia"))
                         if os.path.exists(os.path.join(p, "c.txt"))), None)
    if not dia:
        sys.exit("bssunit: no DIA2Dump output; pass --dia")
    types = Types(os.path.join(dia, "t.txt"))
    con = contributions(dia)
    starts = [c[0] for c in con]
    targets = reloc_targets(a.relocs)

    untyped = set()
    if a.module:
        mod = a.module.upper()
        mine = [c for c in con if c[2].replace("\\", "/").split("/")[-1].upper() == mod]
        data = [d for d in module_data(dia) if d[3] == mod]
        # The object's .bss: the contribution holding its last uninitialised symbol.
        raw_end = max(c[0] + c[1] for c in con if c[0] < 0x1C898)  # PDB raw data end
        bss = sorted(c for c in mine if c[0] >= raw_end and c[0] < 0x920E0)
        if not bss:
            sys.exit(f"bssunit: {mod} has no .bss contribution")
        # Several .bss sections in one object (a C++ file's COMDAT statics)
        # sit next to each other: one range covers them, since the linker
        # places an object's sections in order. Another object between them
        # would make that impossible.
        for (s0, n0, _), (s1, _, _) in zip(bss, bss[1:]):
            if any(s0 + n0 <= c[0] < s1 and c not in bss for c in con):
                sys.exit(f"bssunit: {mod}'s .bss contributions are not adjacent")
        lo, size = bss[0][0], bss[-1][0] + bss[-1][1] - bss[0][0]
        vars_ = sorted({(o, n, t) for o, n, t, _ in data if lo <= o < lo + size})
        # The object's globals are in g.txt only (s.txt lists its statics).
        have = {o for o, _, _ in vars_}
        for n, o in globals_at(dia).items():
            if lo <= o < lo + size and o not in have:
                vars_.append((o, n, "?"))
                have.add(o)
        vars_.sort()
        # Always C: the data needs C names even when the file was C++.
        unit = a.unit or "src/bss/" + re.sub(r"\.cpp$", ".c", source_of(dia, mod)[len("src/"):])
        if a.replace and a.write:
            import unitcfg
            if not unitcfg.units_of(unit):
                sys.exit(f"bssunit: --replace: {unit} has no units to redraft")
            keep, olddefs = unitcfg.read_defs(unitcfg.units_of(unit))
            unitcfg.remove(unitcfg.units_of(unit))
        # Objects changed size between the PDB's link and retail, so the delta
        # moves a little from object to object. Names an earlier lane placed
        # (symbols.txt) decide it; otherwise it must be the only delta under
        # which (nearly) every variable starts at a referenced address.
        known = {}
        for line in open("config/xbox/symbols.txt", encoding="utf-8"):
            m = sp.SYMBOL_RE.match(line)
            if m:
                known[m.group(1)] = int(m.group(2), 16)
        # (A static's name can repeat in another file, so only nearby deltas count.)
        fixed = {known["_" + n] - o for o, n, _ in vars_ if "_" + n in known} &             set(range(DELTA - 0x40, DELTA + 0x44, 4))
        cands = range(DELTA - 0x40, DELTA + 0x44, 4)
        score = {d: sum(o + d in targets for o, _, _ in vars_) for d in cands}
        top = max(score.values(), default=0)
        tied = [d for d in cands if score[d] == top]
        by_gap = None
        if len(fixed) == 1:
            best = fixed.pop()
        elif score[DELTA] == top and top >= 1:
            # The usual delta explains the references as well as any other.
            best = DELTA
        elif (len(tied) == 1 and top >= score[DELTA] + 2 and top >= len(vars_) - 1
              and top * 4 >= len(vars_) * 3):
            # Code that only touches a struct's fields makes field addresses look
            # like variable starts under a wrong delta (buffile.c's gFileBuf read
            # as 0x18 too high), so another delta must win clearly.
            best = tied[0]
        else:
            # The neighbours settle it: objects' .bss is contiguous in link
            # order, so once the units around it are placed, only a delta
            # that fits the gap between them (and has the most references)
            # is possible.
            owned = sorted((r.start, r.end) for u in sp.load_splits("config/xbox/splits.txt")
                           for r in u.ranges if r.section == sp.BSS)
            gap = None
            for (s0, e0), (s1, _) in zip(owned, owned[1:]):
                if e0 <= lo + DELTA < s1 or e0 <= lo + DELTA + size <= s1:
                    gap = (e0, s1)
            fits = [d for d in cands if gap and gap[0] <= lo + d and lo + d + size <= gap[1]]
            if gap and fits and gap[1] - gap[0] < size + 8 and max(score[d] for d in fits) >= 1:
                best = max(fits, key=lambda d: (score[d], -d))
                by_gap = gap
            else:
                sys.exit(f"bssunit: {mod}: no unambiguous address ({top} of {len(vars_)} referenced "
                         f"at {', '.join(hex(d) for d in tied[:6])}); place it by hand")
        at = lo + best
        hits = score.get(best, sum(o + best in targets for o, _, _ in vars_))
        evidence = (f"{mod}'s .bss, PDB .data+{lo:#x} size {size:#x}; at PDB offset + {best:#x}, "
                    f"{hits} of its {len(vars_)} variables start at a referenced address"
                    + (f", the only fit for the {by_gap[1] - by_gap[0]:#x}-byte gap between the units "
                       f"around it" if by_gap else
                       ", and symbols.txt names fix it" if best not in tied or len(tied) > 1 else ""))
        print("// " + evidence)
    elif a.gap:
        # What the PDB can't place: a variable at every address something
        # refers to (a relocation, C's lbl_, a symbols.txt name), up to the next.
        lo, end_ = (int(v, 16) for v in a.gap)
        at, size = lo, end_ - lo
        import dataunit
        marks = {lo} | {t for t in targets if lo < t < end_} | \
            {c for c in dataunit.src_labels(with_data=True) if lo < c < end_} | \
            {va for va in sp.load_symbols("config/xbox/symbols.txt") if lo < va < end_}
        ms = sorted(marks) + [end_]
        vars_ = []
        for v0, v1 in zip(ms, ms[1:]):
            t = f"unsigned char[{v1 - v0:#X}]".replace("0X", "0x")
            untyped.add(t)  # bytes, packed where they were; C may know the type
            vars_.append((v0, f"lbl_{v0:08X}", t))
        unit = a.unit or f"src/{'common' if lo >= COMMONS else 'bss/unplaced'}/lbl_{lo:08X}.c"
        evidence = (f"{'communal' if lo >= COMMONS else 'objects'} .bss the PDB doesn't place, "
                    f"{lo:#x}-{end_:#x}: a variable at each of its {len(vars_)} referenced addresses")
        print("// " + evidence)
    else:
        if not (a.common and a.at):
            sys.exit("bssunit: --common needs --at")
        g = globals_at(dia)
        if a.common not in g:
            sys.exit(f"bssunit: no global {a.common}")
        i = bisect.bisect_left(starts, g[a.common])
        run = con[i:i + a.count]
        lo, size = run[0][0], run[-1][0] + run[-1][1] - run[0][0]
        byoff = {}
        for n, o in g.items():
            byoff.setdefault(o, n)
        typ = {(o, n): t for o, n, t, _ in module_data(dia)}
        vars_ = []
        for o, sz, _ in run:
            n = byoff.get(o)
            if n is None:
                sys.exit(f"bssunit: no global at PDB offset {o:#x}")
            t = next((t for (oo, nn), t in typ.items() if oo == o and nn == n), None)
            if not t:
                t = f"unsigned char[{sz:#X}]".replace("0X", "0x")
                untyped.add(t)  # its size only: the C may know its type
            vars_.append((o, n, t))
        at = int(a.at, 16)
        unit = a.unit or f"src/common/{a.common}.c"
        hits = sum(at + o - lo in targets for o, _, _ in vars_)
        evidence = (f"communal, PDB .data+{lo:#x} size {size:#x}, placed by hand at {at:#x} "
                    f"(docs/data.md); {hits} of {len(vars_)} start at a referenced address")
        print("// " + evidence)

    # Names: the PDB's, unless symbols.txt already uses one at another address.
    taken = {}
    for line in open("config/xbox/symbols.txt", encoding="utf-8"):
        m = sp.SYMBOL_RE.match(line)
        if m:
            taken[m.group(1)] = int(m.group(2), 16)
    import dataunit
    named_in_c = dataunit.src_labels(with_data=True)  # data tables point into .bss too
    first_name = sp.load_symbols("config/xbox/symbols.txt")
    keep = keep if a.module and a.replace and a.write else []
    olddefs = olddefs if a.module and a.replace and a.write else {}
    kept = False
    ptypes = cdecl.PdbTypes(os.path.join(dia, "t.txt"))
    cext = c_externs()
    typed, structs, headers = {}, [], []
    # An address C names (lbl_ in src/), or a name a lane placed inside a
    # stretch the PDB doesn't type, starts a variable of its own: C has no
    # name plus offset. Holes get their placeholders first, so they are cut too.
    holes, hend = [], lo
    for k, (o, n, t) in enumerate(vars_):
        if (o - hend >= 4 and o - hend >= (o & -o if o else 4)) or (not a.module and o > hend):
            holes.append((hend, f"lbl_{at + hend - lo:08X}", "?"))
        holes.append((o, n, t))
        lay = types.layout(t) if t != "?" else None
        hend = o + (lay[0] if lay else (vars_[k + 1][0] if k + 1 < len(vars_) else lo + size) - o)
    vars_ = holes
    cut = []
    for k, (o, n, t) in enumerate(vars_):
        nxt = vars_[k + 1][0] if k + 1 < len(vars_) else lo + size
        lay = types.layout(t) if t != "?" else None
        va, sz = at + o - lo, lay[0] if lay else nxt - o
        cs = {c for c in named_in_c if va < c < va + sz}
        if not lay:
            cs |= {c for c in first_name if va < c < va + sz}
        if not cs:
            cut.append((o, n, t))
            continue
        cut.append((o, n, "?"))
        cut += [(c - at + lo, f"lbl_{c:08X}", "?") for c in sorted(cs)]
    vars_ = cut
    decls, names = [], []
    end = lo  # PDB offset where the previous variable ends
    for k, (o, n, t) in enumerate(vars_):
        va = at + o - lo
        if (o - end >= 4 and o - end >= (o & -o if o else 4)) or (not a.module and o > end):
            # A hole wider than alignment explains: a static the PDB doesn't
            # record. A placeholder keeps the layout; asm already calls it lbl_.
            # Between communal variables it is the linker's alignment padding
            # (16 bytes or more to 32), which a placeholder states exactly.
            fva = at + end - lo
            decls.append(f"{PACKED}unsigned char lbl_{fva:08X}[{o - end:#x}] = {{0}}; /* not in the PDB */")
            names.append((f"lbl_{fva:08X}", end - lo, o - end, fva, 1))
        # A function's static gets an address suffix, unless a lane already
        # gave it its plain name here; C that calls it lbl_ keeps that name.
        plain = n.rstrip("@")
        cname = plain if taken.get("_" + plain, None if n.endswith("@") else va) == va \
            else f"{plain}_{va:08X}"
        if va in named_in_c and taken.get("_" + plain) != va:
            cname = f"lbl_{va:08X}"
        if va in first_name and re.match(r"_[A-Za-z_]\w*$", first_name[va]):
            cname = first_name[va][1:]  # the name it already has, so a redraft keeps it
        span = (vars_[k + 1][0] if k + 1 < len(vars_) else lo + size) - o
        d, sz, al = declare(cname, t, types, span)
        if t in untyped and d.startswith("unsigned char "):
            d = PACKED + d  # a communal variable's size only: packed as the linker placed it
        inside = sorted(c for c in named_in_c if va < c < va + sz)
        if inside:
            sys.exit(f"bssunit: C names lbl_{inside[0]:08X}, inside {cname}; "
                     "give it a symbols.txt name or split the variable by hand")
        if cname in olddefs and olddefs[cname] != d:
            d, kept = olddefs[cname], True  # a lane's retype; the compile check holds it to the layout
        else:
            td = typed_decl(cname, t, ptypes, cext, pdb_typed=t not in untyped)
            if td:
                prefix = d[:d.index("__declspec")] + d[d.index("__declspec"):].split(") ")[0] + ") " \
                    if d.startswith("__declspec") else ""
                typed[len(decls)] = (prefix + td[0], td[1], td[2])
        decls.append(d)
        names.append((cname, o - lo, sz, va, al))
        end = o + sz
    maxal = max(al for *_, al in names)
    if at % min(maxal, 8):
        sys.exit(f"bssunit: {at:#x} is not {maxal}-byte aligned")

    path = re.sub(r"^src/(bss|common)/", "", unit)
    if a.module:
        head = (f"/* Uninitialised data of {path}, at the sizes shell3D.pdb gives.\n"
                " * Explicit zero initialisers keep them in this object's .bss (docs/build.md,\n"
                " * \"Data units\"). They were file statics; they stay external while\n"
                " * the code that uses them is asm. */\n")
    elif a.gap:
        head = ("/* Uninitialised data the PDB doesn't place (docs/data.md, \"Unplaced\n"
                " * .bss\"): a variable at each address something refers to, up to the next,\n"
                " * as bytes where nothing says the type. Their boundaries are the\n"
                " * references', not the original variables'. */\n")
    else:
        head = ("/* Communal, at the size shell3D.pdb gives; the linker allocated it after\n"
                " * every object's own .bss. The explicit zero initialiser keeps it in this\n"
                " * object's .bss (docs/build.md, \"Data units\"). */\n")
    if kept and keep:
        head += "\n" + "\n".join(keep) + "\n"
    plain_head = head
    def with_types(use):
        """The unit's head and definitions with the variables in `use` typed."""
        hdrs, sts = [], []
        for k in sorted(use):
            sts += [s for s in typed[k][1] if s not in sts]
            if typed[k][2] and typed[k][2] not in hdrs:
                hdrs.append(typed[k][2])
        h = head + ("\n" if hdrs else "") + "".join(f'#include "{x}"\n' for x in hdrs) + \
            ("\n" + "\n\n".join(sts) + "\n" if sts else "")
        return h, [typed[k][0] if k in use else d for k, d in enumerate(decls)]

    def lays_out(h, ds):
        got, got_size = compile_offsets(h + "\n" + "\n".join(ds) + "\n", fail_ok=True)
        return got is not None and got_size == size and all(got.get(n) == off for n, off, *_ in names)

    if typed:
        # Addresses in their own types (docs/data.md, "Pointer types in data
        # units"), with the structs and headers they need. Each one that
        # doesn't compile to the PDB's layout stays words, as before.
        use = set(typed)
        if not lays_out(*with_types(use)):
            use = set()
            for k in sorted(typed):
                if lays_out(*with_types(use | {k})):
                    use.add(k)
        head, decls = with_types(use)
    c_text = head + "\n" + "\n".join(decls) + "\n"
    got, got_size = compile_offsets(c_text)
    bad = [(n, off, got.get(n)) for n, off, *_ in names if got.get(n) != off]
    if not bad and got_size < size:
        # Bytes after the last named variable: a static the PDB has no record
        # of. It gets a placeholder name, as asm already calls it.
        # Addresses C names inside it start pieces of their own.
        tail_lo, tail_hi = at + got_size, at + size
        edges = [tail_lo] + sorted(c for c in named_in_c if tail_lo < c < tail_hi) + [tail_hi]
        for p0, p1 in zip(edges, edges[1:]):
            decls.append(f"{PACKED}unsigned char lbl_{p0:08X}[{p1 - p0:#x}] = {{0}}; /* not in the PDB */")
            names.append((f"lbl_{p0:08X}", p0 - at, p1 - p0, p0, 1))
        c_text = head + "\n" + "\n".join(decls) + "\n"
        got, got_size = compile_offsets(c_text)
        bad = [(n, off, got.get(n)) for n, off, *_ in names if got.get(n) != off]
    if bad or got_size != size:
        print(c_text)
        for n, want, g in bad:
            print(f"bssunit: {n} at .bss+{g}, PDB +{want:#x}")
        sys.exit(f"bssunit: layout differs (.bss {got_size:#x}, PDB {size:#x})")
    split = f"\n{unit}:\n\t.bss        start:0x{at:08X} end:0x{at + size:08X}\n"
    # Names already in symbols.txt at their address (an earlier lane's) stay as they are.
    syms = [f"_{n} = .data:0x{va:08X}; // type:object size:0x{sz:X} scope:global area:game\n"
            for n, off, sz, va, al in names
            if taken.get("_" + n) != va]
    print(c_text + "\n// splits.txt" + split + "// symbols_manual.txt\n" + "".join(syms), end="")
    for other in sp.load_splits("config/xbox/splits.txt"):
        for r in other.ranges:
            if r.section == sp.BSS and r.start < at + size and at < r.end:
                sys.exit(f"bssunit: {at:#x}-{at + size:#x} overlaps {other.name} ({r}); "
                         "one of the two addresses is wrong")
    if a.write:
        if os.path.exists(unit):
            sys.exit(f"bssunit: {unit} exists; merge by hand")
        os.makedirs(os.path.dirname(unit), exist_ok=True)
        with open(unit, "w", newline="\n") as f:
            f.write(c_text)
        with open("config/xbox/splits.txt", "a", newline="\n") as f:
            f.write(split)
        with open("config/xbox/symbols_manual.txt", "a", newline="\n") as f:
            f.write(f"\n// {unit}: {evidence}\n" + "".join(syms))
        insert_symbols("config/xbox/symbols.txt", syms)
        print(f"// wrote {unit}, its splits.txt range and its symbols")
    return 0


def insert_symbols(path, lines):
    """Add symbol lines to symbols.txt among its .data symbols, by address,
    as pdbmap.py would merge them from symbols_manual.txt."""
    with open(path, encoding="utf-8") as f:
        old = f.readlines()
    addr = re.compile(r"\S+ = \.data:0x([0-9A-F]+);")
    for line in lines:
        va = int(addr.match(line).group(1), 16)
        idx = [i for i, l in enumerate(old) if addr.match(l)]
        pos = next((i for i in idx if int(addr.match(old[i]).group(1), 16) > va),
                   idx[-1] + 1 if idx else len(old))
        old.insert(pos, line)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.writelines(old)


if __name__ == "__main__":
    sys.exit(main())
