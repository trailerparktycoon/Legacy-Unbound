"""Try C variations of one function until cl gives the original's bytes.

    python tools/scripts/permute.py UNIT.c FUNCTION [--iters N] [--seed S] [--flags "..."]
                                    [--minutes M] [--out FILE]
    python tools/scripts/permute.py --scan SCAN.json [--kinds reg,order] [--max-lines N]
                                    [--minutes M] [-j N] [--json OUT]

A random walk in the style of decomp-permuter, on the source text: each step
applies one change that keeps the meaning of the C (or fails to compile,
and is dropped) to the function's body, compiles the unit as fncmp.py does
in a copy under build/permute/, and scores the function against the XBE
(nmscan.py's instruction-line count). A change that lowers the score is
kept; one that leaves it equal is kept now and then, to cross flat ground;
the rest are dropped. It stops at a byte match, after --iters steps or
after --minutes.

The changes are the ones that have moved cl 13.00's register and stack
choices in this project (docs/matching.md, "Source shapes"):

    swap      two adjacent simple statements or declarations (the order of
              locals is the order of their stack slots and their register
              priority; statement order moves scheduling)
    move      one simple statement up or down by up to three
    commute   swap the operands of a commutative operator
    flip      write a comparison the other way round (a < b to b > a)
    not       `!x` to `x == 0` and back
    sign      a local's `int` to `unsigned int` and back
    temp      read a member, element or variable into a new local just
              before the statement that uses it
    split     `T a = e;` at the end of the declarations to `T a;` and `a = e;`
    paren     `a + b + c` to `a + (b + c)` (cl does not reassociate integer
              sums the same way)

On a match, the changes that don't matter are undone one at a time and
temporaries folded back, so the diff printed is the one that does.
--scan runs one walk for each function of an nmscan.py --json report whose
kind and distance fit, a few at a time.

The function can be in the unit or in a file the unit includes by its bare
name (the `*_whole.c` pattern); both are copied. The best source found is
written to --out (default build/permute/<function>/best.c) and its diff
against the original printed; nothing in src/ is changed.
"""

import argparse
import difflib
import os
import random
import re
import shutil
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fncmp  # noqa: E402
import nmscan  # noqa: E402
from xbe import Xbe  # noqa: E402

ROOT = fncmp.ROOT
configure = fncmp.configure

OPERAND = r"(?:[A-Za-z_]\w*(?:\[[^\[\]]+\])?(?:(?:->|\.)\w+(?:\[[^\[\]]+\])?)*|\d+(?:\.\d+)?f?)"
COMMUTE_RE = re.compile(rf"(?<![\w\].>-])({OPERAND}) (\+|\*|&|\||\^|==|!=) ({OPERAND})(?![\w\[(.]|->)")
FLIP = {"<": ">", ">": "<", "<=": ">=", ">=": "<="}
FLIP_RE = re.compile(rf"(?<![\w\].>-])({OPERAND}) (<=|>=|<|>) ({OPERAND})(?![\w\[(.]|->)")
NOT_RE = re.compile(rf"!({OPERAND})(?![\w\[(.]|->)")
EQ0_RE = re.compile(rf"\(({OPERAND}) == 0\)")
SUM3_RE = re.compile(rf"({OPERAND}) ([+*]) ({OPERAND}) \2 ({OPERAND})(?![\w\[(.]|->)")
TYPES = r"(?:const |volatile |register |static )*(?:unsigned |signed )?(?:struct \w+|int|short|char|long|float|double|u?int\d*|[A-Z]\w*|\w+_t)"
DECL_RE = re.compile(rf"^(\s*){TYPES}[\s*]+\w+(?:\[\w*\])?(?:\s*=\s*[^;]+)?;\s*$")
SPLIT_RE = re.compile(rf"^(\s*)({TYPES}[\s*]+)(\w+)\s*=\s*([^;]+);\s*$")
SKIP_RE = re.compile(r"^\s*(return|break|continue|case|default|goto|else|if|for|while|do|switch)\b|[{}]|^\s*#|//|/\*")


