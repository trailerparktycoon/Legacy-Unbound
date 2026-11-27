"""Remove drafted data units (src/bss, src/data, src/common) and their config.

bssunit.py and dataunit.py write a unit's file, its splits.txt range, a
block in symbols_manual.txt headed `// <unit>: ...` and the same symbols in
symbols.txt. With --replace they read what the lanes changed in the old
units (read_defs) and call remove() first, so a unit can be redrafted after
a lane names something inside it, without losing their types.

    python tools/scripts/unitcfg.py --remove src/data/code/game/sounds.c [...]
"""

import argparse
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CFG = os.path.join(ROOT, "config", "xbox")


def units_of(base):
    """`base` and its numbered runs (`<stem>.2.c`, ...) that splits.txt lists."""
    with open(os.path.join(CFG, "splits.txt"), encoding="utf-8") as f:
        text = f.read()
    stem = re.escape(base[:-2])
    return sorted(set(re.findall(r"^(" + stem + r"(?:\.\d+)?\.c):$", text, re.M)))


DEF_RE = re.compile(r"^(?!extern\b)[A-Za-z_][^;=(]*?\b(\w+)\s*(?:\[[^\]]*\]\s*)*=")


def read_defs(units):
    """What a lane wrote into drafted units, to keep across a redraft: the
    definition of each variable ({name: text}, a retyped one included) and
    every other line that isn't the drafted header comment or an
    `extern char x[];` (includes, struct types, comments), in order."""
    defs, keep = {}, []
    for u in units:
        path = os.path.join(ROOT, u)
        if not os.path.exists(path):
            continue
        lines = open(path, encoding="utf-8").read().split("\n")
        i = 0
        if lines and lines[0].startswith("/*"):  # the drafted header comment
            while i < len(lines) and "*/" not in lines[i]:
                i += 1
            i += 1
        while i < len(lines):
            line = lines[i]
            m = DEF_RE.match(line)
            if m:
                j = i
                while not lines[j].rstrip().split("/*")[0].rstrip().endswith(";") and j + 1 < len(lines):
                    j += 1
                defs[m.group(1)] = "\n".join(lines[i:j + 1])
                i = j + 1
                continue
            if not re.match(r"extern char \w+\[\];$", line) and (line.strip() or keep):
                keep.append(line)
            i += 1
    # Each block (lines between blank lines) once: every run of a module
    # carried the same includes and types.
    blocks, cur = [], []
    for line in keep + [""]:
        if line.strip():
            cur.append(line)
        elif cur:
            if cur not in blocks:
                blocks.append(cur)
            cur = []
    return [l for b in blocks for l in b + [""]][:-1], defs


def remove(units):
    """Drop each unit's file and splits.txt entry. Its symbols stay: they name
    addresses, which asm (or C elsewhere) may use whether or not the redraft
    puts a variable there again. Returns the units removed."""
    sp = open(os.path.join(CFG, "splits.txt"), encoding="utf-8").read()
    for u in units:
        sp = re.sub(r"\n" + re.escape(u) + r":\n(\t[^\n]*\n)+", "\n", sp)
        path = os.path.join(ROOT, u)
        if os.path.exists(path):
            os.remove(path)
    with open(os.path.join(CFG, "splits.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(re.sub(r"\n{3,}", "\n\n", sp))
    return list(units)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--remove", nargs="+", required=True, help="unit paths (with their numbered runs)")
    a = ap.parse_args()
    os.chdir(ROOT)
    units = sorted({u for b in a.remove for u in units_of(b)})
    if not units:
        sys.exit("unitcfg: no such units in splits.txt")
    remove(units)
    print(f"unitcfg: removed {', '.join(units)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
