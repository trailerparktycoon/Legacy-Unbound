#!/usr/bin/env python3
"""Point src/data units at the names other data units define.

dataunit.py writes one object's units at a time, so a pointer into a table
another unit (or a later run of the same object) defines is written as
asm's `lbl_XXXXXXXX`. Once all units exist, this replaces each such name
with the symbols.txt name at that address, and drops an extern for a name
the file defines itself.

    python tools/scripts/datalink.py
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
import splits as sp  # noqa: E402
import unitcfg  # noqa: E402


def main():
    os.chdir(ROOT)
    symbols = sp.load_symbols("config/xbox/symbols.txt")
    changed = 0
    for d, _, files in os.walk("src/data"):
        for f in files:
            p = os.path.join(d, f)
            text = open(p, encoding="utf-8").read()

            def name(m):
                n = symbols.get(int(m.group(1), 16))
                # Only a name C can spell (not a C++ decoration).
                ok = n and not n.startswith("_lbl_") and re.match(r"_[A-Za-z_]\w*$", n)
                return n[1:] if ok else m.group(0)
            new = re.sub(r"\blbl_([0-9A-F]{8})\b", name, text)
            # Pointer and struct definitions too (`char *pYes[1] = ...`).
            defined = {m.group(1) for m in map(unitcfg.DEF_RE.match, new.split("\n")) if m}
            lines, seen = [], set()
            for line in new.split("\n"):
                m = re.match(r"extern char (\w+)\[\];$", line)
                if m and (m.group(1) in defined or m.group(1) in seen):
                    continue
                if m:
                    seen.add(m.group(1))
                lines.append(line)
            new = "\n".join(lines)
            if new != text:
                open(p, "w", encoding="utf-8", newline="\n").write(new)
                changed += 1
    print(f"datalink: {changed} files changed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