class Types:
    """Declared types of names (struct fields, globals, locals), read from the
    unit, the file holding the function and the headers they include, for the
    temporaries the `temp` change introduces."""

    def __init__(self, paths):
        self.text = []
        seen = set()
        todo = list(paths)
        while todo:
            p = todo.pop()
            if p in seen or not os.path.exists(p):
                continue
            seen.add(p)
            t = open(p, encoding="latin1").read()
            self.text.append(t)
            for inc in re.findall(r'^\s*#\s*include\s+"([^"]+)"', t, re.M):
                for base in (os.path.dirname(p), os.path.join(ROOT, "include")):
                    todo.append(os.path.normpath(os.path.join(base, inc)))
        self.cache = {}

    def of(self, name):
        """(type text such as `struct player *`, is an array), or None."""
        if name not in self.cache:
            rx = re.compile(r"^\s*((?:unsigned |signed |const |volatile )*(?:struct \w+|\w+))"
                            rf"\s*(\**)\s*\b{re.escape(name)}\s*(\[[^\]]*\])?\s*;", re.M)
            got = None
            for t in self.text:
                m = rx.search(t)
                if m and m.group(1) not in ("return", "goto", "else", "case"):
                    got = (m.group(1) + " " + m.group(2)).strip(), bool(m.group(3))
                    break
            self.cache[name] = got
        return self.cache[name]


LVALUE_AFTER = re.compile(r"^\s*(=[^=]|\+=|-=|\*=|/=|\|=|&=|\^=|<<=|>>=|\+\+|--)")


def temp(lines, rng, types, n):
    """Read a member, element or variable into a new local just before the
    statement that uses it (cl's register and stack choices follow the
    locals the source names)."""
    cand = [i for i in range(1, len(lines)) if simple(lines[i]) and not DECL_RE.match(lines[i])
            and lines[i - 1].strip().endswith((";", "{", "}", ":"))]
    if not cand:
        return None
    i = rng.choice(cand)
    line = lines[i]
    ms = [m for m in re.finditer(OPERAND, line)
          if not LVALUE_AFTER.match(line[m.end():])
          and not line[:m.start()].rstrip().endswith(("&", "++", "--"))
          and not line[m.end():].lstrip().startswith("(") and not m.group(0)[0].isdigit()
          and (m.start() == 0 or not (line[m.start() - 1].isalnum() or line[m.start() - 1] in "_.>"))]
    if not ms:
        return None
    m = rng.choice(ms)
    expr = m.group(0)
    last = re.split(r"->|\.", expr)[-1]
    is_elem = last.endswith("]")
    t = types.of(re.sub(r"\[.*", "", last))
    if not t or t[1] != is_elem:
        return None
    name = f"ptmp{n}"
    lines[i] = line[:m.start()] + name + line[m.end():]
    lines.insert(i, " " * indent(line) + f"{name} = {expr};")
    # The declaration goes after the function's own declarations.
    k = 1
    while k < len(lines) and (DECL_RE.match(lines[k]) or not lines[k].strip()):
        k += 1
    lines.insert(k, f"    {t[0]} {name};")
    return "\n".join(lines)


