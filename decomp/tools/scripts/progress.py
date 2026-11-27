"""Matching progress of default.xbe by area, counted in bytes.

    python tools/scripts/progress.py [--xbe X] [--dia DIR] [--json OUT]

Every code byte gets an area (tools/scripts/areas.py): a mapped function's
bytes and the padding after it take the function's `area:` from
config/xbox/symbols.txt; a library section is its library throughout;
unmapped code before the first mapped function of a section takes that
function's area.

Every data byte gets an area too, from shell3D.pdb's section contributions
(DIA2Dump c.txt, from this checkout's analysis/pdb/dia or the main
checkout's, or --dia): each contribution takes its module's area, and the
bytes up to the next contribution are its own. The PDB comes from a
slightly different link, so a contribution is placed at its PDB offset plus
the delta of the symbols.txt names in it that the PDB also records (the
most common one), else that of the nearest such contribution in its run of
one module's contributions, else that of the contribution before it; one
placed past the next one shrinks to nothing, as do the ones retail dropped.
The kernel's contributions are the import thunk table the XBE header points
to (with its terminator, padded to 8 bytes). A group (config/xbox/groups.txt,
`.rdata$x`) starts where the first game object contributes to the section
again. Communal variables
(`* Linker *` with a name) are the game's up to the last one a game name
in symbols.txt places, since the linker allocates them in link order and
the game's objects come first; the rest go by name (areas.common_area).
The kernel import thunks, the linker's own contributions and the library
sections (.XID, .XPP&Dat, DOLBY) are not the game's. Without the dumps,
data is counted per section only.

A byte counts as matched when it lies in a unit that the matching build
compiles from C (a source file exists and the unit is not in
nonmatching.txt): the build's SHA-1 check proves those bytes identical.
Library areas are listed for completeness but are not matching targets.
"""

import argparse
import bisect
import collections
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import areas  # noqa: E402
import splits as sp  # noqa: E402
from xbe import Xbe  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CONFIG = os.path.join(ROOT, "config", "xbox")
SYM_RE = re.compile(r"^\s*(\S+)\s*=\s*(?:([^:\s]+):)?0x([0-9A-Fa-f]+);")
SIZE_RE = re.compile(r"\bsize:0x([0-9A-Fa-f]+)")
# XBE section flags mark .rdata and .data executable too, so go by name.
CODE_SECTIONS = (".text",) + tuple(areas.SECTION_AREAS)
AREA_RE = re.compile(r"\barea:(\w+)")


def find_xbe(arg):
    sys.path.insert(0, ROOT)
    import configure  # the build's lookup: this checkout, then the main one
    return configure.find_orig(arg)


def load_functions(path):
    """[(va, size, area)] for function lines of symbols.txt, sorted."""
    out = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            if "type:function" not in line:
                continue
            m = SYM_RE.match(line)
            if m:
                size = SIZE_RE.search(line)
                area = AREA_RE.search(line)
                out.append((int(m.group(3), 16), int(size.group(1), 16) if size else 0,
                            area.group(1) if area else "unknown"))
    out.sort()
    return out


def read_list(path):
    if not os.path.exists(path):
        return set()
    with open(path, encoding="utf-8") as f:
        return {ln.strip() for ln in f if ln.strip() and not ln.lstrip().startswith("#")}


def find_dia(arg):
    if arg:
        if not os.path.exists(os.path.join(arg, "c.txt")):
            sys.exit(f"progress: no DIA2Dump output (c.txt) in {arg}")
        return arg
    sys.path.insert(0, ROOT)
    import configure
    for base in (ROOT, configure.main_checkout()):
        p = os.path.join(base, "analysis", "pdb", "dia")
        if os.path.exists(os.path.join(p, "c.txt")):
            return p
    return None


def pdb_sections(dia):
    """{PDB section number: name}, from the section headers in dbg.txt."""
    out, stream = {}, None
    with open(os.path.join(dia, "dbg.txt"), encoding="latin1") as fh:
        for ln in fh:
            m = re.match(r"Stream: (\w+)\(", ln)
            if m:
                stream = m.group(1)
            elif stream == "SECTIONHEADERS" and " - " in ln:
                raw = bytes(int(b, 16) for b in ln.split("|")[0].replace("-", " ").split())
                if len(raw) == 40:
                    out[len(out) + 1] = raw[:8].rstrip(b"\0").decode("latin1")
    return out


