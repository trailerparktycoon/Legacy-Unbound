"""Compile the non-matching units and sort their functions' differences by kind.

    python tools/scripts/nmscan.py [UNIT...] [--flags "..."] [-j N] [--json OUT]
    python tools/scripts/nmscan.py --sweep [UNIT...] [-j N] [--json OUT]

Each unit in config/xbox/nonmatching.txt (or the units named) is compiled as
fncmp.py does, and every function its .text range holds is compared with the
XBE and given one kind:

    match     byte for byte (the unit could leave nonmatching.txt)
    reg       the same instructions with other registers
    stack     the same instructions with other stack offsets
    regstack  both of those
    order     the same instructions in another order (scheduling), registers
              and stack offsets aside
    struct    other instructions; `lines` counts the differing ones

Branch targets and switch-table addresses are compared as labels, so a size
change earlier in a function doesn't count against what follows it. The
table lists the units and functions per kind; --json keeps every function's
kind and score for later runs (the permuter takes the score).

--flags replaces configure.py's CFLAGS (the unit's cflags.txt extras are
added either way), to see what another option set does. --sweep compiles
every unit with each option set of FLAG_SETS below and reports, per set, the
functions it improves or makes match against the build's flags.
"""

import argparse
import concurrent.futures as cf
import difflib
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fncmp  # noqa: E402
import splits as sp  # noqa: E402
from xbe import Xbe  # noqa: E402

ROOT = fncmp.ROOT
configure = fncmp.configure

BASE = configure.CFLAGS + " /DNONMATCHING"
# Option sets the sweep tries, each against BASE. Only options VC 7.0 (13.00)
# takes; the XDK's defaults for a release build were /O2 with /G6 or /GB.
FLAG_SETS = {
    "G5": "/G5", "G6": "/G6", "G7": "/G7", "GB": "/GB",
    "Ox": "/Ox", "Og-": "/Og-", "Oi-": "/Oi-", "Os": "/Os", "Ot": "/Ot",
    "Ob1": "/Ob1", "Ob2": "/Ob2", "Ob0": "/Ob0", "Oy-": "/Oy-",
    "GX": "/GX", "GR": "/GR", "Gs": "/Gs", "GSsec": "/GS", "Ge": "/Ge",
    "Op": "/Op", "QIfist": "/QIfist",
    "G6Ox": "/G6 /Ox", "G6GX": "/G6 /GX", "Zi": "/Zi", "Z7": "/Z7",
    "Gm": "/Gm", "arch": "/arch:SSE", "arch2": "/arch:SSE2",
}

REG = r"\b(?:e?[abcd]x|[abcd][lh]|e?[sd]il?|e?[sb]pl?)\b"
REG_RE = re.compile(REG)
STACK_RE = re.compile(r"\[(esp|ebp)( [+-] 0x[0-9a-f]+| [+-] \d+)?\]")
HEX_RE = re.compile(r"0x[0-9a-f]+")


def units_with_ranges(names=None):
    nm = configure.read_list(os.path.join(ROOT, configure.CONFIG, "nonmatching.txt"))
    out = []
    for u in sp.load_splits(os.path.join(ROOT, configure.CONFIG, "splits.txt")):
        if names and u.name not in names:
            continue
        if not names and u.name not in nm:
            continue
        text = [(r.start, r.end) for r in u.ranges if r.section == ".text"]
        if text and os.path.exists(os.path.join(ROOT, u.name)):
            out.append((u.name, text))
    return out


def norm(ins, lo, hi, labels, regs=False, stack=False):
    t = ins[2]
    # Addresses inside the function (branch targets, table entries) are
    # labels: the number of the instruction they point at.
    t = HEX_RE.sub(lambda m: f"L{labels.get(int(m.group(0), 16), '?')}"
                   if lo <= int(m.group(0), 16) < hi else m.group(0), t)
    if stack:
        t = STACK_RE.sub(lambda m: f"[{'R' if regs else m.group(1)} + S]", t)
    if regs:
        t = REG_RE.sub("R", t)
    return t


def classify(mine, theirs, lo, hi):
    """(kind, lines): how two disassemblies differ, and how many lines do."""
    lm = {ins[0]: n for n, ins in enumerate(mine)}
    lt = {ins[0]: n for n, ins in enumerate(theirs)}

    def seq(**k):
        return [norm(i, lo, hi, lm, **k) for i in mine], [norm(i, lo, hi, lt, **k) for i in theirs]
    a, b = seq()
    sm = difflib.SequenceMatcher(None, a, b, autojunk=False)
    lines = max(len(a), len(b)) - sum(m.size for m in sm.get_matching_blocks())
    if a == b:
        return "match", 0   # same text, other bytes: encodings; rare
    if seq(regs=True)[0] == seq(regs=True)[1]:
        return "reg", lines
    if seq(stack=True)[0] == seq(stack=True)[1]:
        return "stack", lines
    a2, b2 = seq(regs=True, stack=True)
    if a2 == b2:
        return "regstack", lines
    if sorted(a2) == sorted(b2):
        return "order", lines
    return "struct", lines