def find_function(path, name):
    """(start, body_start, end) offsets of NAME's definition in path, or None."""
    src = open(path, encoding="latin1").read()
    m = re.search(rf"^[^\n;{{}}#]*\b{re.escape(name)}\s*\([^;{{}}]*\)\s*\{{", src, re.M)
    if not m:
        return None
    depth, i = 0, m.end() - 1
    while i < len(src):
        c = src[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return m.start(), m.end(), i
        i += 1
    return None


def simple(line):
    s = line.strip()
    return s.endswith(";") and not SKIP_RE.search(line) and s.count(";") == 1


def indent(line):
    return len(line) - len(line.lstrip())


def mutate(body, rng, types=None, n=0):
    """One random change to the body text, or None if the pick didn't apply."""
    lines = body.split("\n")
    kind = rng.choice(["swap", "swap", "swap", "move", "commute", "commute", "flip", "not",
                       "sign", "split", "paren", "temp", "temp", "temp"])
    if kind == "temp":
        got = temp(lines, rng, types, n) if types else None
        return (kind, got) if got else None
    if kind in ("swap", "move"):
        cand = [i for i in range(len(lines) - 1) if simple(lines[i])]
        if not cand:
            return None
        i = rng.choice(cand)
        if kind == "swap":
            j = i + 1
        else:
            j = i + rng.choice([-3, -2, 2, 3])
        if not 0 <= j < len(lines) or not simple(lines[j]) or indent(lines[i]) != indent(lines[j]):
            return None
        lo, hi = min(i, j), max(i, j)
        # Only within one run of simple statements at one depth.
        if any(not simple(l) or indent(l) != indent(lines[i]) for l in lines[lo:hi + 1]):
            return None
        line = lines.pop(i)
        lines.insert(j, line)
        return kind, "\n".join(lines)
    i = rng.randrange(len(lines))
    line = lines[i]
    if "//" in line or line.lstrip().startswith(("#", "/*", "*")):
        return None
    if kind == "commute":
        ms = list(COMMUTE_RE.finditer(line))
        if not ms:
            return None
        m = rng.choice(ms)
        new = line[:m.start()] + f"{m.group(3)} {m.group(2)} {m.group(1)}" + line[m.end():]
    elif kind == "flip":
        ms = list(FLIP_RE.finditer(line))
        if not ms:
            return None
        m = rng.choice(ms)
        new = line[:m.start()] + f"{m.group(3)} {FLIP[m.group(2)]} {m.group(1)}" + line[m.end():]
    elif kind == "not":
        ms = [("n", m) for m in NOT_RE.finditer(line)] + [("e", m) for m in EQ0_RE.finditer(line)]
        ms = [(t, m) for t, m in ms if not (t == "n" and line[m.end():m.end() + 1] == "=")]
        if not ms:
            return None
        t, m = rng.choice(ms)
        rep = f"({m.group(1)} == 0)" if t == "n" else f"(!{m.group(1)})"
        new = line[:m.start()] + rep + line[m.end():]
    elif kind == "sign":
        if not DECL_RE.match(line):
            return None
        if re.search(r"\bunsigned int\b", line):
            new = line.replace("unsigned int", "int", 1)
        elif re.search(r"^\s*int\b", line):
            new = re.sub(r"^(\s*)int\b", r"\1unsigned int", line, count=1)
        else:
            return None
    elif kind == "split":
        m = SPLIT_RE.match(line)
        if not m or "(" in m.group(2):
            return None
        # Only the last declaration of its block: C89 wants declarations first.
        if i + 1 < len(lines) and DECL_RE.match(lines[i + 1]):
            return None
        lines[i] = f"{m.group(1)}{m.group(2)}{m.group(3)};"
        lines.insert(i + 1, f"{m.group(1)}{m.group(3)} = {m.group(4)};")
        return kind, "\n".join(lines)
    else:  # paren
        ms = list(SUM3_RE.finditer(line))
        if not ms:
            return None
        m = rng.choice(ms)
        new = line[:m.start()] + f"{m.group(1)} {m.group(2)} ({m.group(3)} {m.group(2)} {m.group(4)})" + line[m.end():]
    if new == line:
        return None
    lines[i] = new
    return kind, "\n".join(lines)


class Scorer:
    def __init__(self, unit, func, flags):
        self.unit = os.path.relpath(os.path.abspath(unit), ROOT).replace("\\", "/")
        self.func = func
        self.flags = flags
        self.x = Xbe.load(configure.find_orig(None))
        self.by_name, self.by_va = fncmp.load_symbols()
        self.name = fncmp.lookup_name(self.by_name, func if func.startswith("_") or func in self.by_name
                                      else "_" + func)

    def score(self, src, out):
        """(score, same): instruction lines that differ, or None if it didn't compile."""
        err = fncmp.compile_c(src, out, flags=self.flags, quiet=True, key=self.unit,
                              inc=[os.path.dirname(os.path.join(ROOT, self.unit))])
        if err:
            return None, False
        for r in fncmp.compare(fncmp.Obj(out), self.x, self.by_name):
            if r["name"] != self.name or r["va"] is None:
                continue
            if r["same"] and not r["masked"]:
                return 0, True
            mine, theirs = fncmp.listings(r, self.by_va)
            kind, lines = nmscan.classify(mine, theirs, r["va"], r["va"] + max(r["size"], r["tsize"]))
            return max(lines, 1), False
        return None, False


def batch(argv):
    """permute.py --scan SCAN.json: one walk per function nmscan.py found near."""
    import concurrent.futures as cf
    import json
    import subprocess
    ap = argparse.ArgumentParser(prog="permute.py --scan")
    ap.add_argument("--scan", required=True, help="nmscan.py --json output")
    ap.add_argument("--kinds", default="reg,stack,regstack,order,struct")
    ap.add_argument("--max-lines", type=int, default=12)
    ap.add_argument("--minutes", type=float, default=10)
    ap.add_argument("--iters", type=int, default=5000)
    ap.add_argument("-j", type=int, default=4)
    ap.add_argument("--json", help="write each function's result here")
    ap.add_argument("--seed", type=int, default=1)
    a = ap.parse_args(argv)
    kinds = set(a.kinds.split(","))
    todo = []
    for unit, res in json.load(open(a.scan, encoding="utf-8"))["units"].items():
        for f, r in (res.items() if "error" not in res else ()):
            if r["kind"] in kinds and r["lines"] <= a.max_lines:
                todo.append((r["lines"], unit, f))
    todo.sort()
    print(f"{len(todo)} functions, {a.j} at a time, {a.minutes} minutes each", flush=True)

    def one(t):
        lines, unit, f = t
        d = os.path.join(ROOT, "build", "permute", re.sub(r"\W", "_", f.lstrip("_")))
        os.makedirs(d, exist_ok=True)
        r = subprocess.run([sys.executable, os.path.abspath(__file__), unit, f, "--minutes", str(a.minutes),
                            "--iters", str(a.iters), "--seed", str(a.seed)], capture_output=True, text=True)
        with open(os.path.join(d, "log.txt"), "w", encoding="utf-8") as fh:
            fh.write(r.stdout + r.stderr)
        last = [ln for ln in r.stdout.splitlines() if ln.startswith(("MATCH", "best"))]
        return unit, f, lines, r.returncode == 0, last[0] if last else (r.stderr.strip().splitlines() or ["?"])[-1]

    out = []
    with cf.ThreadPoolExecutor(a.j) as ex:
        for unit, f, lines, ok, msg in ex.map(one, todo):
            out.append(dict(unit=unit, function=f, start=lines, match=ok, result=msg))
            print(f"{'MATCH' if ok else '     '} {f} ({unit}, {lines} lines): {msg}", flush=True)
            if a.json:
                with open(a.json, "w", encoding="utf-8") as fh:
                    json.dump(out, fh, indent=1)
    print(f"{sum(o['match'] for o in out)} of {len(out)} matched")
    return 0


def minimize(orig, best, score, build):
    """Undo the walk's changes one hunk at a time while the score holds, so
    what is left is the change that matters (a plateau walk collects others,
    and temporaries that do nothing)."""
    a = orig.split("\n")
    cur = best.split("\n")
    changed = True
    while changed:
        changed = False
        ops = [o for o in difflib.SequenceMatcher(None, a, cur, autojunk=False).get_opcodes()
               if o[0] != "equal"]
        for tag, i1, i2, j1, j2 in reversed(ops):
            cand = cur[:j1] + a[i1:i2] + cur[j2:]
            s, _ = build("\n".join(cand))
            if s is not None and s <= score:
                cur, changed = cand, True
                break
        if changed:
            continue
        # Put a temporary's value back where it is used.
        for k, line in enumerate(cur):
            m = re.match(r"^\s*(ptmp\d+) = (.+);\s*$", line)
            if not m:
                continue
            rest = [re.sub(rf"\b{m.group(1)}\b", m.group(2), l) for l in cur[k + 1:]]
            cand = cur[:k] + rest
            s, _ = build("\n".join(cand))
            if s is not None and s <= score:
                cur, changed = cand, True
                break
        if changed:
            continue
        # Drop the declarations of temporaries nothing uses any more.
        for k, line in enumerate(cur):
            m = re.match(r"^\s*[\w ]+[\s*]+(ptmp\d+);\s*$", line)
            if m and not any(m.group(1) in l for j, l in enumerate(cur) if j != k):
                cand = cur[:k] + cur[k + 1:]
                s, _ = build("\n".join(cand))
                if s is not None and s <= score:
                    cur, changed = cand, True
                    break
    return "\n".join(cur)


def main():
    if "--scan" in sys.argv:
        return batch(sys.argv[1:])
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("unit")
    ap.add_argument("function")
    ap.add_argument("--iters", type=int, default=2000)
    ap.add_argument("--minutes", type=float, default=30)
    ap.add_argument("--seed", type=int)
    ap.add_argument("--flags", default=nmscan.BASE)
    ap.add_argument("--plateau", type=float, default=0.25, help="chance to keep an equal score")
    ap.add_argument("--out")
    a = ap.parse_args()
    rng = random.Random(a.seed)
    unit = os.path.abspath(a.unit)
    fname = a.function.lstrip("_") if not a.function.startswith("?") else a.function
    # The function is in the unit or in a file the unit includes by bare name.
    host = unit
    loc = find_function(unit, fname)
    if not loc:
        for inc in re.findall(r'^\s*#\s*include\s+"([^"/\\]+)"', open(unit, encoding="latin1").read(), re.M):
            p = os.path.join(os.path.dirname(unit), inc)
            if os.path.exists(p) and find_function(p, fname):
                host, loc = p, find_function(p, fname)
                break
    if not loc:
        sys.exit(f"permute: no definition of {fname} in {a.unit} or the files it includes")
    work = os.path.join(ROOT, "build", "permute", re.sub(r"\W", "_", fname))
    os.makedirs(work, exist_ok=True)
    src_unit = os.path.join(work, os.path.basename(unit))
    src_host = os.path.join(work, os.path.basename(host))
    if host != unit:
        shutil.copy(unit, src_unit)
    text = open(host, encoding="latin1").read()
    head, body, tail = text[:loc[1]], text[loc[1]:loc[2]], text[loc[2]:]
    sc = Scorer(a.unit, a.function, a.flags)
    out = os.path.join(work, "cur.obj")

    def build(b):
        with open(src_host, "w", encoding="latin1", newline="") as f:
            f.write(head + b + tail)
        return sc.score(src_unit, out)

    best, same = build(body)
    if best is None:
        sys.exit("permute: the unit doesn't compile as it is")
    print(f"start: {best} lines differ")
    start = best
    cur, cur_score, best_body = body, best, body
    types = Types([unit, host])
    t0, kinds, tried, built = time.time(), {}, 0, 0
    for it in range(a.iters):
        if same or time.time() - t0 > a.minutes * 60:
            break
        m = mutate(cur, rng, types, it)
        if not m:
            continue
        kind, cand = m
        tried += 1
        s, ok = build(cand)
        if s is None:
            continue
        built += 1
        if s < cur_score or (s == cur_score and rng.random() < a.plateau):
            cur, cur_score = cand, s
            if s < best:
                kinds[kind] = kinds.get(kind, 0) + 1
                best, best_body, same = s, cand, ok
                print(f"step {it}: {s} lines ({kind})", flush=True)
        # Wander back to the best now and then, so a long plateau walk can't drift far.
        if rng.random() < 0.02:
            cur, cur_score = best_body, best
    if best < start:
        best_body = minimize(body, best_body, best, build)
    dest = a.out or os.path.join(work, "best" + os.path.splitext(host)[1])
    with open(dest, "w", encoding="latin1", newline="") as f:
        f.write(head + best_body + tail)
    build(best_body)
    print(f"{'MATCH' if same else 'best'}: {best} lines differ after {it + 1} steps, "
          f"{time.time() - t0:.0f} s ({tried} changes tried, {built} compiled); kept changes {kinds}")
    print(f"written to {os.path.relpath(dest, ROOT)}")
    for line in difflib.unified_diff(body.split("\n"), best_body.split("\n"), "original", "best", lineterm="", n=1):
        print(line)
    return 0 if same else 1


if __name__ == "__main__":
    sys.exit(main())
