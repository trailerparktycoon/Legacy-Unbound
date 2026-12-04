#!/usr/bin/env python3
"""Copy the decomp's source into build/gen and transform it there.

    python3 tools/scripts/gen_game.py [--out build/gen] [--check]

The decomp is never edited: decomp/ is only read. Its src/ and include/
trees are copied to <out>/src and <out>/include, then the port's patches
from src/game/patches.txt are applied to the copies. A file is rewritten
only when its content changes, so rebuilds stay incremental, and files the
decomp no longer has are removed from <out>. --check writes nothing and
exits 1 if <out> is out of date.

The data units (src/data, src/rdata) a public copy of the decomp leaves
out are made from the player's files (docs/data-at-runtime.md): src/data
from the recipes and default.xbe (the decomp's datagen.py), src/rdata from
the decomp's own build/xbox/gen if it has them, else rdataunit.py --gen
(default.xbe, the DIA2Dump dumps of shell3D.pdb, relocs.txt and cl). With
--data-at-runtime every data unit is written without its values, which
src/game/datarun.c fills from the XBE at start-up; either way each unit
gets a fill function (tools/scripts/datarun.py) and --datarun-table names
the file that lists them.

patches.txt holds blocks like this, applied in order:

    @@ src/game/player.c
    <<<
    exact text in the decomp copy
    ===
    replacement text
    >>>

The old text must occur exactly once in the file, or the generator fails:
a patch that silently stops applying is a bug that hides for weeks.
"@@? <path>" marks a patch to a file that some copies of the decomp leave
out (the public release has no WMV player): when the file is missing the
patch is skipped; when it is there, the same rule holds.
"""

import argparse
import hashlib
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from decomp_dir import decomp_dir  # GDL_DECOMP_DIR, else decomp/
DECOMP = decomp_dir()
TREES = ("src", "include")
PATCHES = os.path.join(ROOT, "src", "game", "patches.txt")
# The public tree's src/rdata units without their values (export.py writes
# them; docs/data-at-runtime.md): a runtime build takes them from here.
DATARUN = os.path.join(ROOT, "datarun")
MANIFEST = "manifest.txt"
SKIP = (".gitkeep",)


def fail(msg):
    sys.exit("gen_game: " + msg)


def inside(path, parent):
    path, parent = os.path.realpath(path), os.path.realpath(parent)
    return path == parent or path.startswith(parent + os.sep)


def read_patches(path):
    """[(relative path, old bytes, new bytes, line, optional)] from patches.txt."""
    if not os.path.exists(path):
        return []
    with open(path, "rb") as f:
        lines = f.read().split(b"\n")
    out, i = [], 0
    while i < len(lines):
        line = lines[i].rstrip(b"\r")
        if not line.strip() or line.startswith(b"#"):
            i += 1
            continue
        optional = line.startswith(b"@@? ")
        if not optional and not line.startswith(b"@@ "):
            fail("%s:%d: expected '@@ <path>' or '@@? <path>'" % (path, i + 1))
        target = line[4 if optional else 3:].strip().decode("utf-8")
        start = i + 1
        if lines[i + 1].rstrip(b"\r") != b"<<<":
            fail("%s:%d: expected '<<<'" % (path, i + 2))
        i += 2
        old, new = [], []
        cur = old
        while i < len(lines) and lines[i].rstrip(b"\r") != b">>>":
            if lines[i].rstrip(b"\r") == b"===" and cur is old:
                cur = new
            else:
                cur.append(lines[i])
            i += 1
        if i == len(lines) or cur is old:
            fail("%s:%d: unterminated patch" % (path, start))
        out.append((target, b"\n".join(old), b"\n".join(new), start, optional))
        i += 1
    return out


DATA_UNIT = re.compile(r"(?m)^(src/(?:r?data)/[^ :]+\.c):")


def splits_data_units(decomp):
    """The src/data and src/rdata units the decomp's splits.txt names."""
    path = os.path.join(decomp, "config", "xbox", "splits.txt")
    if not os.path.exists(path):
        return []
    with open(path, encoding="utf-8") as f:
        return sorted(set(DATA_UNIT.findall(f.read())))


