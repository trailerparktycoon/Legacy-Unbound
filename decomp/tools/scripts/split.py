"""Split the original XBE into per-unit COFF objects.

Every unit that isn't compiled becomes an object holding its original
bytes, one COFF section per range. Recovered relocations (relocs.py) turn
the absolute addresses and cross-unit branches in those bytes into COFF
relocations against symbols, with the stored bytes zeroed, so the linker
writes the addresses back. That keeps the matching build byte-identical and
lets a unit move, or be replaced by C that defines the same symbols.

Symbols: a target with a name in symbols.txt is referenced by that name;
any other target gets `_lbl_XXXXXXXX`, the COFF name of a C symbol
`lbl_XXXXXXXX` at that VA. The asm unit that owns an address defines every
name there. Compiled units must define the names asm refers to inside them.
A target inside a compiled unit with no name of its own (a member of a
struct, an element of an array) is referenced as the nearest symbols.txt
name below it in the same range, plus an addend; with none, the reference
is reported: it means the C needs that name.

`.bss` ranges (the zero fill of .data) become uninitialised sections named
`.data$zz`, which the linker places after all of .data in command-line order.

    python tools/scripts/split.py --xbe X --splits S [--symbols Y]
        [--compiled LIST] [--relocs OVERRIDES | --no-relocs] --out DIR
"""

import argparse
import bisect
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import coff  # noqa: E402
import relocs as rl  # noqa: E402
import splits as sp  # noqa: E402
from xbe import Xbe  # noqa: E402

ENTRY_SYMBOL = "__xbe_entry"  # /ENTRY:_xbe_entry; the linker adds the underscore
# Header targets besides the entry: mkxbe.py reads where they landed from the
# link map, so a non-matching image's header points at them.
HEADER_SYMBOLS = {"tls_addr": "__xbe_tls", "kernel_thunk": "__xbe_thunks"}
KINDS = {rl.DIR32: coff.REL_I386_DIR32, rl.REL32: coff.REL_I386_REL32}


class Owners:
    """Which unit and which of its object sections own each address."""

    def __init__(self, x, units):
        self.spans = []  # (start, end, unit, key) with key ("range", i) or ("tail", name)
        for u in units:
            for i, r in enumerate(u.ranges):
                self.spans.append((r.start, r.end, u, ("range", i)))
            for name, size in u.tails.items():
                s = x.section(sp.host(name))
                self.spans.append((s.vaddr + s.raw_size, s.vaddr + s.raw_size + size, u, ("tail", name)))
        self.spans.sort(key=lambda t: t[0])
        self.starts = [t[0] for t in self.spans]
        self.ends = {s.vaddr + s.vsize for s in sp.linked_sections(x)}

    def find(self, va):
        """(unit, key, offset), or None for addresses outside every unit."""
        i = bisect.bisect_right(self.starts, va) - 1
        if i >= 0:
            st, en, u, key = self.spans[i]
            if va < en or (va == en and va in self.ends):  # one past a section's end
                return u, key, va - st
        return None


def label(symbols, va):
    return symbols.get(va) or f"_lbl_{va:08X}"  # C sees lbl_XXXXXXXX


class Resolver:
    """The symbol and addend that a relocation to an address refers to."""

    def __init__(self, symbols, owners, compiled):
        self.symbols, self.owners, self.compiled = symbols, owners, compiled
        self.addrs = sorted(symbols)

    def __call__(self, va):
        if va in self.symbols:
            return self.symbols[va], 0
        o = self.owners.find(va)
        if o is not None and o[0].name in self.compiled:
            i = bisect.bisect_right(self.addrs, va) - 1
            if i >= 0:
                base = self.addrs[i]
                b = self.owners.find(base)
                if b is not None and b[0] is o[0] and b[1] == o[1]:
                    return self.symbols[base], va - base
        return label(self.symbols, va), 0


def range_flags(x, r):
    """(executable, writable, uninitialised) for one of a unit's ranges."""
    if r.section == sp.BSS:
        return False, True, True
    return sp.object_flags(x, r.section) + (False,)


def unit_object(x, u, ctx):
    symbols, sites, owners, entry, labels, resolve, ctx_aliases = ctx
    w = coff.ObjectWriter()
    idx = {}
    for i, r in enumerate(u.ranges):
        exe, wr, uninit = range_flags(x, r)
        if uninit:
            idx[("range", i)] = w.add_section(sp.BSS_OBJ_SECTION, coff.characteristics(
                exe, wr, uninit=True), None, r.end - r.start)
            continue
        s = x.section(sp.host(r.section))
        data = bytearray(s.data[r.start - s.vaddr: r.end - s.vaddr])
        idx[("range", i)] = w.add_section(r.section, coff.characteristics(exe, wr), data)
        # Store each site's addend (almost always zero); the linker adds the address.
        for site in sites.slice(r.start, r.end - 3):
            kind, t = sites.map[site]
            name, addend = resolve(t)
            o = site - r.start
            data[o:o + 4] = (addend & 0xFFFFFFFF).to_bytes(4, "little")
            w.add_reloc(idx[("range", i)], o, w.ref(name), KINDS[kind])
    for name, size in u.tails.items():
        exe, wr = sp.object_flags(x, name)
        idx[("tail", name)] = w.add_section(name, coff.characteristics(exe, wr), bytes(size))
    for va, key, off in labels.get(id(u), []):
        fn = key[0] == "range" and range_flags(x, u.ranges[key[1]])[0]
        w.add_symbol(label(symbols, va), idx[key], off, function=fn)
        for alias in ctx_aliases.get(va, ()):
            w.add_symbol(alias, idx[key], off, function=fn)
    if id(u) in labels.get("entry", {}):
        key, off = labels["entry"][id(u)]
        w.add_symbol(ENTRY_SYMBOL, idx[key], off, function=True)
    for name, (key, off) in labels.get("header", {}).get(id(u), {}).items():
        w.add_symbol(name, idx[key], off)
    # Data was edited in place through the bytearrays; store the final bytes.
    w.sections = [(n, f, bytes(d) if d is not None else None, sz) for n, f, d, sz in w.sections]
    return w


