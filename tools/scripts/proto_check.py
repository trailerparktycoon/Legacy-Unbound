#!/usr/bin/env python3
"""Calls that disagree with the function they reach (docs/statehash.md,
"Results nobody returned").

    python3 tools/scripts/proto_check.py --build build/ci-mac [--cc clang] [--list]
    python3 tools/scripts/proto_check.py --self-test [--cc clang]

The decomp declares functions file by file, so a unit can call one with
another prototype than its definition's. C has no check for that across
files, and the linker none either. Where they differ, the caller reads a
register the callee never set, or the callee reads one the caller never
set: a value left over from other code, different from each compiler. That
is how the boss camera took a world coordinate for the number of players
(GetPlayerAvgPos, 2026-12-23).

This compiles each of the build's C and C++ units to LLVM IR with the
build's own command (ninja -t compdb) at -O0, and compares every direct
call with the definition of the function it names:

  void-result    the call's result is used, the function returns nothing
  short-result   an integer result is read wider than the function sets
  result-kind    an integer is read as a float or a pointer, or back
  missing-args   the call passes fewer arguments than the function takes
  short-arg      an integer argument is passed narrower than it is read
  arg-kind       an argument of another kind (int, float, double, pointer)

A function defined in more than one unit (the decomp's _whole files) fails
only if the call disagrees with every definition.

Each finding is "<kind> <function>"; tools/scripts/proto_allow.txt lists
the known ones, each with why it is safe. A finding not on that list
fails; one on the list that no longer occurs is reported, to be taken off.
A unit that doesn't compile fails the check, and so does finding none of
the known ones: then it isn't seeing the game's units.
--list prints every finding with its callers. Needs clang: --cc names one
for a build made with another compiler (gcc's own options are dropped).
Prints PASS or the failures; exits 0 or 1.
"""
import argparse
import collections
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from decl_check import without_launcher  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
ALLOW = os.path.join(HERE, "proto_allow.txt")
DROP = ("-w", "-Wall", "-Wextra", "-c", "-MD", "-MMD", "-S", "-fpermissive")
DROP_ARG = ("-o", "-MT", "-MF", "-MQ")
NAME = r'@(?:"([^"]+)"|([\w.$]+))'
DEFINE = re.compile(r"define ([^@]*)" + NAME + r"\(")
CALL = re.compile(r"^\s*(?:(%[\w.]+) = )?(?:tail |musttail |notail )?(?:call|invoke) ([^@]*?)" + NAME + r"\(")
# What stands before a type in a define, a call or an argument list and says
# nothing about it.
ATTR = re.compile(r"^(?:dso_local|dso_preemptable|weak|weak_odr|linkonce|linkonce_odr|internal|private|hidden|"
                  r"protected|available_externally|extern_weak|common|external|unnamed_addr|local_unnamed_addr|"
                  r"noundef|nonnull|signext|zeroext|inreg|noalias|nocapture|returned|readonly|writeonly|nofree|"
                  r"immarg|ccc|fastcc|coldcc|swiftcc|x86_\w+cc|win64cc|align|captures|range|"
                  r"nnan|ninf|nsz|arcp|contract|afn|reassoc|fast|"
                  r"dereferenceable\(\d+\)|dereferenceable_or_null\(\d+\)|align\(?\d*\)?|\d+)$")


def split_args(text):
    """The top-level comma-separated parts of an argument list."""
    out, depth, cur, quoted = [], 0, "", False
    for ch in text:
        if ch == '"':
            quoted = not quoted
        if not quoted:
            if ch in "([{<":
                depth += 1
            elif ch in ")]}>":
                depth -= 1
            elif ch == "," and not depth:
                out.append(cur.strip())
                cur = ""
                continue
        cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


def parens(line, start):
    """What is inside the parentheses that open at start."""
    depth, quoted = 0, False
    for j in range(start, len(line)):
        ch = line[j]
        if ch == '"':
            quoted = not quoted
        elif quoted:
            continue
        elif ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if not depth:
                return line[start + 1:j]
    return ""


def type_of(text):
    """The first IR type in text, its attributes skipped: 'i32', 'ptr'..."""
    text = text.strip()
    while text:
        if text[0] in "[{<":
            depth = 0
            for j, ch in enumerate(text):
                depth += ch in "[{<("
                depth -= ch in "]}>)"
                if not depth:
                    return text[:j + 1]
            return text
        word = text.split(None, 1)
        if "(" in word[0] and not ATTR.match(word[0]):
            # byval(%struct.x), sret(...): a pointer's attribute.
            text = text[len(parens(text, text.index("("))) + text.index("(") + 2:].strip()
            continue
        if not ATTR.match(word[0]):
            return word[0].rstrip("*,") if not word[0].endswith("*") else "ptr"
        text = word[1] if len(word) > 1 else ""
    return ""


def int_bits(t):
    """An integer type's width as the ABIs pass it (a bool is a byte)."""
    m = re.match(r"i(\d+)$", t)
    return max(int(m.group(1)), 8) if m else 0