def main_checkout():
    """The port's main working tree (worktrees share its assets/), or ROOT."""
    try:
        common = subprocess.check_output(["git", "rev-parse", "--path-format=absolute",
                                          "--git-common-dir"], cwd=ROOT, text=True,
                                         stderr=subprocess.DEVNULL).strip().splitlines()[-1]
        if os.name == "nt" and len(common) > 2 and common[0] == "/" and common[2] == "/":
            common = f"{common[1]}:{common[2:]}"
        return os.path.dirname(common)
    except (OSError, subprocess.CalledProcessError, IndexError):
        return ROOT


def find_xbe(decomp, arg):
    """The player's default.xbe, the one the decomp was made from: --xbe,
    GDL_XBE, the decomp's orig/xbox, the port's assets/disc (here or in the
    main checkout), or a gdl-decomp checkout beside the port's."""
    main = main_checkout()
    cands = [arg, os.environ.get("GDL_XBE"), os.path.join(decomp, "orig", "xbox", "default.xbe")]
    for base in (ROOT, main):
        cands.append(os.path.join(base, "assets", "disc", "default.xbe"))
    cands.append(os.path.join(os.path.dirname(main), "gdl-decomp", "orig", "xbox", "default.xbe"))
    want = None
    sha = os.path.join(decomp, "config", "xbox", "default.sha1")
    if os.path.exists(sha):
        with open(sha) as f:
            want = f.read().split()[0].lower()
    for c in cands:
        if c and os.path.isfile(c):
            with open(c, "rb") as f:
                if want is None or hashlib.sha1(f.read()).hexdigest() == want:
                    return os.path.abspath(c)
    return None


def decomp_tools(decomp):
    for p in (decomp, os.path.join(decomp, "tools", "scripts")):
        if p not in sys.path:
            sys.path.insert(0, p)


def gen_rdata(decomp, units, cache, xbe_arg):
    """{unit: bytes} for src/rdata units the decomp lacks: its build's
    build/xbox/gen, else rdataunit.py --gen into cache."""
    out, todo = {}, []
    for u in units:
        p = os.path.join(decomp, "build", "xbox", "gen", u)
        if os.path.isfile(p):
            with open(p, "rb") as f:
                out[u] = f.read()
        else:
            todo.append(u)
    if not todo:
        return out
    key = hashlib.sha1()
    for f in ("config/xbox/splits.txt", "config/xbox/symbols.txt", "tools/scripts/rdataunit.py"):
        with open(os.path.join(decomp, f), "rb") as fh:
            key.update(fh.read())
    key = key.hexdigest()
    stamp = os.path.join(cache, "rdata.key")
    fresh = os.path.exists(stamp) and open(stamp).read() == key and \
        all(os.path.isfile(os.path.join(cache, u)) for u in todo)
    if not fresh:
        xbe = find_xbe(decomp, xbe_arg)
        if not xbe:
            fail("src/rdata units are missing and there is no default.xbe to make them "
                 "(set GDL_XBE; docs/data-at-runtime.md)")
        main = main_checkout()
        dia = os.environ.get("GDL_DIA_DIR") or next(
            (d for d in (os.path.join(decomp, "analysis", "pdb", "dia"),
                         os.path.join(os.path.dirname(main), "gdl-decomp", "analysis", "pdb", "dia"))
             if os.path.isdir(d)), None)
        relocs = os.environ.get("GDL_RELOCS") or os.path.join(decomp, "build", "xbox", "relocs.txt")
        if not dia or not os.path.isfile(relocs):
            fail("src/rdata units are missing: build the decomp (its configure makes them in "
                 "build/xbox/gen), or set GDL_DIA_DIR and GDL_RELOCS for rdataunit.py --gen "
                 "(docs/data-at-runtime.md)")
        cmd = [sys.executable, os.path.join(decomp, "tools", "scripts", "rdataunit.py"), "--gen",
               cache, "--xbe", xbe, "--dia", dia, "--relocs", relocs]
        # cl 7.0: GDL_CL, else the decomp's tools/, else a gdl-decomp
        # checkout's beside the port's.
        cl = os.environ.get("GDL_CL") or next(
            (c for c in (os.path.join(b, "tools", "msvc7.0", "Bin", "CL.EXE")
                         for b in (decomp, os.path.join(os.path.dirname(main), "gdl-decomp")))
             if os.path.isfile(c)), None)
        if not cl:
            fail("src/rdata units are missing and rdataunit.py --gen needs cl 7.0 (set GDL_CL)")
        cmd += ["--cl", cl]
        if subprocess.run(cmd).returncode:
            fail("rdataunit.py --gen failed")
        with open(stamp, "w") as f:
            f.write(key)
    for u in todo:
        p = os.path.join(cache, u)
        if not os.path.isfile(p):
            fail(f"rdataunit.py --gen made no {u}")
        with open(p, "rb") as f:
            out[u] = f.read()
    return out


