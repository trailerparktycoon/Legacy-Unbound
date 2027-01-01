#!/usr/bin/env python3
"""No raw __SIZEOF_POINTER__ test in the game's units (issue #14's search).

gcc and clang define __SIZEOF_POINTER__ and MSVC doesn't, so a unit that
picks its 64-bit code by it compiles the 32-bit code on pc64: camera.2.c's
CopyCam copied struct CAMERA by its Xbox word offsets there, the wrong
fields on x64. A 64-bit test in the game's C goes through GDL_PTR32
(shared/gdl_int.h, which knows MSVC's _M_IX86) instead.

This reads each decomp source with patches.txt applied, as gen_game.py
does, and fails on any line left that tests __SIZEOF_POINTER__. Headers
under decomp/include are the decomp's own and may (gdl_int.h does, beside
_M_IX86). Exit 0 when there is none.

    python tools/scripts/ptr_gate_check.py [--root <worktree>]
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen_game  # noqa: E402

TEST = re.compile(rb"^\s*#\s*(?:if|elif)\b.*__SIZEOF_POINTER__")
EXTS = (".c", ".cpp", ".h", ".inc")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--root", default=os.path.dirname(os.path.dirname(HERE)))
    a = ap.parse_args()
    src = os.path.join(a.root, "decomp", "src")
    patches = {}
    for target, old, new, _line, _opt in gen_game.read_patches(os.path.join(a.root, "src", "game", "patches.txt")):
        patches.setdefault(target, []).append((old, new))
    bad = []
    for dirpath, _, names in os.walk(src):
        for n in names:
            if not n.endswith(EXTS):
                continue
            path = os.path.join(dirpath, n)
            with open(path, "rb") as f:
                text = f.read()
            if b"__SIZEOF_POINTER__" not in text:
                continue
            rel = os.path.relpath(path, os.path.join(a.root, "decomp")).replace(os.sep, "/")
            for old, new in patches.get(rel, []):
                if text.count(old) == 1:
                    text = text.replace(old, new)
            for i, line in enumerate(text.split(b"\n"), 1):
                if TEST.search(line):
                    bad.append("%s:%d: %s" % (rel, i, line.decode("utf-8", "replace").strip()))
    for b in bad:
        print("FAIL " + b)
    if bad:
        print("ptr_gate_check: %d raw __SIZEOF_POINTER__ test(s) in the game's units; MSVC doesn't define it, "
              "so pc64 takes the 32-bit side. Patch them to test GDL_PTR32 (shared/gdl_int.h)." % len(bad))
        return 1
    print("ptr_gate_check: no raw __SIZEOF_POINTER__ test in the game's units")
    return 0


if __name__ == "__main__":
    sys.exit(main())