def kind_of(t):
    return "int" if int_bits(t) else t


def scan_ir(text, unit):
    """(definitions, calls) of a unit's IR: definitions {name: (result,
    arguments, variadic)} of the functions other units can call, calls
    [(callee, result, used, arguments, caller, unit)]."""
    defs, calls = {}, []
    caller, body = None, []

    def close():
        text = "\n".join(body)
        for line in body:
            m = CALL.match(line)
            if not m:
                continue
            callee = m.group(3) or m.group(4)
            if callee.startswith("llvm."):
                continue
            # The result's type is the first of what precedes the name; a
            # call through another prototype than the declaration's spells
            # the whole function type out: float (ptr, i32) @f.
            res = type_of(m.group(2))
            args = [type_of(a) for a in split_args(parens(line, m.end() - 1))]
            used = False
            if m.group(1) and res != "void":
                used = len(re.findall(re.escape(m.group(1)) + r"(?![\w.])", text)) > 1
            calls.append((callee, res, used, args, caller, unit))

    for line in text.split("\n"):
        if line.startswith("define "):
            m = DEFINE.match(line)
            caller, body = m.group(2) or m.group(3), []
            args = split_args(parens(line, m.end() - 1))
            variadic = bool(args) and args[-1] == "..."
            if " internal " not in " " + m.group(1) and " private " not in " " + m.group(1):
                defs[caller] = (type_of(m.group(1)), [type_of(a) for a in args if a != "..."], variadic)
        elif line == "}" and caller is not None:
            close()
            caller = None
        elif caller is not None:
            body.append(line)
    return defs, calls


def differs(call, definition):
    """The kinds of difference between a call and a definition."""
    _, res, used, args, _, _ = call
    dres, dargs, variadic = definition
    out = set()
    if used:
        if dres == "void":
            out.add("void-result")
        elif int_bits(res) and int_bits(dres):
            if int_bits(res) > int_bits(dres):
                out.add("short-result")
        elif kind_of(res) != kind_of(dres):
            out.add("result-kind")
    if len(args) < len(dargs):
        out.add("missing-args")
    if not (variadic and not dargs):
        for a, d in zip(args, dargs):
            if int_bits(a) and int_bits(d):
                if int_bits(a) < int_bits(d):
                    out.add("short-arg")
            elif kind_of(a) != kind_of(d):
                out.add("arg-kind")
    return out


def command(e, cc):
    args = without_launcher(shlex.split(e["command"]))
    cmd, skip = [], False
    for a in args:
        if skip:
            skip = False
        elif a in DROP_ARG:
            skip = True
        elif a not in DROP and not a.startswith(("-O", "-g", "-Werror")):
            cmd.append(a)
    if cc:
        cpp = e["file"].endswith((".cpp", ".cc", ".mm"))
        cmd[0] = cc + "++" if cpp and not cc.endswith("++") else cc
        cmd = [a for a in cmd if not a.startswith("-fno-toplevel-reorder")]
    return cmd + ["-w", "-O0", "-ferror-limit=0", "-Wno-unknown-warning-option", "-Wno-error",
                  "-Wno-error=implicit-function-declaration", "-Wno-error=implicit-int",
                  "-Wno-error=int-conversion", "-Wno-error=incompatible-function-pointer-types",
                  "-S", "-emit-llvm", "-o", "-"]


def unit_ir(e, cc):
    unit = e["file"].split("/gen/src/")[-1] if "/gen/src/" in e["file"] else os.path.relpath(e["file"], ROOT)
    p = subprocess.run(command(e, cc), cwd=e["directory"], capture_output=True, text=True, errors="replace")
    if p.returncode:
        first = next((l for l in p.stderr.splitlines() if "error" in l), p.stderr[:200])
        return unit, None, first
    return unit, scan_ir(p.stdout, unit), ""


def findings(irs):
    """{(kind, function): {caller in unit}} over the units' IR."""
    defs, calls = collections.defaultdict(list), []
    for d, c in irs:
        for name, sig in d.items():
            if sig not in defs[name]:
                defs[name].append(sig)
        calls += c
    out = collections.defaultdict(set)
    for c in calls:
        kinds = [differs(c, d) for d in defs.get(c[0], ())]
        if kinds and all(kinds):
            for k in kinds[0]:
                out[(k, c[0])].add("%s in %s" % (c[4], os.path.basename(c[5])))
    return out


def allowed():
    out = set()
    if os.path.exists(ALLOW):
        with open(ALLOW, encoding="utf-8") as f:
            for line in f:
                line = line.split("#", 1)[0].strip()
                if line:
                    out.add(tuple(line.split()))
    return out


