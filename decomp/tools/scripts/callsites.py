"""Call targets from game code that config/xbox/symbols.txt doesn't name.

    python tools/scripts/callsites.py [--areas game,fakeps2] [--top 40]

Reads build/xbox/relocs.txt (written by the build's split step) and
config/xbox/symbols.txt. A site belongs to the mapped function whose range
covers it, or to the last function before it. Every REL32 site whose
function is in one of --areas and whose target is not a symbols.txt
address is counted, grouped by target, with the name of the function
the target falls in (if any). C that calls such a target can't link, so
these are the names matching needs.
"""

import argparse
import bisect
import collections
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SYM_RE = re.compile(r"^\s*([^\s=]+)\s*=\s*(?:[^\s:;]+:)?0x([0-9A-Fa-f]+);")
SIZE_RE = re.compile(r"\bsize:0x([0-9A-Fa-f]+)")
AREA_RE = re.compile(r"\barea:(\w+)")


def load(path):
    names, funcs = {}, []
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = SYM_RE.match(line)
            if not m:
                continue
            va = int(m.group(2), 16)
            names.setdefault(va, m.group(1))
            if "type:function" in line:
                size = SIZE_RE.search(line)
                area = AREA_RE.search(line)
                funcs.append((va, int(size.group(1), 16) if size else 0,
                              area.group(1) if area else "unknown", m.group(1)))
    funcs.sort()
    return names, funcs


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--relocs", default=os.path.join(ROOT, "build", "xbox", "relocs.txt"))
    ap.add_argument("--symbols", default=os.path.join(ROOT, "config", "xbox", "symbols.txt"))
    ap.add_argument("--areas", default="game,fakeps2")
    ap.add_argument("--top", type=int, default=40)
    a = ap.parse_args()
    want = set(a.areas.split(","))

    names, funcs = load(a.symbols)
    starts = [f[0] for f in funcs]

    def owner(va):
        i = bisect.bisect_right(starts, va) - 1
        return funcs[i] if i >= 0 else None

    total = unnamed = 0
    by_target = collections.Counter()
    with open(a.relocs, encoding="utf-8") as f:
        for line in f:
            p = line.split()
            if len(p) != 3 or p[1] != "rel32":
                continue
            site, target = int(p[0], 16), int(p[2], 16)
            fn = owner(site)
            if fn is None or fn[2] not in want:
                continue
            if fn[0] <= target < fn[0] + max(fn[1], 1):
                continue  # a branch inside its own function
            total += 1
            if target not in names:
                unnamed += 1
                by_target[target] += 1

    print(f"{total} rel32 sites from {a.areas} leave their function; "
          f"{unnamed} go to {len(by_target)} unnamed targets")
    for target, n in by_target.most_common(a.top):
        fn = owner(target)
        where = f"{fn[3]}+{target - fn[0]:#x} ({fn[2]})" if fn else "-"
        print(f"  {target:#010x} {n:5d}  in {where}")


if __name__ == "__main__":
    main()