def data_units(decomp, files, runtime, xbe_arg, cache):
    """Adds the src/data and src/rdata units files lacks, converts every
    data unit for the run-time fill or adds its fill function
    (datarun.py), and returns the units that have one."""
    import datarun
    units = splits_data_units(decomp)
    if not units:
        return []
    recipes = os.path.join(decomp, "config", "xbox", "data_recipes")
    missing = [u for u in units if u not in files]
    decomp_tools(decomp)
    if any(u.startswith("src/data/") for u in missing) and not runtime:
        xbe = find_xbe(decomp, xbe_arg)
        if not xbe:
            fail("src/data units are missing and there is no default.xbe to make them from "
                 "the recipes (set GDL_XBE; docs/data-at-runtime.md)")
        import datagen
        img = datagen.Image(xbe)
        for u in missing:
            if u.startswith("src/data/"):
                r = datagen.recipe_path(u)
                if not os.path.isfile(r):
                    fail(f"no {u} in the decomp and no recipe for it")
                files[u] = datagen.generate(datagen.read_text(r), img).encode("latin-1")
    # Already converted for the run-time fill: used as they are.
    ready = {}
    for u in missing:
        p = os.path.join(DATARUN, *u.split("/"))
        if u.startswith("src/rdata/") and os.path.isfile(p):
            if not runtime:
                fail(f"{u} is in the decomp only without its values (datarun/): configure "
                     "with -DGDL_DATA_AT_RUNTIME=ON (docs/data-at-runtime.md)")
            with open(p, "rb") as f:
                ready[u] = f.read()
    files.update(gen_rdata(decomp, [u for u in missing
                                    if u.startswith("src/rdata/") and u not in ready],
                           cache, xbe_arg))
    symbols = datarun.read_symbols(os.path.join(decomp, "config", "xbox", "symbols.txt"))
    include = os.path.join(decomp, "include")
    done = []
    for u in units:
        if u in ready:
            files[u] = ready[u]
            done.append(u)
            continue
        recipe = os.path.join(recipes, u[len("src/data/"):] + ".in")
        try:
            if u.startswith("src/data/"):
                if not os.path.isfile(recipe):
                    if runtime:
                        fail(f"{u}: no recipe, so no values to leave out")
                    continue
                with open(recipe, encoding="latin-1", newline="") as f:
                    text, _ = datarun.convert(f.read(), u, include)
            else:
                text, _ = datarun.convert(files[u].decode("latin-1"), u, include, symbols,
                                          recipe=False)
        except datarun.DataRunError as e:
            fail(f"datarun: {e}")
        if runtime:
            files[u] = text.encode("latin-1")
        else:
            # The unit as it is, and the same fill function: GDL_DATA_VERIFY
            # checks every row against what the compiler made of the value.
            fn = text[text.index("\nGDL_DATARUN_FN("):]
            files[u] = (b'#include "gdl_datarun.h"\n' + files[u].rstrip(b"\r\n") + b"\n"
                        + fn.encode("latin-1"))
        done.append(u)
    files["include/gdl_datarun.h"] = datarun.HEADER_C.encode("latin-1")
    return done