def pdb_names(dia):
    """{symbols.txt-style name: {(PDB section, offset)}} for the PDB's data:
    publics (decorated; `__real@x` as `__real_x`), globals and statics."""
    out = collections.defaultdict(set)
    pats = (("p.txt", r"PublicSymbol: \[[0-9A-F]+\]\[([0-9A-F]+):([0-9A-F]+)\] ([^(\s]+)", ""),
            ("g.txt", r"Data: \[[0-9A-F]+\]\[([0-9A-F]+):([0-9A-F]+)\] (\S+)$", "_"),
            ("s.txt", r"Data\s*:\s+\w+, \[[0-9A-F]+\]\[([0-9A-F]+):([0-9A-F]+)\], [^,]+, "
                      r"Type: .*, (\S+)$", "_"))
    for name, pat, prefix in pats:
        rx = re.compile(pat)
        with open(os.path.join(dia, name), encoding="latin1") as fh:
            for ln in fh:
                m = rx.match(ln.strip())
                if m:
                    out[prefix + m.group(3).replace("__real@", "__real_")].add(
                        (int(m.group(1), 16), int(m.group(2), 16)))
    return out


def data_spans(x, dia, sections):
    """{XBE section: [(lo, hi, area)]} covering each data section with its
    zero fill, from the PDB's section contributions (see the docstring)."""
    secname = pdb_sections(dia)
    files = areas.read_files(os.path.join(dia, "f.txt"))
    con = collections.defaultdict(list)
    with open(os.path.join(dia, "c.txt"), encoding="latin1") as fh:
        for ln in fh:
            p = ln.split(None, 3)
            if len(p) == 4 and re.match(r"[0-9A-F]{4}:[0-9A-F]{8}$", p[1]):
                con[int(p[1][:4], 16)].append((int(p[1][5:], 16), int(p[2], 16), p[3].strip()))
    # A module's area as for its code: the section most of its code is in.
    code_secs = collections.defaultdict(collections.Counter)
    for n, cs in con.items():
        if secname.get(n) in CODE_SECTIONS:
            for _, size, mod in cs:
                code_secs[mod][secname[n]] += size

    def module_area(mod):
        c = code_secs.get(mod)
        return (areas.module_area(mod, files, c.most_common(1)[0][0] if c else None)
                or areas.module_area(mod, files, ".text"))

    names = pdb_names(dia)
    common_name = {}  # (PDB section, offset) -> global name, for communal variables
    with open(os.path.join(dia, "g.txt"), encoding="latin1") as fh:
        for ln in fh:
            m = re.match(r"Data: \[[0-9A-F]+\]\[([0-9A-F]+):([0-9A-F]+)\] (\S+)$", ln.strip())
            if m:
                common_name.setdefault((int(m.group(1), 16), int(m.group(2), 16)), m.group(3))
    # Anchors: symbols.txt data names the PDB records once, in the same section.
    anchors = collections.defaultdict(list)
    with open(os.path.join(CONFIG, "symbols.txt"), encoding="utf-8") as f:
        for line in f:
            m = SYM_RE.match(line)
            if not m or "type:function" in line or not m.group(2):
                continue
            hit = names.get(m.group(1))
            if hit and len(hit) == 1:
                (n, off), = hit
                if secname.get(n) == sp.host(m.group(2)):
                    area = AREA_RE.search(line)
                    anchors[n].append((off, int(m.group(3), 16), area.group(1) if area else None))
    thunk = x.kernel_thunk()
    ts = x.section_at(thunk)
    end = thunk
    while ts and end + 4 <= ts.vaddr + ts.raw_size and \
            struct.unpack_from("<I", ts.data, end - ts.vaddr)[0]:
        end += 4
    thunks = (thunk, (end + 4 + 7) & ~7)  # with its terminator, padded to 8 bytes
    groups = collections.defaultdict(list)
    for g, (h, va) in sp.load_groups().items():
        groups[h].append(va)

    out = {}
    for s in sections:
        lo, hi = s.vaddr, s.vaddr + max(s.vsize, s.raw_size)
        n = next((k for k, v in secname.items() if v == s.name), None)
        cs = sorted(con.get(n, []))
        if not cs:
            out[s.name] = [(lo, hi, "unknown")]
            continue
        an = sorted(anchors.get(n, []))
        aoffs = [a[0] for a in an]
        # A group starts at the last return of the section's first game object.
        mods_area = [("linker" if mod == "* Linker *" else module_area(mod)) for _, _, mod in cs]
        first_game = next((mod for (_, _, mod), ar in zip(cs, mods_area)
                           if ar in areas.GAME_AREAS), None)
        restarts = [i for i in range(1, len(cs)) if cs[i][2] == first_game
                    and mods_area[i - 1] not in areas.GAME_AREAS]
        group_at = dict(zip(restarts[-len(groups[s.name]):] if groups[s.name] else [],
                            sorted(groups[s.name])))
        own, anchor_area = [], []  # each contribution's anchored delta, and anchors' area
        for off, size, mod in cs:
            j, k = bisect.bisect_left(aoffs, off), bisect.bisect_left(aoffs, off + size)
            ds = collections.Counter(va - o for o, va, _ in an[j:k])
            own.append(ds.most_common(1)[0][0] if ds else None)
            anchor_area.append(collections.Counter(a for _, _, a in an[j:k] if a).most_common(1))
        # In a run of one module's contributions, an unanchored one takes the
        # delta of the nearest anchored one.
        near = list(own)
        i = 0
        while i < len(cs):
            k = i
            while k + 1 < len(cs) and cs[k + 1][2] == cs[i][2]:
                k += 1
            placed = [m for m in range(i, k + 1) if own[m] is not None]
            for m in range(i, k + 1):
                if own[m] is None and placed:
                    near[m] = own[min(placed, key=lambda p: abs(p - m))]
            i = k + 1
        # The kernel's contributions are the thunk table, which the XBE
        # header locates: the contribution after them starts at its end.
        pin = dict(group_at)
        kern = [i for i, (_, _, mod) in enumerate(cs) if mod.lower().endswith("xboxkrnl.exe")]
        if kern and lo <= thunks[0] < hi:
            pin[kern[0]] = thunks[0]
            if kern[-1] + 1 < len(cs):
                pin[kern[-1] + 1] = thunks[1]
        starts, fixed, area_of = [], [], list(mods_area)
        last = lo - cs[0][0]
        for i, (off, size, mod) in enumerate(cs):
            if i in pin:
                last = pin[i] - off
            elif near[i] is not None:
                last = near[i]
            starts.append(off + last)
            fixed.append(near[i] is not None or i in pin)
        # Communal variables: the game's up to the last one a game name places.
        named = [i for i, (off, _, mod) in enumerate(cs)
                 if mod == "* Linker *" and (n, off) in common_name]
        last_game = max((i for i in named if anchor_area[i] and anchor_area[i][0][0] == "game"),
                        default=-1)
        for i in named:
            if anchor_area[i]:
                area_of[i] = anchor_area[i][0][0]
            elif i < last_game:
                area_of[i] = "game"
            else:
                area_of[i] = areas.common_area(common_name[(n, cs[i][0])])
        # Starts in order: an unplaced contribution never passes the next one.
        for i in range(len(cs) - 2, -1, -1):
            if not fixed[i]:
                starts[i] = min(starts[i], starts[i + 1])
        starts[0] = lo
        for i in range(1, len(cs)):
            starts[i] = min(max(starts[i], starts[i - 1]), hi)
        spans = []
        for i in range(len(cs)):
            b0, b1 = starts[i], starts[i + 1] if i + 1 < len(cs) else hi
            if b1 <= b0:
                continue
            if spans and spans[-1][2] == area_of[i] and spans[-1][1] == b0:
                spans[-1] = (spans[-1][0], b1, area_of[i])
            else:
                spans.append((b0, b1, area_of[i]))
        out[s.name] = spans
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--xbe")
    ap.add_argument("--dia", help="DIA2Dump output of shell3D.pdb (default: analysis/pdb/dia)")
    ap.add_argument("--json", help="also write the figures as JSON")
    a = ap.parse_args()

    x = Xbe.load(find_xbe(a.xbe))
    units = sp.plan(x, sp.load_splits(os.path.join(CONFIG, "splits.txt")), ROOT)
    nonmatching = read_list(os.path.join(CONFIG, "nonmatching.txt"))
    matched = [(r.start, r.end) for u in units if u.source and u.name not in nonmatching
               for r in u.ranges]
    funcs = load_functions(os.path.join(CONFIG, "symbols.txt"))
    starts = [f[0] for f in funcs]

    code = collections.Counter()
    done = collections.Counter()
    data = collections.Counter()
    data_done = collections.Counter()

    def overlap(lo, hi):
        return sum(max(0, min(hi, e) - max(lo, s)) for s, e in matched)

    for s in sp.linked_sections(x):
        lo, hi = s.vaddr, s.vaddr + s.raw_size
        if s.name not in CODE_SECTIONS:
            # .bss units own .data's zero fill, so count it too.
            hi = s.vaddr + max(s.vsize, s.raw_size)
            data[s.name] += hi - lo
            data_done[s.name] += overlap(lo, hi)
            continue
        if s.name in areas.SECTION_AREAS:
            area = areas.SECTION_AREAS[s.name]
            code[area] += hi - lo
            done[area] += overlap(lo, hi)
            continue
        i = bisect.bisect_left(starts, lo)
        j = bisect.bisect_left(starts, hi)
        fs = funcs[i:j]
        if not fs:
            code["unknown"] += hi - lo
            done["unknown"] += overlap(lo, hi)
            continue
        # Each function owns the bytes up to the next one's start.
        bounds = [lo] + [f[0] for f in fs[1:]] + [hi]
        for k, f in enumerate(fs):
            b0, b1 = bounds[k], bounds[k + 1]
            code[f[2]] += b1 - b0
            done[f[2]] += overlap(b0, b1)

    order = [ar for ar in areas.AREAS + ("unknown",) if code[ar]]
    rows = ["| Area | Kind | Code bytes | Matched | % |", "| --- | --- | ---: | ---: | ---: |"]

    def row(label, kind, total, got):
        rows.append(f"| {label} | {kind} | {total} | {got} | {100 * got / total if total else 0:.2f}% |")

    for ar in order:
        row(ar, "library" if areas.is_library(ar) else "game", code[ar], done[ar])
    gt = sum(code[ar] for ar in areas.GAME_AREAS)
    gd = sum(done[ar] for ar in areas.GAME_AREAS)
    row("**game code total**", "", gt, gd)
    # Data: each section's bytes by area, from the PDB's contributions.
    dia = find_dia(a.dia)
    data_secs = [s for s in sp.linked_sections(x) if s.name not in CODE_SECTIONS]
    spans = data_spans(x, dia, data_secs) if dia else {}
    dgame = collections.Counter()
    dgame_done = collections.Counter()
    darea = collections.Counter()
    darea_done = collections.Counter()
    for name, sps in spans.items():
        for b0, b1, ar in sps:
            got = overlap(b0, b1)
            darea[ar] += b1 - b0
            darea_done[ar] += got
            if ar in areas.GAME_AREAS:
                dgame[name] += b1 - b0
                dgame_done[name] += got

    def pct(got, total):
        return f"{100 * got / total if total else 0:.2f}%"

    if spans:
        rows += ["", "| Data section | Bytes (with .bss) | Game bytes | Matched | % |",
                 "| --- | ---: | ---: | ---: | ---: |"]
        for name, total in data.items():
            rows.append(f"| `{name}` | {total} | {dgame[name]} | {dgame_done[name]} | "
                        f"{pct(dgame_done[name], dgame[name])} |")
        gdt, gdd = sum(dgame.values()), sum(dgame_done.values())
        rows.append(f"| **game data total** | {sum(data.values())} | {gdt} | {gdd} | {pct(gdd, gdt)} |")
        dorder = [ar for ar in areas.AREAS + ("linker", "unknown") if darea[ar]]
        rows += ["", "| Area | Kind | Data bytes | Matched | % |", "| --- | --- | ---: | ---: | ---: |"]
        for ar in dorder:
            rows.append(f"| {ar} | {'game' if ar in areas.GAME_AREAS else 'library'} | "
                        f"{darea[ar]} | {darea_done[ar]} | {pct(darea_done[ar], darea[ar])} |")
    else:
        rows += ["", "No PDB dumps (analysis/pdb/dia, or --dia): data is counted per whole section.",
                 "", "| Data section | Bytes (with .bss) | Matched | % |", "| --- | ---: | ---: | ---: |"]
        for name, total in data.items():
            rows.append(f"| `{name}` | {total} | {data_done[name]} | {pct(data_done[name], total)} |")
    print("\n".join(rows))
    if a.json:
        out = {"code": {ar: {"total": code[ar], "matched": done[ar],
                             "library": areas.is_library(ar)} for ar in order},
               "game_code": {"total": gt, "matched": gd},
               "data": {n: {"total": t, "matched": data_done[n]} for n, t in data.items()}}
        if spans:
            for n in data:
                out["data"][n].update(game=dgame[n], game_matched=dgame_done[n])
            out["data_areas"] = {ar: {"total": darea[ar], "matched": darea_done[ar],
                                      "library": ar not in areas.GAME_AREAS} for ar in dorder}
            out["game_data"] = {"total": gdt, "matched": gdd}
        with open(a.json, "w") as f:
            json.dump(out, f, indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main())