def scan_unit(args):
    """Compile one unit and classify its functions; runs in a worker process."""
    name, ranges, flags, tag = args
    x = Xbe.load(configure.find_orig(None))
    by_name, by_va = fncmp.load_symbols()
    d = os.path.join(ROOT, "build", "nmscan", tag)
    os.makedirs(d, exist_ok=True)
    out = os.path.join(d, re.sub(r"[^A-Za-z0-9_.-]", "_", name) + ".obj")
    err = fncmp.compile_c(os.path.join(ROOT, name), out, flags=flags, quiet=True)
    if err:
        return name, {"error": err.strip().splitlines()[-1][:200] if err.strip() else "failed"}
    res = {}
    for r in fncmp.compare(fncmp.Obj(out), x, by_name):
        va = r["va"]
        if va is None or not any(lo <= va < hi for lo, hi in ranges):
            continue
        if r["same"] and not r["masked"]:
            res[r["name"]] = {"kind": "match", "lines": 0, "bytes": r["tsize"]}
            continue
        mine, theirs = fncmp.listings(r, by_va)
        kind, lines = classify(mine, theirs, va, va + max(r["tsize"], r["size"]))
        res[r["name"]] = {"kind": kind, "lines": lines, "bytes": r["tsize"],
                          "len": [len(mine), len(theirs)]}
    return name, res


KINDS = ["match", "reg", "stack", "regstack", "order", "struct"]


def run(units, flags, tag, jobs):
    work = [(n, r, flags, tag) for n, r in units]
    out = {}
    with cf.ProcessPoolExecutor(jobs) as ex:
        for name, res in ex.map(scan_unit, work):
            out[name] = res
    return out


def summary(result):
    funcs = {}
    for u, res in result.items():
        if "error" in res:
            continue
        for f, r in res.items():
            funcs[f] = r
    rows = []
    for k in KINDS:
        fs = [f for f, r in funcs.items() if r["kind"] == k]
        rows.append((k, len(fs), sum(funcs[f]["bytes"] for f in fs)))
    return funcs, rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("units", nargs="*")
    ap.add_argument("--flags", help="cl options in place of configure.py's CFLAGS")
    ap.add_argument("--sweep", action="store_true", help="try every option set in FLAG_SETS")
    ap.add_argument("-j", type=int, default=4)
    ap.add_argument("--json")
    a = ap.parse_args()
    units = units_with_ranges(set(a.units) if a.units else None)
    if not units:
        sys.exit("nmscan: no units")
    base = run(units, a.flags or BASE, "base", a.j)
    errs = {u: r["error"] for u, r in base.items() if "error" in r}
    funcs, rows = summary(base)
    print(f"{len(units)} units, {len(funcs)} functions" + (f", {len(errs)} failed to compile" if errs else ""))
    print(f"{'kind':<10}{'functions':>10}{'bytes':>10}")
    for k, n, b in rows:
        print(f"{k:<10}{n:>10}{b:>10}")
    for u, e in sorted(errs.items()):
        print(f"  compile failed: {u}: {e}")
    report = {"flags": a.flags or BASE, "units": base}
    if a.sweep:
        report["sweep"] = {}
        print(f"\n{'set':<8}{'match':>6}{'better':>7}{'worse':>6}  (functions against the build's flags)")
        for tag, extra in FLAG_SETS.items():
            res = run(units, BASE + " " + extra, tag, a.j)
            got, _ = summary(res)
            match = [f for f, r in got.items() if r["kind"] == "match" and funcs.get(f, {}).get("kind") != "match"]
            better = [f for f, r in got.items() if f in funcs and r["lines"] < funcs[f]["lines"]]
            worse = [f for f, r in got.items() if f in funcs and r["lines"] > funcs[f]["lines"]]
            report["sweep"][tag] = {"flags": extra, "match": match, "better": better, "worse": worse}
            print(f"{tag:<8}{len(match):>6}{len(better):>7}{len(worse):>6}  {' '.join(match[:6])}", flush=True)
            if a.json:
                with open(a.json, "w", encoding="utf-8") as f:
                    json.dump(report, f, indent=1)
    if a.json:
        with open(a.json, "w", encoding="utf-8") as f:
            json.dump(report, f, indent=1)


if __name__ == "__main__":
    sys.exit(main())