def generate(decomp, patches, runtime=False, xbe=None, cache=None):
    """({relative path: bytes} for every generated file, the data units with
    a fill function)."""
    files = {}
    for tree in TREES:
        base = os.path.join(decomp, tree)
        for dirpath, dirnames, filenames in os.walk(base):
            dirnames.sort()
            for name in sorted(filenames):
                if name in SKIP:
                    continue
                src = os.path.join(dirpath, name)
                rel = os.path.relpath(src, decomp).replace(os.sep, "/")
                with open(src, "rb") as f:
                    files[rel] = f.read()
    filled = data_units(decomp, files, runtime, xbe, cache or os.path.join(ROOT, "build", "gen-rdata"))
    for target, old, new, line, optional in read_patches(patches):
        if target.startswith(("src/data/", "src/rdata/")):
            fail("patches.txt:%d: %s is a data unit, made from a recipe or the XBE "
                 "(change the decomp)" % (line, target))
        if target not in files:
            if optional:
                continue
            fail("patches.txt:%d: no %s in the decomp" % (line, target))
        n = files[target].count(old)
        if n != 1:
            fail("patches.txt:%d: old text found %d times in %s (want 1)" % (line, n, target))
        files[target] = files[target].replace(old, new)
    for rel in files:
        if rel.endswith(SOURCE_EXTS):
            files[rel] = MSC_VER.sub(b"GDL_XBOX_MSVC", files[rel])
    wide = struct_typed_names(files)
    for rel in files:
        if rel.startswith(("src/bss/", "src/common/")) and rel.endswith(".c"):
            files[rel] = widen_bss(files[rel], wide)
    return files, filled


# The decomp's _MSC_VER checks mean the Xbox's own compiler: the matching
# build's static copies and folded bodies. Every copy says GDL_XBOX_MSVC
# instead (after the patches), which include/port_compat.h defines only for
# 32-bit x86 MSVC, so the 64-bit MSVC game build (docs/pc64.md) takes the
# same branches as GCC on the Switch.
MSC_VER = re.compile(rb"\b_MSC_VER\b")
SOURCE_EXTS = (".c", ".cpp", ".h", ".hpp", ".inc")

# The bss units define uninitialised globals as integer arrays of the Xbox
# size (unsigned int PolyInstanceList[0x480] for polyinst[0x80]). Where the
# code declares a struct or typedef type, it can hold pointers and be bigger
# with 8-byte pointers, and the code writes it at that size: hardware run
# 14's memset of PolyInstanceList ran onto MBNodeHead. src/common's
# zero-initialised arrays (players, enemies, game_timers, MB_tex_shift_tex)
# are the same case, as unsigned char[bytes]. Those arrays get
# sizeof(void *) / 4 times their length: the same on the 32-bit builds,
# twice on 64-bit, which covers any struct whose pointers widened. Arrays
# the code declares as integers keep their size (and their declarations).
BSS_ARRAY = re.compile(rb"(?m)^((?:__declspec\(align\(\d+\)\) )?(?:unsigned |signed )?(?:int|long|short|char) (\w+))\[([^\]]+)\]( = \{0\};)")
EXTERN = re.compile(rb"(?m)^[ \t]*extern\s+(?:\"C\"\s+)?([^;(){}]*);")
SCALAR_WORDS = {b"int", b"char", b"short", b"long", b"float", b"double", b"unsigned", b"signed",
                b"void", b"BYTE", b"WORD", b"DWORD", b"UINT", b"BOOL", b"__int64", b"uInt",
                b"uLong", b"uch", b"ush", b"ulg", b"size_t", b"u8", b"u16", b"u32", b"s8", b"s16",
                b"s32", b"uint8_t", b"uint16_t", b"uint32_t", b"int8_t", b"int16_t", b"int32_t"}