class Sites:
    def __init__(self, m):
        self.map = m
        self.keys = sorted(m)

    def slice(self, lo, hi):
        """Sites with lo <= site <= hi."""
        return self.keys[bisect.bisect_left(self.keys, lo): bisect.bisect_right(self.keys, hi)]


def write_if_changed(w, path):
    tmp = path + ".tmp"
    w.write(tmp)
    if os.path.exists(path):
        with open(tmp, "rb") as a, open(path, "rb") as b:
            same = a.read() == b.read()
        if same:
            os.remove(tmp)
            return
    os.replace(tmp, path)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--xbe", required=True)
    ap.add_argument("--splits", required=True)
    ap.add_argument("--symbols")
    ap.add_argument("--compiled", help="file listing the units that are compiled, not split")
    ap.add_argument("--relocs", help="config/xbox/relocs.txt overrides")
    ap.add_argument("--no-relocs", action="store_true", help="raw bytes only; units can't move")
    ap.add_argument("--report", help="write the recovered relocations here")
    ap.add_argument("--out", required=True, help="directory for the asm unit objects")
    ap.add_argument("--stamp", help="file to touch when done")
    a = ap.parse_args()

    x = Xbe.load(a.xbe)
    units = sp.plan(x, sp.load_splits(a.splits))
    compiled = set()
    if a.compiled and os.path.exists(a.compiled):
        with open(a.compiled) as f:
            compiled = {l.strip() for l in f if l.strip()}
    symbols = sp.load_symbols(a.symbols)
    owners = Owners(x, units)
    resolve = Resolver(symbols, owners, compiled)

    found = {}
    if not a.no_relocs:
        found, stats = rl.recover(x, symbols, rl.load_overrides(a.relocs))
        if a.report:
            with open(a.report, "w") as f:
                f.write(rl.report(stats) + "\n")
                for site in sorted(found):
                    k, t = found[site]
                    f.write(f"{site:#010x} {k} {t:#010x}\n")
    # Keep sites whose target is inside a unit and whose 4 bytes sit in one range.
    sites = {}
    for site, (kind, t) in found.items():
        o = owners.find(site)
        if o is None or o[1][0] != "range" or owners.find(t) is None:
            continue
        r = o[0].ranges[o[1][1]]
        if site + 4 <= r.end:
            sites[site] = (kind, t)
    sites = Sites(sites)

    # Labels each asm unit defines: symbols.txt names in it, and relocation targets.
    labels = {"entry": {}}
    # Every recovered target, including those of sites inside compiled units:
    # their references are cl's relocations now, by the same lbl_ names.
    targets = {t for _, t in found.values()}
    missing = []
    for va in sorted(set(symbols) | targets):
        o = owners.find(va)
        if o is None:
            continue
        u, key, off = o
        if u.name in compiled:
            if va in targets and va not in symbols and resolve(va)[1] == 0:
                missing.append(va)
            continue
        labels.setdefault(id(u), []).append((va, key, off))
    e = owners.find(x.entry())
    labels["entry"][id(e[0])] = (e[1], e[2])
    labels["header"] = {}
    for field, name in HEADER_SYMBOLS.items():
        va = x.kernel_thunk() if field == "kernel_thunk" else x.h[field]
        o = owners.find(va)
        if o is None:
            continue
        if o[0].name in compiled:
            print(f"split: {name} ({va:#010x}) is inside compiled {o[0].name}; "
                  "the non-matching XBE can't find it")
            continue
        labels["header"].setdefault(id(o[0]), {})[name] = (o[1], o[2])

    os.makedirs(a.out, exist_ok=True)
    n = 0
    # Second names at an address: asm units define them; inside a compiled
    # unit, cc.py points C references to them at the first name instead.
    aliases = sp.load_aliases(a.symbols)
    ctx = (symbols, sites, owners, x.entry(), labels, resolve, aliases)
    for u in units:
        if u.name not in compiled:
            write_if_changed(unit_object(x, u, ctx), os.path.join(a.out, u.obj_name))
            n += 1
    for va in missing[:20]:
        print(f"split: asm refers to {va:#010x} inside a compiled unit, which has no "
              f"symbols.txt name; the C must define lbl_{va:08X}")
    if a.stamp:
        with open(a.stamp, "w") as f:
            f.write(f"{n} asm units, {len(sites.map)} relocations\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
