#!/usr/bin/env python3
"""Functions whose declarations disagree on pointer against integer.

    python tools/scripts/protos.py [--port DIR] [--ref REF] [--cc GCC] [-j N] [--verbose]

On the Xbox an int and a pointer are both 4 bytes, so a unit that declares
a function's pointer parameter (or return) as an int still works. On
64-bit builds it doesn't: on Windows x64 an int stack argument sets only 4
of its slot's 8 bytes, and an int return keeps only eax. pc64's ASan run
crashed that way: auxanim_3.c declared MBNewWorldPsys(int a, ..., int b,
int c, float *dir), and the name arrived as 0x000001DB00000000.

This builds the C units as dupdefs.py does (gdl-port's gen_game.py
transform and port_compat.h, aarch64 GCC), with -fsyntax-only -aux-info,
which writes every function declaration and definition each unit sees,
headers included. Each external function's declarations are compared
position by position, and the return type: a pointer in one and an integer
type (char, short, int, long and their unsigned forms, or a typedef of
one) in another is an error. Other differences (float against int, struct
types, counts) are not checked. C++ units have no -aux-info and are left
out, though the C prototypes of their extern "C" functions are compared.

Known, harmless mismatches go in config/xbox/protos_ok.txt, one function
name per line with the reason after a #. With no gdl-port checkout or no
devkitA64 GCC, it says so and exits 0 (tools/ci.py runs it that way).
Exit 1 on an error.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dupdefs  # noqa: E402

ROOT = dupdefs.ROOT
OUT = os.path.join(ROOT, "build", "protos")
OK_LIST = os.path.join(ROOT, "config", "xbox", "protos_ok.txt")

AUX = re.compile(r"^/\* (.*?):(\d+):(\w\w) \*/ (.*?);(?: /\*.*\*/)?\s*$")
DECL = re.compile(r"^(?P<ret>.*?)\b(?P<name>[A-Za-z_]\w*) \((?P<params>.*)\)$")
INT_WORDS = {"char", "short", "int", "long", "signed", "unsigned", "_Bool"}
FLOAT_WORDS = {"float", "double"}
OTHER_WORDS = {"void", "struct", "union", "enum"}
QUAL = {"const", "volatile", "register", "extern", "static", "inline", "__inline",
        "__inline__", "restrict", "__restrict", "__cdecl", "__stdcall", "__fastcall"}
KINDS = ("ptr", "int", "float")
TYPEDEF = re.compile(r"\btypedef\s+([^;{}()]*?)\s*\b([A-Za-z_]\w*)\s*;")


def split_top(s):
    out, depth, cur = [], 0, ""
    for ch in s:
        depth += ch in "(["
        depth -= ch in ")]"
        if ch == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
        else:
            cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


def kind(t, typedefs, named):
    """'ptr', 'int', 'float' or None (anything else) for a C type as
    -aux-info writes it; named: a definition's parameter, whose last word is
    its name."""
    if "*" in t or "[" in t or "(" in t:
        return "ptr"
    words = [w for w in re.findall(r"[A-Za-z_]\w*", t) if w not in QUAL]
    if named and len(words) > 1:
        words = words[:-1]
    if not words or any(w in OTHER_WORDS for w in words):
        return None
    if any(w in FLOAT_WORDS for w in words):
        return "float"
    if all(w in INT_WORDS for w in words):
        return "int"
    if len(words) == 1 and words[0] in typedefs:
        return typedefs[words[0]]
    return None


def read_typedefs(gen):
    """Typedef name -> 'ptr' or 'int', from the generated tree's sources and
    headers (a typedef of a typedef is followed)."""
    raw = {}
    for dirpath, _, files in os.walk(gen):
        for f in files:
            if f.endswith((".h", ".c", ".cpp")):
                with open(os.path.join(dirpath, f), encoding="latin-1") as fh:
                    text = re.sub(r"/\*.*?\*/|//[^\n]*", " ", fh.read(), flags=re.S)
                for m in TYPEDEF.finditer(text):
                    raw.setdefault(m.group(2), m.group(1))
    out = {}
    for _ in range(4):
        for name, t in raw.items():
            k = kind(t, out, False)
            if k:
                out[name] = k
    return out


def aux_unit(cc, portdir, gen, auxdir, rel):
    src = os.path.join(gen, rel)
    aux = os.path.join(auxdir, rel + ".aux")
    os.makedirs(os.path.dirname(aux), exist_ok=True)
    cmd = [cc, "-fsyntax-only", "-w", "-std=gnu11", "-fpermissive", "-fno-strict-aliasing",
           "-include", os.path.join(portdir, "include", "port_compat.h"),
           "-I", os.path.join(portdir, "include"), "-I", os.path.join(gen, "include"),
           "-aux-info", aux, src]
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode:
        first = next((l for l in p.stderr.splitlines() if "error" in l), p.stderr.strip()[:200])
        return rel, None, first
    return rel, aux, None


def where(gen, path, line):
    path = os.path.normpath(path)
    try:
        rel = os.path.relpath(path, gen)
    except ValueError:
        rel = path
    if rel.startswith(".."):
        rel = os.path.basename(path)
    return "%s:%s" % (rel.replace(os.sep, "/"), line)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--port", help="gdl-port checkout (default: $GDL_PORT, or ../gdl-port)")
    ap.add_argument("--ref", default="origin/main", help="gdl-port ref to read (default origin/main)")
    ap.add_argument("--cc", default=os.environ.get("GDL_A64_GCC", dupdefs.DEFAULT_CC))
    ap.add_argument("-j", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--verbose", action="store_true", help="also list the allowed mismatches")
    a = ap.parse_args()

    port = dupdefs.find_port(a.port)
    if not port:
        print("protos: skipped (no gdl-port checkout; pass --port or set GDL_PORT)")
        return 0
    if not shutil.which(a.cc) and not os.path.isfile(a.cc):
        print("protos: skipped (no aarch64 GCC at %s; pass --cc or set GDL_A64_GCC)" % a.cc)
        return 0
    portdir = os.path.join(a.out, "port")
    gen = os.path.join(a.out, "gen")
    auxdir = os.path.join(a.out, "aux")
    dupdefs.fetch_port(port, a.ref, portdir)
    dupdefs.generate(portdir, gen)
    todo = [u for u in dupdefs.units(portdir) if u.endswith(".c")]
    typedefs = read_typedefs(gen)

    ok = {}
    if os.path.exists(OK_LIST):
        with open(OK_LIST, encoding="utf-8") as f:
            for line in f:
                name = line.split("#")[0].strip()
                if name:
                    ok[name] = line.split("#", 1)[1].strip() if "#" in line else ""

    # name -> {(ret kind, (param kinds...)): {where}}
    seen = {}
    failed = []
    with ThreadPoolExecutor(max_workers=a.j) as ex:
        for rel, aux, err in ex.map(lambda r: aux_unit(a.cc, portdir, gen, auxdir, r), todo):
            if err:
                failed.append((rel, err))
                continue
            with open(aux, encoding="latin-1") as f:
                for line in f:
                    m = AUX.match(line.strip())
                    if not m:
                        continue
                    path, lno, flags, decl = m.groups()
                    if flags[0] != "N":           # an old-style (unprototyped) one
                        continue
                    d = DECL.match(decl)
                    if not d or re.search(r"\bstatic\b", d.group("ret")):
                        continue
                    named = flags[1] == "F"
                    params = split_top(d.group("params"))
                    if params in (["void"], []):
                        params = []
                    ret = d.group("ret").strip()
                    rk = "void" if re.sub(r"(extern|inline|__inline)", "", ret).strip() == "void"                         else kind(ret, typedefs, False)
                    sig = (rk,
                           tuple("..." if p == "..." else kind(p, typedefs, named) for p in params))
                    seen.setdefault(d.group("name"), {}).setdefault(sig, set()).add(
                        where(gen, path, lno) + (" (definition)" if named else ""))

    errors, allowed = [], []
    for name in sorted(seen):
        sigs = list(seen[name])
        bad = []
        for i in range(len(sigs)):
            for j in range(i + 1, len(sigs)):
                (r1, p1), (r2, p2) = sigs[i], sigs[j]
                if r1 and r2 and r1 != r2:
                    bad.append("return")
                for k, (x, y) in enumerate(zip(p1, p2)):
                    if x in KINDS and y in KINDS and x != y:
                        bad.append("parameter %d" % (k + 1))
        if not bad:
            continue
        item = (name, sorted(set(bad)), seen[name])
        (allowed if name in ok else errors).append(item)

    def show(tag, items):
        for name, bad, sigs in items:
            print("%s %s: the declarations disagree on %s" % (tag, name, ", ".join(bad)))
            for (r, ps), places in sorted(sigs.items(), key=lambda kv: sorted(kv[1])):
                desc = "%s (%s)" % (r or "-", ", ".join(p or "-" for p in ps))
                shown = sorted(places)
                more = " and %d more" % (len(shown) - 3) if len(shown) > 3 else ""
                print("    %s: %s%s" % (desc, ", ".join(shown[:3]), more))

    for rel, err in failed:
        print("note: %s does not build for aarch64 here: %s" % (rel, err))
    show("ERROR", errors)
    if a.verbose:
        show("ok   ", allowed)
    print("protos: %d C units, %d functions, %d whose declarations disagree (%d allowed in "
          "protos_ok.txt)" % (len(todo) - len(failed), len(seen), len(errors) + len(allowed),
                              len(allowed)))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