SELF_CALLEE = """
void gives_nothing(void) { extern int g; g = 1; }
float gives_float(void) { return 1.0f; }
unsigned char gives_byte(int a) { return (unsigned char)a; }
int takes_two(int a, char *b) { return a + (b != 0); }
int takes_float(float a) { return a > 0; }
int takes_int(int a) { return a; }
int takes_short(short a) { return a; }
int variadic(char *f, ...) { return f != 0; }
int g;
"""
SELF_CALLER = """
int gives_nothing(void);
int gives_float(void);
int gives_byte(int a);
int takes_two(int a);
int takes_float(int a);
int takes_int(short a);
int takes_short(int a);
int variadic(char *f, ...);
int out[16];
void bad(void)
{
    out[0] = gives_nothing();
    out[1] = gives_float();
    out[2] = gives_byte(1);
    takes_two(3);
    takes_float(4);
    takes_int((short)out[5]);
}
void good(void)
{
    gives_nothing();
    gives_float();
    gives_byte(1);
    out[6] = takes_short(7);
    out[7] = variadic("%d", 1, 2.0);
}
"""
SELF_WANT = {("void-result", "gives_nothing"), ("result-kind", "gives_float"), ("short-result", "gives_byte"),
             ("missing-args", "takes_two"), ("arg-kind", "takes_float"), ("short-arg", "takes_int")}


def self_test(cc):
    """Two small units with one of each kind, and calls that are fine."""
    with tempfile.TemporaryDirectory() as tmp:
        irs = []
        for name, text in (("callee.c", SELF_CALLEE), ("caller.c", SELF_CALLER)):
            path = os.path.join(tmp, name)
            with open(path, "w", encoding="utf-8") as f:
                f.write(text)
            unit, ir, err = unit_ir({"command": "%s -c %s" % (cc or "cc", shlex.quote(path)), "directory": tmp,
                                     "file": path}, cc)
            if ir is None:
                print("proto_check: self-test: %s doesn't compile: %s" % (name, err))
                return 1
            irs.append(ir)
    found = findings(irs)
    got, callers = set(found), {c for v in found.values() for c in v}
    if got != SELF_WANT or callers != {"bad in caller.c"}:
        print("proto_check: self-test FAILED: missing %s, extra %s, callers %s"
              % (sorted(SELF_WANT - got), sorted(got - SELF_WANT), sorted(callers)))
        return 1
    print("proto_check: self-test passed (%d kinds found, none in the good calls)" % len(got))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--build", help="a game build folder (GDL_GAME_C, Ninja)")
    ap.add_argument("--cc", help="the clang to use (default: the build's compiler)")
    ap.add_argument("--list", action="store_true", help="print every finding with its callers")
    ap.add_argument("--self-test", action="store_true", help="check the check on two small units")
    a = ap.parse_args()
    if a.self_test or not a.build:
        rc = self_test(a.cc)
        if rc or not a.build:
            return rc
    build = os.path.abspath(a.build)
    p = subprocess.run(["ninja", "-C", build, "-t", "compdb"], capture_output=True, text=True)
    if p.returncode:
        sys.exit("proto_check: ninja -t compdb failed in %s: %s" % (build, p.stderr.strip()))
    es = [e for e in json.loads(p.stdout)
          if e["file"].endswith((".c", ".cpp", ".cc")) and ("/gen/src/" in e["file"] or "/src/" in e["file"])
          and "/tests/" not in e["file"] and "/_deps/" not in e["file"]
          # datarun's units: tables of the disc's values and their fillers.
          and not re.search(r"/gen/src/(?:r?data|bss)/", e["file"])]
    if not any("/gen/src/code/" in e["file"] for e in es):
        sys.exit("proto_check: no game units in %s's compile database" % a.build)
    seen, todo = set(), []
    for e in es:
        if e["file"] not in seen:
            seen.add(e["file"])
            todo.append(e)
    irs, broken = [], []
    with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
        for unit, ir, err in pool.map(lambda e: unit_ir(e, a.cc), todo):
            if ir is None:
                broken.append((unit, err))
            else:
                irs.append(ir)
    found = findings(irs)
    allow = allowed()
    new = sorted(k for k in found if k not in allow)
    if a.list:
        for k in sorted(found):
            print("%s %s%s  (%s)" % (k + ("" if k in new else "  [allowed]", ", ".join(sorted(found[k])[:6]))))
    calls = sum(len(c) for _, c in irs)
    print("proto_check: %d units, %d calls, %d findings, %d allowed" % (len(irs), calls, len(found),
                                                                       len(found) - len(new)))
    for unit, err in broken:
        print("FAIL %s doesn't compile: %s" % (unit, err))
    for k in sorted(allow):
        if k not in found:
            print("note: %s %s is on proto_allow.txt but no longer occurs: take it off" % k)
    for k in new:
        print("FAIL %s %s: %s" % (k + (", ".join(sorted(found[k])[:4]),)))
    blind = bool(allow) and not allow & set(found)
    if blind:
        print("FAIL found none of the %d calls on proto_allow.txt: is it checking anything?" % len(allow))
    if not new and not broken and not blind:
        print("PASS")
    return 1 if new or broken or blind else 0


if __name__ == "__main__":
    sys.exit(main())
