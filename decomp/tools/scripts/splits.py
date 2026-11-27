"""Splits and symbols configuration for the XBE build.

splits.txt uses decomp-toolkit's layout, so the PDB mapper and later tools
can share it:

    # comment
    src/game/player.c:
        .text       start:0x0001A000 end:0x0001B230
        .data       start:0x00117000 end:0x00117100
        .bss        start:0x00140000 end:0x00140400

Each unit lists the address ranges it owns, half open, as absolute VAs. Any
bytes of a linked section that no unit owns become generated asm units, so an
empty splits.txt means "every section is one asm unit". `.bss` ranges lie in
.data's zero fill (past its raw data); they are split the same way. A unit whose source
file exists is compiled; otherwise it is emitted from the original bytes.

symbols.txt is read leniently: any line of the form `name = [section:]0xADDR`
(decomp-toolkit's format, with an optional `// comment`) defines a symbol at
that address. The build exports each one from the unit that holds it, so C
units can link against code still in asm. The file is optional.
"""

import os
import re

from xbe import SF_INSERTED, SF_EXECUTABLE, SF_WRITABLE

UNIT_RE = re.compile(r"^(\S.*):\s*$")
RANGE_RE = re.compile(r"^\s+(\S+)\s+start:(0x[0-9A-Fa-f]+)\s+end:(0x[0-9A-Fa-f]+)")
SYMBOL_RE = re.compile(r"^\s*([^\s=]+)\s*=\s*(?:[^\s:;]+:)?(0x[0-9A-Fa-f]+)")
COMMENT_RE = re.compile(r"\s*(#|//).*$")

# .bss in splits.txt is the zero fill of .data: the XDK linker merged
# uninitialised data into .data. Objects carry it in a section named
# BSS_OBJ_SECTION, which the linker groups after every .data contribution in
# command-line order (compiled objects' .bss is renamed to it by cc.py).
BSS = ".bss"
BSS_HOST = ".data"
BSS_OBJ_SECTION = ".data$zz"

# Grouped sections (config/xbox/groups.txt): the linker sorts `name$suffix`
# contributions after the plain ones, so the original link put /GX code's
# exception funclets (.text$x) after all of .text and its tables (.xdata$x,
# merged into .rdata) after all of .rdata. From its start to the end of its
# section, a group is a pseudo-section that units split like any other.
GROUPS_TXT = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__)))), "config", "xbox", "groups.txt")


def load_groups(path=GROUPS_TXT):
    """{group name: (host section, start VA)}."""
    out = {}
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            for line in f:
                p = line.split("#")[0].split()
                if len(p) == 2:
                    out[p[0]] = (p[0].split("$")[0], int(p[1], 16))
    return out


def host(name):
    """The XBE section a (pseudo-)section's bytes are in."""
    if name == BSS:
        return BSS_HOST
    g = load_groups().get(name)
    return g[0] if g else name


class Range:
    def __init__(self, section, start, end):
        self.section, self.start, self.end = section, start, end

    def __repr__(self):
        return f"{self.section}:{self.start:#x}-{self.end:#x}"


class Unit:
    def __init__(self, name, source=None):
        self.name = name        # path as written in splits.txt, or a generated name
        self.source = source    # path of the C/C++ file to compile, or None for asm
        self.ranges = []
        self.tails = {}         # section -> zero-fill bytes after its last range

    @property
    def obj_name(self):
        base = re.sub(r"[^A-Za-z0-9_.-]", "_", self.name)
        return base if base.endswith(".obj") else base + ".obj"

    def __repr__(self):
        return f"Unit({self.name!r}, {self.ranges})"


def load_splits(path):
    units = []
    cur = None
    if not path or not os.path.exists(path):
        return units
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            line = COMMENT_RE.sub("", line.rstrip("\n"))
            if not line.strip():
                continue
            m = UNIT_RE.match(line)
            if m:
                if m.group(1) == "Sections":
                    cur = None  # decomp-toolkit section block: derived from the XBE here
                    continue
                cur = Unit(m.group(1))
                units.append(cur)
                continue
            m = RANGE_RE.match(line)
            if m and cur is not None:
                cur.ranges.append(Range(m.group(1), int(m.group(2), 16), int(m.group(3), 16)))
            elif cur is not None:
                raise ValueError(f"{path}:{n}: can't parse {line.strip()!r}")
    return units


def load_symbols(path):
    """Return {address: name}, first name wins for an address."""
    syms = {}
    if not path or not os.path.exists(path):
        return syms
    seen = set()
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = SYMBOL_RE.match(line)
            if not m:
                continue
            name, addr = m.group(1), int(m.group(2), 16)
            if addr in syms or name in seen:
                continue
            syms[addr] = name
            seen.add(name)
    return syms


def load_aliases(path):
    """Return {address: [names]}: the names after the first at an address.
    The asm unit holding the address defines them too, so C can call an
    ICF-folded function by any of its names."""
    first, out, seen = {}, {}, set()
    if not path or not os.path.exists(path):
        return out
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = SYMBOL_RE.match(line)
            if not m or m.group(1) in seen:
                continue
            name, addr = m.group(1), int(m.group(2), 16)
            seen.add(name)
            if addr in first:
                out.setdefault(addr, []).append(name)
            else:
                first[addr] = name
    return out


def linked_sections(x):
    """XBE sections that come from the linker, in image order."""
    return [s for s in x.sections if not s.flags & SF_INSERTED]


