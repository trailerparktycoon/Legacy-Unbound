#!/usr/bin/env python3
"""The tests of a build and the programs they run, for tools/ci.py.

  ctest_list.py --build <build folder> [--config RelWithDebInfo]
  ctest_list.py --self-test
  ctest_list.py --scratch <folder>    (ctest scratch_user_dir)

They are read from the CTestTestfile.cmake files: ctest itself leaves the command
out for a program that isn't built yet.

--scratch fails unless GDL_USER_DIR is that folder and it can be written: the
settings and saves ctest gives every test in place of the player's
(CMakeLists.txt, "Every test's settings and saves").
"""
import argparse
import os
import re
import shutil
import sys
import tempfile

CONFIGS = ("Debug", "Release", "MinSizeRel", "RelWithDebInfo")


def ctest_programs(build, config):
    """{test name: [the build's programs its command names]}."""
    build = os.path.abspath(build)
    tests, folders = {}, [build]
    while folders:
        d = folders.pop()
        try:
            with open(os.path.join(d, "CTestTestfile.cmake"), encoding="utf-8", errors="replace") as f:
                text = f.read()
        except OSError:
            continue
        folders += [os.path.join(d, s) for s in re.findall(r'^\s*subdirs\("?([^")]+)"?\)', text, re.M)
                    if not s.startswith("_deps")]
        for _, name, rest in re.findall(r'^\s*add_test\(\[(=*)\[(.*?)\]\1\] (.*)\)\s*$', text, re.M):
            if rest == "NOT_AVAILABLE":
                continue
            words = [w.replace("\\\\", "/").replace("\\", "/") for w in re.findall(r'"((?:[^"\\]|\\.)*)"', rest)]
            mine = []
            for p in map(os.path.normpath, words):
                if not os.path.normcase(p).startswith(os.path.normcase(build) + os.sep):
                    continue
                if p.lower().endswith(".exe") or (os.name != "nt" and os.path.isfile(p) and os.access(p, os.X_OK)):
                    folder = os.path.basename(os.path.dirname(p))
                    if folder in CONFIGS and folder != config:
                        mine = None  # another configuration's line
                        break
                    mine.append(p)
            if mine is not None:
                tests.setdefault(name, mine)
    return tests


def scratch(want):
    got = os.environ.get("GDL_USER_DIR", "")
    if os.path.normcase(os.path.abspath(got or "?")) != os.path.normcase(os.path.abspath(want)):
        print("FAIL: GDL_USER_DIR is %r in a test, not the scratch folder" % got)
        return 1
    p = os.path.join(got, "scratch-check")
    with open(p, "w") as f:
        f.write("ok")
    os.remove(p)
    print("scratch user dir: PASS")
    return 0


def self_test():
    top = tempfile.mkdtemp(prefix="gdl-ctest-list-")
    try:
        b = os.path.join(top, "build")
        os.makedirs(os.path.join(b, "sub"))
        q = b.replace("\\", "/")
        with open(os.path.join(b, "CTestTestfile.cmake"), "w") as f:
            f.write('if(CTEST_CONFIGURATION_TYPE MATCHES "^([Dd])$")\n'
                    '  add_test([=[one]=] "%s/Debug/one.exe")\n'
                    '  add_test([=[one]=] "%s/RelWithDebInfo/one.exe" "%s/work")\nelse()\n'
                    '  add_test([=[one]=] NOT_AVAILABLE)\nendif()\nsubdirs("sub")\nsubdirs("_deps/x")\n' % (q, q, q))
        with open(os.path.join(b, "sub", "CTestTestfile.cmake"), "w") as f:
            f.write('add_test([=[two words]=] "C:/python.exe" "x.py" "%s/sub/RelWithDebInfo/two.exe")\n'
                    'add_test([=[script]=] "C:/python.exe" "x.py")\n' % q)
        got = {k: [os.path.basename(p) for p in v] for k, v in ctest_programs(b, "RelWithDebInfo").items()}
        assert got == {"one": ["one.exe"], "two words": ["two.exe"], "script": []}, got
        was = os.environ.get("GDL_USER_DIR")
        try:
            os.environ["GDL_USER_DIR"] = b
            assert scratch(b) == 0 and scratch(top) == 1
            os.environ["GDL_USER_DIR"] = ""
            assert scratch(b) == 1
        finally:
            if was is None:
                del os.environ["GDL_USER_DIR"]
            else:
                os.environ["GDL_USER_DIR"] = was
    finally:
        shutil.rmtree(top, ignore_errors=True)
    print("ctest_list self-test: PASS")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--build")
    ap.add_argument("--config", default="RelWithDebInfo")
    ap.add_argument("--scratch")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if a.scratch:
        return scratch(a.scratch)
    if not a.build:
        ap.error("--build, --scratch or --self-test")
    for name, programs in sorted(ctest_programs(a.build, a.config).items()):
        print(name, *programs)
    return 0


if __name__ == "__main__":
    sys.exit(main())
