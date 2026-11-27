#!/usr/bin/env python3
"""Checks that keep the drafted data units right for the port's 64-bit builds.

    python tools/scripts/ptrcheck.py

1. Pointer globals: a variable a data unit (src/bss, src/data, src/common)
   defines as an integer while the game's C declares it a pointer. On the
   Xbox both are 4 bytes; on aarch64 the code reads and writes 8 (the
   port's switch_stubs.py stops on these, for src/bss and src/data).
2. Lone labels: a `lbl_XXXXXXXX` the game's C declares extern whose address
   has a symbols.txt name, or lies inside a variable a data unit defines.
   On the Xbox the link resolves it; on the Switch it becomes a separate,
   zeroed copy (the port's aliased data stubs). Use the variable's name.

Exits 1 and lists each problem when there are any.
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
import splits as sp  # noqa: E402

DATA_TREES = ("src/bss", "src/data", "src/common")
INT_DEF = re.compile(r"(?m)^(?:static\s+)?(?:__declspec\(\w+\(\d+\)\)\s+)?"
                     r"((?:unsigned\s+|signed\s+)?(?:int|long|short|char))\s+(\w+)\s*"
                     r"((?:\[[^\]]*\]\s*)*)(?:=|;)")
EXTERN = re.compile(r"(?m)^\s*extern\s+([^;(]*?(?:\([^;]*?\))?[^;]*);")
LBL = re.compile(r"\blbl_([0-9A-F]{8})\b")


def files(trees, exts=(".c", ".cpp", ".h")):
    for t in trees:
        for d, _, fs in os.walk(os.path.join(ROOT, t)):
            for f in sorted(fs):
                if f.endswith(exts):
                    p = os.path.join(d, f)
                    yield os.path.relpath(p, ROOT).replace(os.sep, "/"), \
                        open(p, encoding="utf-8", errors="replace").read()


def game_c():
    for rel, text in files(("src", "include")):
        if not rel.startswith(DATA_TREES):
            yield rel, text


def split_declarators(d):
    out, depth, cur = [], 0, ""
    for ch in d:
        if ch in "([":
            depth += 1
        elif ch in ")]":
            depth -= 1
        if ch == "," and depth == 0:
            out.append(cur)
            cur = ""
        else:
            cur += ch
    return out + [cur]


BYTES_DEF = r"(?m)^((?:static\s+)?(?:__declspec\(\w+\(\d+\)\)\s+)?)unsigned char {}\[(0x[0-9A-Fa-f]+|\d+)\] = \{{0\}};$"
SCALARS = {"char", "short", "int", "long", "float", "double", "void", "unsigned", "signed"}


def c_names(name):
    """True when C outside the data trees names it."""
    pat = re.compile(r"\b" + re.escape(name) + r"\b")
    alias = re.compile(r"(?m)^\s*#\s*define\s+" + re.escape(name) + r"\b.*$")  # a macro for an element
    texts = [text for _, text in game_c()]
    if any(alias.search(t) for t in texts):
        return False  # C reads it through the macro, not the symbol
    return any(pat.search(t) for t in texts)


def apply_fixes(fixes, symbols):
    """--fix: a bytes variable C declares as pointers becomes those pointers (4 bytes each on
    the Xbox, so the layout holds), and any bytes after them a lbl_<VA> placeholder.
    Returns the fixes it could not make."""
    addr = {n: va for va, n in symbols.items()}
    for line in open("config/xbox/symbols.txt", encoding="utf-8"):
        m = sp.SYMBOL_RE.match(line)
        if m:
            addr.setdefault(m.group(1), int(m.group(2), 16))
    left, absorbed = [], []
    for unit, name, base, decl in fixes:
        path = os.path.join(ROOT, unit)
        text = open(path, encoding="utf-8").read()
        m = re.search(BYTES_DEF.format(re.escape(name)), text)
        dm = re.fullmatch(r"(\*+)\s*" + re.escape(name) + r"\s*((?:\[[^\]]*\]\s*)*)", decl)
        va = addr.get("_" + name)
        if not m or not dm or va is None:
            left.append((unit, name, base, decl))
            continue
        size = int(m.group(2), 0)
        dims = re.findall(r"\[([^\]]*)\]", dm.group(2))
        known = 1
        for d in dims:
            if d.strip():
                known *= int(d, 0)
        if any(not d.strip() for d in dims[1:]) or (dims and not dims[0].strip() and size % (4 * known)):
            left.append((unit, name, base, decl))
            continue
        if dims and not dims[0].strip():
            dims[0] = str(size // (4 * known))
            known = size // 4
        end = m.end()
        while 4 * known > size:
            # The pointers run on into placeholders after it (the second element was a reference
            # of its own): take them in, unless C names one.
            nxt = re.compile(r"\n" + re.escape(m.group(1)) + r"unsigned char (lbl_[0-9A-F]{8})\[(0x[0-9A-Fa-f]+|\d+)\] = \{0\};").match(text, end)
            if not nxt or c_names(nxt.group(1)):
                break
            size += int(nxt.group(2), 0)
            end = nxt.end()
            absorbed.append(nxt.group(1))
        if 4 * known > size:
            left.append((unit, name, base, decl))
            continue
        words = base.split()
        typ = base if words[0] in ("struct", "union") or words[-1] in SCALARS else "void"
        decl_s = f"{typ} {dm.group(1)}{name}" + "".join(f"[{d.strip()}]" for d in dims)
        # cl puts a pointer array of 8 bytes or more on 8 unless told 4, which the layout needs.
        pre = m.group(1).replace("align(1)", "align(4)")
        new = f"{pre}{decl_s} = {{0}};" if dims else f"{pre}{decl_s} = 0;"
        new += " /* C's type (as src/ declares it) */"
        if 4 * known < size:
            rest = va + 4 * known
            new += f"\n{m.group(1)}unsigned char lbl_{rest:08X}[0x{size - 4 * known:X}] = {{0}};"
        text = text[:m.start()] + new + text[end:]
        if words[0] in ("struct", "union") and not re.search(rf"(?m)^{re.escape(base)}\s*[;{{]", text):
            # A forward declaration ahead of the first definition, after the leading comments.
            first = re.search(r"(?m)^(?:#|__declspec|static|unsigned|int|char|float|struct|void|[A-Za-z_]\w* \*)", text)
            text = text[:first.start()] + f"{base};\n" + text[first.start():]
        with open(path, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(text)
    # objfix names a reference by the symbol at its address: the absorbed placeholders' symbols go.
    for f in ("config/xbox/symbols_manual.txt", "config/xbox/symbols.txt"):
        lines = open(f, encoding="utf-8").readlines()
        keep = [ln for ln in lines if not any(ln.startswith(f"_{n} ") for n in absorbed)]
        if len(keep) != len(lines):
            with open(f, "w", encoding="utf-8", newline="\n") as fh:
                fh.writelines(keep)
    return left


def main():
    os.chdir(ROOT)
    fix = "--fix" in sys.argv[1:]
    problems, fixes = [], []
    defs = {}
    for rel, text in files(DATA_TREES, (".c", ".cpp")):
        for m in INT_DEF.finditer(text):
            defs[m.group(2)] = (rel, m.group(1))
    game = list(game_c())
    for rel, text in game:
        for m in EXTERN.finditer(text):
            d = re.sub(r"/\*.*?\*/", "", m.group(1))
            d = re.sub(r'^"C"\s*', "", d.strip())
            base = re.match(r"((?:const\s+|volatile\s+|unsigned\s+|signed\s+|struct\s+|union\s+)*\w+)", d)
            if not base:
                continue
            for one in split_declarators(d[base.end():]):
                mm = re.search(r"(\**)\s*\(?\s*\**\s*(\w+)", one)
                if mm and mm.group(2) in defs and "*" in one:
                    unit, typ = defs[mm.group(2)]
                    fixes.append((unit, mm.group(2), base.group(1), one.strip()))
                    problems.append(f"{unit}: {typ} {mm.group(2)}, but {rel} declares it "
                                    f"{base.group(1)} {one.strip()}")
                    defs.pop(mm.group(2))
    # Lone labels.
    symbols = {}
    for line in open("config/xbox/symbols.txt", encoding="utf-8"):
        m = sp.SYMBOL_RE.match(line)
        if m:
            symbols.setdefault(int(m.group(2), 16), m.group(1))
    sized = []
    for line in open("config/xbox/symbols.txt", encoding="utf-8"):
        m = sp.SYMBOL_RE.match(line)
        s = re.search(r"size:0x([0-9A-F]+)", line)
        if m and s and ".data:" in line:
            sized.append((int(m.group(2), 16), int(s.group(1), 16), m.group(1)))
    sized.sort()
    import bisect
    starts = [s[0] for s in sized]
    data_defined = set()
    for rel, text in files(DATA_TREES, (".c", ".cpp")):
        data_defined |= {m.group(1) for m in re.finditer(r"(?m)^[^\n;/]*?\b(\w+)\s*(?:\[[^\]]*\]\s*)*=", text)}
    seen = set()
    for rel, text in game:
        for m in EXTERN.finditer(text):
            for v in LBL.findall(m.group(1)):
                va = int(v, 16)
                if (rel, va) in seen:
                    continue
                seen.add((rel, va))
                name = symbols.get(va)
                if name and name != f"_lbl_{v}" and re.match(r"_[A-Za-z_]\w*$", name):
                    problems.append(f"{rel}: lbl_{v} is {name[1:]}; use the name")
                    continue
                i = bisect.bisect_right(starts, va) - 1
                if i >= 0:
                    s0, size, n = sized[i]
                    if s0 < va < s0 + size and n[1:] in data_defined:
                        problems.append(f"{rel}: lbl_{v} is {n[1:]}+{va - s0:#x}; read the field "
                                        "through the variable")
    if fix:
        left = apply_fixes(fixes, symbols)
        print(f"ptrcheck: retyped {len(fixes) - len(left)}; run it again without --fix")
        for f in left:
            print(f"ptrcheck: not retyped: {f[0]}: {f[3]} ({f[2]})")
        return 0
    for p in problems:
        print("ptrcheck: " + p)
    print(f"ptrcheck: {len(problems)} problem(s)")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
