#!/usr/bin/env python3
"""Draft initialised-data units from shell3D.pdb: an object's .data written
as C tables, at its exact bytes.

    python tools/scripts/dataunit.py --module OPTIONS.OBJ [--write]

The owner's rule for initialised data: numeric and pointer tables become C,
strings stay asm. So the object's variables (s.txt statics and g.txt
globals inside its PDB .data contribution) are split into runs: a variable
whose bytes hold text, or a pointer to a name C can't spell (a C++ or
__stdcall name), ends a run and stays in asm; every other run of
neighbouring variables becomes a unit, src/data/<source path> (then
<stem>.2.c, ...). Values come from the XBE: numbers in their PDB types,
pointers as `(unsigned int)&name + addend` from the recovered relocations
(build/xbox/relocs.txt, so run a matching build first).

The address is the PDB offset plus the delta under which the most variable
starts are referenced, unless names in symbols.txt fix it, as in
bssunit.py. Each run is compiled with configure.py's flags and its .data
bytes and relocations are compared with the XBE's before anything is
written; the build's hash then checks every byte.
"""

import argparse
import bisect
import os
import re
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
sys.path.insert(0, ROOT)
import bssunit as bu  # noqa: E402
import cdecl  # noqa: E402
import splits as sp  # noqa: E402
from xbe import Xbe  # noqa: E402

RAW_END = 0x1C898            # end of the PDB's initialised .data
DELTAS = range(0x116268, 0x1162EC, 4)  # the usual delta, give or take 0x40
USUAL = 0x1162A8             # PDB .data offset to XBE VA for most objects (34 of 40)
INT_TYPES = {"char": "b", "signed char": "b", "unsigned char": "B", "bool": "B",
             "short": "h", "unsigned short": "H", "wchar_t": "H", "int": "i",
             "unsigned int": "I", "long": "i", "unsigned long": "I",
             "__int64": "q", "unsigned __int64": "Q"}
C_NAME = re.compile(r"_[A-Za-z_][A-Za-z0-9_]*$")


def looks_like_text(b):
    """True when the bytes hold a NUL-terminated run of 4+ printable characters."""
    return re.search(rb"[\x20-\x7e\t\n\r]{4,}\x00", bytes(b)) is not None


def c_float(v, fmt):
    """A literal that reads back as exactly these bits, or None."""
    x = struct.unpack("<" + fmt, v)[0]
    if x != x or x in (float("inf"), float("-inf")):
        return None
    for prec in range(6, 18):
        s = f"{x:.{prec}g}"
        if struct.pack("<" + fmt, float(s)) == v:
            if "e" not in s and "." not in s:
                s += ".0"
            return s + ("f" if fmt == "f" else "")
    return None


def element(typ, types):
    """(element C type, struct format or None, count) for a PDB type."""
    t = re.sub(r"^(const |volatile )*", "", typ)
    m = re.match(r"(.*)\[0x([0-9A-F]+)\]$", t)
    base, n = (m.group(1), int(m.group(2), 16)) if m else (t, 1)
    base = re.sub(r"^(const |volatile )*", "", base)
    if base in ("float", "double"):
        return base, "f" if base == "float" else "d", n
    if base in INT_TYPES:
        return base, INT_TYPES[base], n
    if base.endswith("*") or base.startswith("enum "):
        return "unsigned int", "I", n
    return None, None, n