def section_flags(s):
    return bool(s.flags & SF_EXECUTABLE), bool(s.flags & SF_WRITABLE)


def object_flags(x, name):
    """(executable, writable) for a section's contributions in an object.

    The XBE flags every section from .rdata on executable too, but cl emits
    .rdata, .data and .bss as data, and the linker puts each class (code,
    data) in output sections of its own, all code first. So .rdata and every
    section after it are emitted as data: that keeps compiled data in the
    same output sections as the asm, and the image order unchanged."""
    names = [s.name for s in linked_sections(x)]
    first = names.index(".rdata") if ".rdata" in names else len(names)
    name = host(name)
    s = x.section(name)
    exe, wr = section_flags(s)
    return exe and names.index(name) < first, wr


class Region:
    """Address range that units divide between them: a linked section's raw
    data, or the .bss pseudo-section (the zero fill of .data)."""

    def __init__(self, name, start, end, tail=0):
        self.name, self.start, self.end, self.tail = name, start, end, tail


def regions(x):
    """Regions in image order. .data's zero fill (virtual size past its raw
    data) is the .bss region, which units split like any other; every other
    section's zero fill is a tail that goes with the unit ending it."""
    out = []
    groups = {h: (g, a) for g, (h, a) in load_groups().items()}
    for s in linked_sections(x):
        end = s.vaddr + s.raw_size
        if s.name in groups:
            g, a = groups[s.name]
            if not s.vaddr < a < end:
                raise ValueError(f"groups.txt: {g} at {a:#x} is outside {s.name}")
            out.append(Region(s.name, s.vaddr, a))
            out.append(Region(g, a, end, max(0, s.vsize - s.raw_size)))
        elif s.name == BSS_HOST:
            out.append(Region(s.name, s.vaddr, end))
            if s.vsize > s.raw_size:
                out.append(Region(BSS, end, s.vaddr + s.vsize))
        else:
            out.append(Region(s.name, s.vaddr, end, max(0, s.vsize - s.raw_size)))
    return out


def plan(x, units, src_root="."):
    """Check the units against the XBE, fill gaps with asm units, attach the
    zero-fill tails, and return the units in link order."""
    regs = {g.name: g for g in regions(x)}
    order = {name: i for i, name in enumerate(regs)}
    owned = {name: [] for name in regs}
    for u in units:
        src = os.path.join(src_root, u.name)
        u.source = u.name if os.path.exists(src) and u.name.endswith((".c", ".cpp")) else None
        for r in u.ranges:
            g = regs.get(r.section)
            if g is None:
                raise ValueError(f"{u.name}: no linked section {r.section}")
            if not g.start <= r.start < r.end <= g.end:
                raise ValueError(f"{u.name}: {r} outside {g.name}'s "
                                 + ("zero fill" if g.name == BSS else "raw data"))
            owned[r.section].append((r.start, r.end, u))

    out = list(units)
    for name, g in regs.items():
        spans = sorted(owned[name], key=lambda t: t[0])
        pos = g.start
        filled = []
        for start, end, u in spans:
            if start < pos:
                raise ValueError(f"{u.name}: {name} range at {start:#x} overlaps the unit before it")
            if start > pos:
                filled.append((pos, start, None))
            filled.append((start, end, u))
            pos = end
        if pos < g.end:
            filled.append((pos, g.end, None))
        for start, end, u in filled:
            if u is None:
                a = Unit(f"asm/{name.strip('.$&')}_{start:08X}")
                a.ranges.append(Range(name, start, end))
                out.append(a)
        if g.tail:
            # The zero fill goes with whichever unit ends the section.
            ender = next(u for u in out for r in u.ranges if r.section == name and r.end == g.end)
            ender.tails[name] = g.tail

    return link_order(out, order)


def link_order(units, order):
    """Order objects so that every section's contributions come out in
    address order, as the linker lays them out in command-line order.

    Each section gives a chain of constraints (one unit before the next);
    a topological sort satisfies all of them, preferring the unit whose
    first range comes earliest in the image. A cycle means two units own
    ranges in opposite orders in two sections, which no link can produce.
    """
    import heapq

    def key(u):
        r = min(u.ranges, key=lambda r: (order[r.section], r.start))
        return (order[r.section], r.start)

    idx = {id(u): i for i, u in enumerate(units)}
    succ = [set() for _ in units]
    indeg = [0] * len(units)
    for name in order:
        chain = sorted(((r.start, u) for u in units for r in u.ranges if r.section == name),
                       key=lambda t: t[0])
        for (_, a), (_, b) in zip(chain, chain[1:]):
            ia, ib = idx[id(a)], idx[id(b)]
            if ia != ib and ib not in succ[ia]:
                succ[ia].add(ib)
                indeg[ib] += 1
    heap = [(key(u), i) for i, u in enumerate(units) if indeg[i] == 0]
    heapq.heapify(heap)
    out = []
    while heap:
        _, i = heapq.heappop(heap)
        out.append(units[i])
        for j in succ[i]:
            indeg[j] -= 1
            if indeg[j] == 0:
                heapq.heappush(heap, (key(units[j]), j))
    if len(out) != len(units):
        stuck = [u.name for i, u in enumerate(units) if indeg[i] > 0]
        raise ValueError("units own ranges in conflicting orders across sections: "
                         + ", ".join(stuck[:5]))
    return out