def struct_typed_names(files):
    """Names some .c, .cpp or .h outside src/bss and src/data declares extern
    with a struct or typedef type (not a pointer, not an integer)."""
    out = set()
    for rel, text in files.items():
        if rel.startswith(("src/bss/", "src/data/")) or not rel.endswith((".c", ".cpp", ".h")):
            continue
        for m in EXTERN.finditer(text):
            decl = re.sub(rb"/\*.*?\*/", b"", m.group(1)).split(b"=")[0]
            for one in decl.split(b","):
                mm = re.search(rb"(\**)\s*(\w+)\s*(?:\[[^\]]*\]\s*)*$", one.strip())
                if not mm or mm.group(1):
                    continue
                words = [w for w in re.findall(rb"\w+", one[:mm.start(2)])
                         if w not in (b"struct", b"union", b"const", b"volatile", b"static")]
                if words and words[-1] not in SCALAR_WORDS:
                    out.add(mm.group(2))
    return out


def widen_bss(text, wide):
    return BSS_ARRAY.sub(lambda m: m.group(1) + b"[(" + m.group(3) + b") * (sizeof(void *) / 4)]" + m.group(4)
                         if m.group(2) in wide else m.group(0), text)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "gen"))
    ap.add_argument("--decomp", default=DECOMP, help=argparse.SUPPRESS)
    ap.add_argument("--patches", default=PATCHES, help=argparse.SUPPRESS)
    ap.add_argument("--check", action="store_true", help="report stale output, write nothing")
    ap.add_argument("--data-at-runtime", action="store_true",
                    help="data units without their values, filled from the XBE at start-up")
    ap.add_argument("--datarun-table", help="write the list of data fill functions here")
    ap.add_argument("--xbe", help="default.xbe, for data units the decomp lacks")
    ap.add_argument("--rdata-cache", help="where rdataunit.py --gen writes (default build/gen-rdata)")
    args = ap.parse_args()

    if inside(args.out, args.decomp) or inside(args.out, DECOMP):
        fail("refusing to write inside decomp/: %s" % args.out)
    if not os.path.isdir(os.path.join(args.decomp, "src")):
        fail("decomp/ is empty; run git submodule update --init")

    files, filled = generate(args.decomp, args.patches, args.data_at_runtime, args.xbe,
                             args.rdata_cache)
    manifest_path = os.path.join(args.out, MANIFEST)
    old = set()
    if os.path.exists(manifest_path):
        with open(manifest_path) as f:
            old = {line.split(" ", 1)[1].rstrip("\n") for line in f if " " in line}

    stale = []
    for rel, data in sorted(files.items()):
        dst = os.path.join(args.out, rel)
        if os.path.exists(dst):
            with open(dst, "rb") as f:
                if f.read() == data:
                    continue
        stale.append(rel)
        if not args.check:
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(dst, "wb") as f:
                f.write(data)
    gone = sorted(old - set(files))
    for rel in gone:
        if not args.check and os.path.exists(os.path.join(args.out, rel)):
            os.remove(os.path.join(args.out, rel))

    if args.check:
        for rel in stale + gone:
            print("stale: " + rel)
        sys.exit(1 if stale or gone else 0)

    if args.datarun_table and not args.check:
        import datarun
        table = datarun.table_c(filled, args.data_at_runtime)
        old_table = None
        if os.path.exists(args.datarun_table):
            with open(args.datarun_table) as f:
                old_table = f.read()
        if old_table != table:
            os.makedirs(os.path.dirname(os.path.abspath(args.datarun_table)), exist_ok=True)
            with open(args.datarun_table, "w", newline="\n") as f:
                f.write(table)
    os.makedirs(args.out, exist_ok=True)
    text = "".join("%s %s\n" % (hashlib.sha1(files[r]).hexdigest(), r) for r in sorted(files))
    if not os.path.exists(manifest_path) or open(manifest_path).read() != text:
        with open(manifest_path, "w") as f:
            f.write(text)
    print("gen_game: %d files, %d written, %d removed" % (len(files), len(stale), len(gone)))


if __name__ == "__main__":
    main()