def typed_data(cname, t, lay, b, va, sz, refs_, ptypes):
    """The variable in a type that holds its addresses: its PDB type when that
    has pointers, or `char *x[N]` when every word is an address or 0.
    (definition, struct definitions) or None."""
    def pointer(site):
        r = refs_.get(site)
        if r is None:
            return None
        nm, ad = r
        return f"(char *)&{nm[1:]}" + (f" + {ad:#x}" if ad else "")
    if lay and t != "?" and ptypes.has_pointer(t) and ptypes.layout(t):
        d = ptypes.declarator(t, cname)
        structs = ptypes.needed_structs(t)
        init = ptypes.initializer(t, b, va, pointer)
        if d and structs is not None and init is not None:
            return f"{d} = {init};", structs
    if refs_ and sz % 4 == 0 and all((va + k in refs_) or not any(b[k:k + 4])
                                     for k in range(0, sz, 4)):
        vals = [pointer(va + k) or "0" for k in range(0, sz, 4)]
        note = "not in the PDB; " if t == "?" else f"{t}; "
        return (f"char *{cname}[{sz // 4:#x}] = {{{', '.join(vals)}}}; /* {note}every word is "
                "an address or 0, so a pointer table */"), []
    return None


def src_labels(with_data=False):
    """Addresses that C outside src/data (or anywhere, with_data) names as
    lbl_XXXXXXXX."""
    out = set()
    for d, _, files in os.walk(os.path.join(ROOT, "src")):
        if not with_data and os.path.relpath(d, ROOT).replace("\\", "/").startswith("src/data"):
            continue
        for f in files:
            if f.endswith((".c", ".cpp", ".h")):
                with open(os.path.join(d, f), encoding="utf-8", errors="replace") as fh:
                    out.update(int(m, 16) for m in re.findall(r"\blbl_([0-9A-F]{8})\b", fh.read()))
    for d, _, files in os.walk(os.path.join(ROOT, "include")):
        for f in files:
            with open(os.path.join(d, f), encoding="utf-8", errors="replace") as fh:
                out.update(int(m, 16) for m in re.findall(r"\blbl_([0-9A-F]{8})\b", fh.read()))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--dia")
    ap.add_argument("--module", required=True)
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
    x = Xbe.load(configure.find_orig(None))
    data = x.section(".data")
    types = bu.Types(os.path.join(dia, "t.txt"))
    mod = a.module.upper()
    keep, olddefs = [], {}
    if a.replace and a.write:
        import unitcfg
        src0 = bu.source_of(dia, mod)
        if src0:
            if not unitcfg.units_of("src/data/" + re.sub(r"\.cpp$", ".c", src0[len("src/"):])):
                sys.exit(f"dataunit: --replace: {mod} has no units to redraft")
            keep, olddefs = unitcfg.read_defs(unitcfg.units_of(
                "src/data/" + re.sub(r"\.cpp$", ".c", src0[len("src/"):])))
            unitcfg.remove(unitcfg.units_of("src/data/" + re.sub(r"\.cpp$", ".c", src0[len("src/"):])))
    mine = [c for c in bu.contributions(dia) if c[0] < RAW_END and
            c[2].replace("\\", "/").split("/")[-1].upper() == mod]
    if len(mine) != 1:
        sys.exit(f"dataunit: {mod} has {len(mine)} initialised .data contributions; one expected")
    lo, size, _ = mine[0]
    vars_ = sorted({(o, n, t) for o, n, t, m in bu.module_data(dia) if m == mod and lo <= o < lo + size})
    have = {o for o, _, _ in vars_}
    for n, o in bu.globals_at(dia).items():
        if lo <= o < lo + size and o not in have:
            vars_.append((o, n, "?"))
            have.add(o)
    vars_.sort()
    if not vars_:
        sys.exit(f"dataunit: {mod}: no variables recorded")

    sites, targets = {}, set()
    for line in open(a.relocs):
        p = line.split()
        if len(p) == 3 and p[0].startswith("0x"):
            s, t = int(p[0], 16), int(p[2], 16)
            targets.add(t)
            if p[1] == "dir32":
                sites[s] = t
    symbols = sp.load_symbols("config/xbox/symbols.txt")
    known = {n: va for va, n in symbols.items()}
    fixed = {known["_" + n] - o for o, n, _ in vars_ if "_" + n in known} & set(DELTAS)
    score = {d: sum(o + d in targets for o, _, _ in vars_) for d in DELTAS}
    top = max(score.values())
    tied = [d for d in DELTAS if score[d] == top]
    if len(fixed) == 1:
        delta = fixed.pop()
    elif score[USUAL] == top and top >= 1:
        delta = USUAL  # the usual delta explains the references as well as any
    elif (len(tied) == 1 and top >= score[USUAL] + 2 and top >= 2
          and top * 4 >= len(vars_) * 3):
        delta = tied[0]
    else:
        sys.exit(f"dataunit: {mod}: no unambiguous address ({top} of {len(vars_)} referenced)")
    at = lo + delta
    print(f"// {mod}: .data PDB +{lo:#x} size {size:#x} at {at:#x} (delta {delta:#x}), "
          f"{top} of {len(vars_)} variables referenced")

    # Who defines what: compiled units define their own names; a target inside
    # one without a name is the nearest name below plus an addend (split.py).
    units = sp.plan(x, sp.load_splits("config/xbox/splits.txt"), ROOT)
    owned = sorted((r.start, r.end, u) for u in units for r in u.ranges)
    starts = [o[0] for o in owned]
    addrs = sorted(symbols)

    def ref(t):
        if t in symbols:
            return symbols[t], 0
        i = bisect.bisect_right(starts, t) - 1
        if i >= 0 and owned[i][0] <= t < owned[i][1] and owned[i][2].source:
            j = bisect.bisect_right(addrs, t) - 1
            if j >= 0 and addrs[j] >= owned[i][0]:
                return symbols[addrs[j]], t - addrs[j]
        return f"_lbl_{t:08X}", 0

    def raw(va, n):
        return data.data[va - data.vaddr: va - data.vaddr + n]

    # Variables in C, or None for the ones that stay asm.
    taken = {}
    for line in open("config/xbox/symbols.txt", encoding="utf-8"):
        m = sp.SYMBOL_RE.match(line)
        if m:
            taken.setdefault(m.group(1), int(m.group(2), 16))
    # Holes wider than alignment explains hold data the PDB doesn't record
    # (often a string literal): a placeholder named as asm names it.
    filled, end = [], lo
    for k, (o, n, t) in enumerate(vars_):
        if o - end >= 4:  # cl pads at most to 4 here, so wider gaps hold bytes
            filled.append((end, f"lbl_{at + end - lo:08X}", "?"))
        filled.append((o, n, t))
        lay = types.layout(t) if t != "?" else None
        nxt = vars_[k + 1][0] if k + 1 < len(vars_) else lo + size
        end = o + (lay[0] if lay else nxt - o)
    if lo + size - end >= 4:
        filled.append((end, f"lbl_{at + end - lo:08X}", "?"))
    # C refers to an address by name, so an address that C code or another
    # data table points at inside a variable splits the variable there: asm
    # copes with name plus addend, C needs the lbl_ name to exist.
    named_in_c = src_labels()
    need = set(named_in_c)
    for s, t in sites.items():
        if data.vaddr <= s < data.vaddr + data.raw_size:
            need.add(t)
    vars_ = []
    for k, (o, n, t) in enumerate(filled):
        lay = types.layout(t) if t != "?" else None
        nxt = filled[k + 1][0] if k + 1 < len(filled) else lo + size
        sz = lay[0] if lay else nxt - o
        va = at + o - lo
        cuts = {c for c in need if va < c < va + sz and c not in symbols}
        if t == "?":
            # A stretch the PDB doesn't type: a name a lane placed inside it
            # starts a variable of its own (gameoption_options).
            cuts |= {c for c in symbols if va < c < va + sz}
        cuts = sorted(cuts)
        if not cuts:
            vars_.append((o, n, t))
            continue
        vars_.append((o, n, "?"))
        vars_ += [(c - at + lo, f"lbl_{c:08X}", "?") for c in cuts]
    # .data ranges other units own (a code unit took its file's tables over).
    others = [(r.start, r.end, u.name) for u in sp.load_splits("config/xbox/splits.txt")
              for r in u.ranges if r.section == ".data" and not u.name.startswith("src/data/")]
    decls, handed = [], set()
    ptypes = cdecl.PdbTypes(os.path.join(dia, "t.txt"))
    typed, typed_structs = {}, {}    # cname -> typed definition, its struct definitions
    for k, (o, n, t) in enumerate(vars_):
        va = at + o - lo
        nxt = vars_[k + 1][0] if k + 1 < len(vars_) else lo + size
        lay = types.layout(t) if t != "?" else None
        sz = lay[0] if lay else nxt - o
        al = lay[1] if lay else (4 if sz % 4 == 0 else 1)
        # A function's static gets an address suffix, unless a lane already
        # gave it its plain name at this address.
        plain = n.rstrip("@")
        cname = plain if taken.get("_" + plain, None if n.endswith("@") else va) == va \
            else f"{plain}_{va:08X}"
        if va in named_in_c and va not in symbols:
            cname = f"lbl_{va:08X}"  # what the C that uses it calls it
        elif va in symbols and C_NAME.match(symbols[va]):
            cname = symbols[va][1:]  # the name it already has, so a redraft keeps it
        b = raw(va, sz)
        why = None
        # Numbers and pointers by type are never text, whatever their bytes spell.
        numeric = lay is not None and element(t, types)[0] not in (None, "char", "signed char",
                                                                     "unsigned char")
        if not numeric and looks_like_text(b):
            why = "text"
        taker = next((u for s0, e0, u in others if s0 < va + sz and va < e0), None)
        if taker:
            why = f"{taker}'s, a code unit that took it over"
        if not why and va in symbols and not C_NAME.match(symbols[va]):
            why = f"its name {symbols[va]} is one C can't define"
        if not why and not any(b) and not any(s in sites for s in range(va, va + sz)):
            why = "all zeros, which cl would put in .bss"
        my_sites = [s for s in range(va, va + sz) if s in sites]
        if not why and any((s - va) % 4 for s in my_sites):
            why = "unaligned pointer"
        # A variable the PDB types as numbers holds no pointers: a recovered
        # "pointer" there is a pair of shorts or a constant that hit the image.
        base = re.sub(r"\[0x[0-9A-F]+\]$", "", re.sub(r"^(const |volatile )*", "", t))
        if lay and re.sub(r"^(const |volatile )*", "", base) in INT_TYPES.keys() | {"float", "double"}:
            my_sites = []
        refs_ = {s: ref(sites[s]) for s in my_sites}
        if not why and any(not C_NAME.match(r[0]) for r in refs_.values()):
            why = "pointer to a name C can't spell"
        decl = None
        if not why:
            ctype, fmt, cnt = element(t, types) if lay else (None, None, 1)
            if ctype and fmt and not (refs_ and fmt != "I") and struct.calcsize(fmt) * cnt == sz:
                w = struct.calcsize(fmt)
                vals = []
                for e in range(cnt):
                    s = va + e * w
                    if s in refs_:
                        nm, ad = refs_[s]
                        vals.append(f"(unsigned int)&{nm[1:]}" + (f" + {ad:#x}" if ad else ""))
                    elif fmt in "fd":
                        lit = c_float(b[e * w:(e + 1) * w], fmt)
                        if lit is None:
                            break
                        vals.append(lit)
                    else:
                        vals.append(str(struct.unpack("<" + fmt, b[e * w:(e + 1) * w])[0]))
                else:
                    decl = (f"{ctype} {cname}" + (f"[{cnt:#x}]" if lay and "[" in t else "")
                            + " = " + (vals[0] if not ("[" in t) else "{" + ", ".join(vals) + "}") + ";")
            if decl is None:
                # Anything else as words (or halves, bytes) of its alignment.
                w = 4 if al >= 4 and sz % 4 == 0 else 2 if al >= 2 and sz % 2 == 0 else 1
                if refs_ and w != 4:
                    why = "pointer in a packed struct"
                else:
                    ctype = {4: "unsigned int", 2: "unsigned short", 1: "unsigned char"}[w]
                    vals = []
                    for e in range(sz // w):
                        s = va + e * w
                        if s in refs_:
                            nm, ad = refs_[s]
                            vals.append(f"(unsigned int)&{nm[1:]}" + (f" + {ad:#x}" if ad else ""))
                        else:
                            vals.append(f"{int.from_bytes(b[e * w:(e + 1) * w], 'little'):#x}")
                    decl = (f"{ctype} {cname}[{sz // w:#x}] = {{{', '.join(vals)}}};"
                            f" /* {t if t != '?' else 'type not in the PDB'} */")
        if decl is not None and cname not in olddefs:
            td = typed_data(cname, t, lay, b, va, sz, refs_, ptypes)
            if td:
                typed[cname], typed_structs[cname] = td
        if decl is not None and cname in olddefs and olddefs[cname] != decl:
            decl = olddefs[cname]  # a lane's retype; the compile check holds it to the bytes
            handed.add(cname)
        decls.append((o, cname, sz, va, decl, why, refs_))

    runs, cur = [], []
    for d in decls:
        if d[4] is None:
            print(f"//   {d[1]} stays asm: {d[5]}")
            if cur:
                runs.append(cur)
            cur = []
        else:
            cur.append(d)
    if cur:
        runs.append(cur)
    src = bu.source_of(dia, mod)
    base = "src/data/" + re.sub(r"\.cpp$", ".c", src[len("src/"):])
    out = []
    for k, run in enumerate(runs):
        r_lo, r_hi = run[0][3], run[-1][3] + run[-1][2]
        if r_hi - r_lo < 16:
            print(f"//   run at {r_lo:#x} is under 16 bytes; stays asm")
            continue
        if r_lo % 4:
            print(f"//   run at {r_lo:#x} is not 4-byte aligned; stays asm")
            continue
        unit = base if not out else base[:-2] + f".{len(out) + 1}.c"
        ext = sorted({nm for d in run for nm, _ in d[6].values()} - {"_" + d[1] for d in run})

        def text(use_types):
            """The run's C, with the variables in the set use_types typed."""
            structs = []
            for d in run:
                if d[1] in use_types and d[1] in typed:
                    structs += [s for s in typed_structs[d[1]] if s not in structs]
            return (f"/* Initialised data of {src[len('src/'):]}, from the retail XBE at the layout\n"
                    " * shell3D.pdb gives: numbers in their PDB types, pointers through the\n"
                    " * names asm uses (docs/data.md). Text stays in asm. */\n\n"
                    # A lane's includes and types come back with its retyped definitions.
                    + ("\n".join(keep) + "\n\n" if keep and any(d[1] in handed for d in run) else "")
                    + "".join(f"extern char {e[1:]}[];\n" for e in ext) + ("\n" if ext else "")
                    + ("\n\n".join(structs) + "\n\n" if structs else "")
                    + "\n".join(typed[d[1]] if d[1] in use_types and d[1] in typed else d[4]
                                for d in run)
                    + "\n")
        # Addresses in their own types (docs/data.md, "Pointer types in data
        # units"); each one that doesn't give the bytes stays words, as before.
        mine = {d[1] for d in run if d[1] in typed}
        c = text(mine)
        ok, msg = check(c, run, r_lo, r_hi - r_lo, raw(r_lo, r_hi - r_lo))
        if not ok and mine:
            use = set()
            for name in sorted(mine):
                if check(text(use | {name}), run, r_lo, r_hi - r_lo, raw(r_lo, r_hi - r_lo))[0]:
                    use.add(name)
            c = text(use)
            ok, msg = check(c, run, r_lo, r_hi - r_lo, raw(r_lo, r_hi - r_lo))
        if not ok:
            if os.environ.get("DATAUNIT_DUMP"):
                open(os.environ["DATAUNIT_DUMP"], "w").write(c)
            print(f"//   run {r_lo:#x}-{r_hi:#x}: {msg}; stays asm")
            continue
        out.append((unit, r_lo, r_hi, c, run))
    for unit, r_lo, r_hi, c, run in out:
        print(c + f"// splits.txt\n{unit}:\n\t.data       start:0x{r_lo:08X} end:0x{r_hi:08X}\n")
    if a.write and out:
        for unit, r_lo, r_hi, c, run in out:
            for other in sp.load_splits("config/xbox/splits.txt"):
                for r in other.ranges:
                    if r.section == ".data" and r.start < r_hi and r_lo < r.end:
                        sys.exit(f"dataunit: {unit} overlaps {other.name}")
            if os.path.exists(unit):
                sys.exit(f"dataunit: {unit} exists")
            os.makedirs(os.path.dirname(unit), exist_ok=True)
            with open(unit, "w", newline="\n") as f:
                f.write(c)
            with open("config/xbox/splits.txt", "a", newline="\n") as f:
                f.write(f"\n{unit}:\n\t.data       start:0x{r_lo:08X} end:0x{r_hi:08X}\n")
            syms = [f"_{d[1]} = .data:0x{d[3]:08X}; // type:object size:0x{d[2]:X} scope:global area:game\n"
                    for d in run if taken.get("_" + d[1]) != d[3]]
            with open("config/xbox/symbols_manual.txt", "a", newline="\n") as f:
                f.write(f"\n// {unit}: {mod}'s .data, PDB +{lo:#x}, at PDB offset + {delta:#x}\n"
                        + "".join(syms))
            bu.insert_symbols("config/xbox/symbols.txt", syms)
            print(f"// wrote {unit}")
    return 0


def check(c_text, run, va, size, want):
    """Compile the run and compare its .data with the XBE's bytes."""
    import configure
    cl = configure.find_tool(None, "GDL_CL", os.path.join("tools", "msvc7.0", "Bin", "CL.EXE"))
    sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
    with tempfile.TemporaryDirectory() as d:
        src, obj = os.path.join(d, "u.c"), os.path.join(d, "u.obj")
        with open(src, "w") as f:
            f.write(c_text)
        inc = [f"/I{os.path.join(ROOT, 'include')}", f"/I{os.path.join(os.path.dirname(os.path.dirname(cl)), 'Include')}"]
        p = subprocess.run([cl] + configure.CFLAGS.split() + inc + [f"/Fo{obj}", src],
                           capture_output=True, text=True)
        if p.returncode:
            return False, "cl failed: " + " ".join(l for l in p.stdout.splitlines() if "error" in l)[:200]
        with open(obj, "rb") as f:
            b = f.read()
    nsec, = struct.unpack_from("<H", b, 2)
    opt, = struct.unpack_from("<H", b, 16)
    for k in range(nsec):
        o = 20 + opt + 40 * k
        if b[o:o + 8].rstrip(bytes(1)) != b".data":
            continue
        sz, ptr, rptr = struct.unpack_from("<III", b, o + 16)
        nrel, = struct.unpack_from("<H", b, o + 32)
        got = bytearray(b[ptr:ptr + sz])
        if sz != size:
            return False, f".data is {sz:#x} bytes, want {size:#x}"
        rel = {struct.unpack_from("<I", b, rptr + 10 * i)[0] for i in range(nrel)}
        exp = {s - va for d in run for s in d[6]}
        if rel != exp:
            return False, "relocations at other offsets"
        for off in rel:  # stored bytes are addends; compare the rest
            got[off:off + 4] = want[off:off + 4]
        if bytes(got) != bytes(want):
            i = next(i for i in range(sz) if got[i] != want[i])
            return False, f"byte {i:#x} differs"
        return True, ""
    return False, "no .data section"


if __name__ == "__main__":
    sys.exit(main())
