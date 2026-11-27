#!/usr/bin/env python3
"""Write the ninja file for the Xbox build.

    python configure.py && ninja        # matching build: rebuild default.xbe, check its SHA-1
    python configure.py --non-matching && ninja -f build-nonmatching.ninja

The matching build splits the player's default.xbe into units
(config/xbox/splits.txt), emits every unit without matching source as an
object of original bytes, compiles the rest, links them in address order,
rebuilds the XBE and checks it against config/xbox/default.sha1.

The non-matching build is a stub for now: it adds /DNONMATCHING, compiles
the units listed in nonmatching.txt too, and stops at the linked PE, since
code that changes size moves everything after it.

A copy of the repo without the transcribed constants in src/rdata (a public
one leaves them out) gets them from the player's XBE: for each src/rdata
unit splits.txt names that has no file here, the build runs
`rdataunit.py --gen` after the split step (it needs the recovered
relocations, $builddir/relocs.txt) and compiles the units it writes to
$builddir/gen/src/rdata. That needs the DIA2Dump text dumps of shell3D.pdb
(c.txt, p.txt, s.txt, f.txt). Configure writes any of the six dumps
(those four, plus l.txt and dbg.txt for pdbmap.py and the port's
switch_stubs.py) that analysis/pdb/dia lacks, with tools/dia2dump/dia2dump.exe
(Windows), whenever the player's shell3D.pdb is there, unless --dia points
elsewhere or the main checkout has them. Committed units are always used as
they are.

The initialised data in src/data comes back the same way, from recipes
alone: for each src/data unit with no file here and a recipe in
config/xbox/data_recipes, the build runs `datagen.py --gen` (it reads only
the XBE) and compiles the units it writes to $builddir/gen/src/data
(docs/data.md, "Recipes").
"""

import argparse
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
import splits as sp  # noqa: E402
from xbe import Xbe  # noqa: E402

CONFIG = "config/xbox"
# Game code flags from the PDB recon: VC 7.0, no /GL, frame pointers omitted.
# The rest is a first guess to refine per unit once C is being matched.
CFLAGS = "/nologo /c /W3 /O2 /Oy /GF /Gy /Zl"
RDATA_DIR = "src/rdata/"
DATA_DIR = "src/data/"
RECIPES = os.path.join(ROOT, CONFIG, "data_recipes")
# The DIA2Dump dumps rdataunit.py reads, and the dia2dump flag of each.
RDATA_DUMPS = {"c.txt": "-c", "p.txt": "-p", "s.txt": "-s", "f.txt": "-f"}
# Every dump configure writes: those, plus the ones pdbmap.py (and the port's
# switch_stubs.py through it) reads.
DIA_DUMPS = dict(RDATA_DUMPS, **{"l.txt": "-l", "dbg.txt": "-dbg"})


def main_checkout():
    """The repo's main working tree, where orig/ lives (worktrees have none)."""
    try:
        common = subprocess.check_output(["git", "rev-parse", "--path-format=absolute",
                                          "--git-common-dir"], cwd=ROOT, text=True,
                                         stderr=subprocess.DEVNULL).strip()
        if os.name == "nt" and len(common) > 2 and common[0] == "/" and common[2] == "/":
            common = f"{common[1]}:{common[2:]}"  # MSYS git prints /c/...
        return os.path.dirname(common)
    except (OSError, subprocess.CalledProcessError):
        return ROOT


def find_orig(arg):
    if arg:
        return os.path.abspath(arg)
    for base in (ROOT, main_checkout()):
        p = os.path.join(base, "orig", "xbox", "default.xbe")
        if os.path.exists(p):
            return p
    sys.exit("configure: no orig/xbox/default.xbe here or in the main checkout; "
             "pass --xbe PATH (see orig/xbox/README.md)")


def find_dia(arg, xbe_path, pdb_arg, dia2dump_arg, need):
    """A folder with the DIA2Dump dumps of shell3D.pdb: --dia, else
    analysis/pdb/dia here or in the main checkout (whichever has all six,
    else the first with rdataunit.py's four). Any of the six it lacks are
    written there from the player's shell3D.pdb when that and dia2dump are
    at hand. need: stop if rdataunit.py's four can't be had; otherwise
    return None then."""
    has = lambda d, names: all(os.path.exists(os.path.join(d, n)) for n in names)
    cands = [os.path.abspath(arg)] if arg else [os.path.join(b, "analysis", "pdb", "dia")
                                                for b in (ROOT, main_checkout())]
    dia = (next((d for d in cands if has(d, DIA_DUMPS)), None)
           or next((d for d in cands if has(d, RDATA_DUMPS)), None) or cands[0])
    missing = [n for n in DIA_DUMPS if not os.path.exists(os.path.join(dia, n))]
    if not missing:
        return dia
    pdb = os.path.abspath(pdb_arg) if pdb_arg else os.path.join(os.path.dirname(xbe_path),
                                                                 "shell3D.pdb")
    exe = next((os.path.abspath(p) for p in
                [dia2dump_arg, os.environ.get("GDL_DIA2DUMP")] +
                [os.path.join(b, "tools", "dia2dump", "dia2dump.exe") for b in (ROOT, main_checkout())]
                if p and os.path.exists(p)), None)
    if not os.path.exists(pdb) or not exe:
        if not has(dia, RDATA_DUMPS):
            if not need:
                return None
            sys.exit("configure: src/rdata units are missing, and generating them needs the "
                     f"DIA2Dump dumps of shell3D.pdb ({', '.join(RDATA_DUMPS)}) in {dia}: "
                     + ("" if os.path.exists(pdb) else f"no {pdb} (pass --pdb); ")
                     + ("" if exe else "no tools/dia2dump/dia2dump.exe (Windows; pass --dia2dump); ")
                     + "or pass --dia DIR (docs/data.md)")
        print(f"configure: {dia} has no {', '.join(missing)} (pdbmap.py needs them), and "
              + ("dia2dump.exe" if os.path.exists(pdb) else os.path.basename(pdb))
              + " isn't here to write them")
        return dia
    os.makedirs(dia, exist_ok=True)
    for name in missing:
        out = os.path.join(dia, name)
        print(f"configure: writing {name} from {os.path.basename(pdb)}")
        with open(out + ".tmp", "wb") as f:
            subprocess.run([exe, DIA_DUMPS[name], pdb], stdout=f, check=True)
        os.replace(out + ".tmp", out)
    return dia


def vs_tool(name):
    """A Visual Studio x86 tool through vswhere, for when the VC 7.0 tools are missing."""
    vswhere = os.path.join(os.environ.get("ProgramFiles(x86)", ""), "Microsoft Visual Studio",
                           "Installer", "vswhere.exe")
    if not os.path.exists(vswhere):
        return None
    try:
        out = subprocess.check_output([vswhere, "-latest", "-products", "*", "-find",
                                       f"VC/Tools/MSVC/**/bin/Hostx64/x86/{name}"], text=True)
    except (OSError, subprocess.CalledProcessError):
        return None
    lines = out.splitlines()
    return lines[0] if lines else None


def find_tool(arg, env, local, vs_name=None):
    for p in (arg, os.environ.get(env), os.path.join(ROOT, local)):
        if p and os.path.exists(p):
            return os.path.abspath(p)
    return vs_tool(vs_name) if vs_name else None


def read_flags(path):
    """cflags.txt: `unit: flags`, extra cl flags for one unit (/GX for code
    built with exception handling)."""
    out = {}
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            for line in f:
                line = line.split("#")[0].strip()
                if line:
                    unit, _, flags = line.partition(":")
                    out[unit.strip()] = flags.strip()
    return out


def read_list(path):
    if not os.path.exists(path):
        return set()
    with open(path, encoding="utf-8") as f:
        return {l.split("#")[0].strip() for l in f if l.split("#")[0].strip()}


def ninja_path(p):
    p = os.path.relpath(p, ROOT) if os.path.isabs(p) and os.path.splitdrive(p)[0] == \
        os.path.splitdrive(ROOT)[0] else p
    return p.replace("\\", "/").replace("$", "$$").replace(" ", "$ ").replace(":", "$:")


def quote(p):
    return f'"{p}"' if " " in p else p


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--xbe", help="original default.xbe (default: orig/xbox/default.xbe)")
    ap.add_argument("--non-matching", action="store_true",
                    help="compile non-matching units with /DNONMATCHING; skips the hash check")
    ap.add_argument("--linker", help="link.exe to use (default: tools/msvc7.0/Bin/LINK.EXE)")
    ap.add_argument("--compiler", help="cl.exe to use (default: tools/msvc7.0/Bin/CL.EXE)")
    ap.add_argument("--no-relocs", action="store_true",
                    help="asm units as raw bytes, without recovered relocations (they cannot move)")
    ap.add_argument("--dia", help="DIA2Dump dumps of shell3D.pdb, for generating missing src/rdata "
                    "units and for pdbmap.py (default: analysis/pdb/dia here or in the main checkout)")
    ap.add_argument("--pdb", help="shell3D.pdb to write those dumps from (default: next to the XBE)")
    ap.add_argument("--dia2dump", help="dia2dump.exe (default: GDL_DIA2DUMP or tools/dia2dump)")
    a = ap.parse_args()

    xbe_path = find_orig(a.xbe)
    linker = find_tool(a.linker, "GDL_LINK", "tools/msvc7.0/Bin/LINK.EXE", "link.exe")
    compiler = find_tool(a.compiler, "GDL_CL", "tools/msvc7.0/Bin/CL.EXE")
    if not linker:
        sys.exit("configure: no linker; run python tools/scripts/fetch_toolchain.py")

    cfg = os.path.join(ROOT, CONFIG)
    splits_txt = os.path.join(cfg, "splits.txt")
    symbols_txt = os.path.join(cfg, "symbols.txt")
    nonmatching = read_list(os.path.join(cfg, "nonmatching.txt"))
    unit_flags = read_flags(os.path.join(cfg, "cflags.txt"))

    x = Xbe.load(xbe_path)
    units = sp.load_splits(splits_txt)
    plan = sp.plan(x, units, ROOT)
    # src/rdata units without a file here are generated from the XBE in the
    # build dir; a committed unit always wins.
    bdir = "build/xbox-nonmatching" if a.non_matching else "build/xbox"
    gen_rdata = [u for u in plan if u.name.startswith(RDATA_DIR) and u.name.endswith(".c")
                 and not u.source]
    if gen_rdata and a.no_relocs:
        print(f"configure: {len(gen_rdata)} src/rdata units are missing; with --no-relocs "
              "they stay asm")
        gen_rdata = []
    # All six dumps, written once from the player's PDB when they're missing;
    # only the rdata generator needs them to configure.
    dia = find_dia(a.dia, xbe_path, a.pdb, a.dia2dump, need=bool(gen_rdata))
    if gen_rdata:
        for u in gen_rdata:
            u.source = f"{bdir}/gen/{u.name}"
    # src/data units without a file here are generated from their recipes.
    gen_data = [u for u in plan if u.name.startswith(DATA_DIR) and u.name.endswith(".c")
                and not u.source]
    missing = [u.name for u in gen_data if not os.path.exists(
        os.path.join(RECIPES, u.name[len(DATA_DIR):] + ".in"))]
    if missing:
        sys.exit(f"configure: {len(missing)} src/data units have neither a file nor a recipe "
                 f"in {CONFIG}/data_recipes, {missing[0]} first (docs/data.md)")
    for u in gen_data:
        u.source = f"{bdir}/gen/{u.name}"
    for u in plan:
        if u.source and u.name in nonmatching and not a.non_matching:
            u.source = None  # matching build: keep the original bytes
    if any(u.source for u in plan) and not compiler:
        sys.exit("configure: units have source but there is no cl.exe; "
                 "run python tools/scripts/fetch_toolchain.py")

    ninja_file = "build-nonmatching.ninja" if a.non_matching else "build.ninja"
    os.makedirs(os.path.join(ROOT, bdir), exist_ok=True)
    objs = []
    asm_objs = []
    for u in plan:
        if u.source:
            o = f"{bdir}/src/{os.path.splitext(u.name)[0]}.obj"
        else:
            o = f"{bdir}/asm/{u.obj_name}"
            asm_objs.append(o)
        objs.append((o, u))
    with open(os.path.join(ROOT, bdir, "objs.txt"), "w") as f:
        f.write("".join(o + "\n" for o, _ in objs))
    with open(os.path.join(ROOT, bdir, "compiled.txt"), "w") as f:
        f.write("".join(u.name + "\n" for _, u in objs if u.source))

    cflags = CFLAGS + (" /DNONMATCHING" if a.non_matching else "")
    inc = " ".join(f"/I{quote(p)}" for p in [os.path.join(ROOT, "include")] +
                   ([os.path.join(os.path.dirname(os.path.dirname(compiler)), "Include")]
                    if compiler else []))
    sym_args = f"--symbols {ninja_path(symbols_txt)}" if os.path.exists(symbols_txt) else ""
    relocs_txt = os.path.join(cfg, "relocs.txt")
    cfg_inputs = [splits_txt] + [p for p in (symbols_txt, os.path.join(cfg, "nonmatching.txt"),
                                             relocs_txt, os.path.join(cfg, "cflags.txt"),
                                             os.path.join(cfg, "statics.txt"))
                                 if os.path.exists(p)]
    if a.no_relocs:
        reloc_args = "--no-relocs"
    else:
        reloc_args = f"--report {bdir}/relocs.txt" + (
            f" --relocs {ninja_path(relocs_txt)}" if os.path.exists(relocs_txt) else "")
    args = " ".join(sys.argv[1:])

    n = []
    w = n.append
    w("# Generated by configure.py; do not edit.")
    w("ninja_required_version = 1.7")
    w(f"python = {quote(sys.executable)}")
    w(f"link = {quote(linker)}")
    if compiler:
        w(f"cl = {quote(compiler)}")
    w(f"cflags = {cflags} {inc}")
    w(f"builddir = {bdir}")
    w("")
    w("rule configure")
    w(f"  command = $python configure.py {args}")
    w("  description = CONFIGURE")
    w("  generator = 1")
    w("rule split")
    w(f"  command = $python tools/scripts/split.py --xbe $in --splits {ninja_path(splits_txt)} "
      f"{sym_args} --compiled {bdir}/compiled.txt {reloc_args} --out {bdir}/asm --stamp $out")
    w("  description = SPLIT")
    w("  restat = 1")
    if gen_rdata:
        w("rule rdatagen")
        w(f"  command = $python tools/scripts/rdataunit.py --gen {bdir}/gen --xbe $in "
          f"--dia {quote(dia)} --relocs {bdir}/relocs.txt --cl $cl --stamp $out")
        w("  description = RDATAGEN")
        w("  restat = 1")
    if gen_data:
        w("rule datagen")
        w(f"  command = $python tools/scripts/datagen.py --gen {bdir}/gen --xbe $in "
          "--stamp $out $units")
        w("  description = DATAGEN")
        w("  restat = 1")
    w("rule cc")
    # cc.py runs cl, then objfix.py (drops unreferenced static COMDATs, turns
    # literal COMDATs into references to the asm .rdata copies) and moves
    # .bss into .data$zz (docs/build.md).
    # /showIncludes lines pass through cc.py; ninja reads them as the header
    # dependencies (deps = msvc) and keeps them out of the build output.
    # --text-size trims cl's padding after the unit's last function, so a
    # unit can end unaligned where the original object did.
    w("  command = $python tools/scripts/cc.py --text-size=$tsize --unit=$unit $cl $cflags "
      "/showIncludes /Fo$out $in")
    w("  description = CC $in")
    w("  deps = msvc")
    w("rule link")
    w("  command = $python tools/scripts/link.py --linker $link --objs $objs --out $out "
      f"--base {x.h['base']:#x} --first {sp.linked_sections(x)[0].vaddr:#x}")
    w("  description = LINK $out")
    w("rule mkxbe")
    w("  command = $python tools/scripts/mkxbe.py --orig $orig --pe $in --out $out $flags")
    w("  description = MKXBE $out")
    w("rule check")
    w(f"  command = $python tools/scripts/mkxbe.py --check $in --sha1 {CONFIG}/default.sha1 "
      "--stamp $out")
    w("  description = CHECK $in")
    w("")
    deps = " ".join(ninja_path(p) for p in [__file__] + cfg_inputs +
                    [os.path.join(ROOT, "tools", "scripts", f) for f in
                     ("splits.py", "xbe.py")])
    w(f"build {ninja_file}: configure | {deps}")
    split_deps = " ".join(ninja_path(p) for p in cfg_inputs +
                          [os.path.join(ROOT, "tools", "scripts", f) for f in
                           ("split.py", "splits.py", "relocs.py", "coff.py", "xbe.py")])
    report = "" if a.no_relocs else f" {bdir}/relocs.txt"
    w(f"build {bdir}/split.stamp | {' '.join(asm_objs)}{report}: split {ninja_path(xbe_path)} | {split_deps}")
    if gen_rdata:
        gen_deps = " ".join(ninja_path(p) for p in
                            [os.path.join(dia, n) for n in RDATA_DUMPS] +
                            [symbols_txt, splits_txt] +
                            [os.path.join(ROOT, "tools", "scripts", f) for f in
                             ("rdataunit.py", "dataunit.py", "bssunit.py", "cdecl.py",
                              "splits.py", "xbe.py")])
        w(f"build {bdir}/gen/rdata.stamp | {' '.join(u.source for u in gen_rdata)}: rdatagen "
          f"{ninja_path(xbe_path)} | {bdir}/relocs.txt {gen_deps}")
    if gen_data:
        recipes = [os.path.join(RECIPES, u.name[len(DATA_DIR):] + ".in") for u in gen_data]
        w(f"build {bdir}/gen/data.stamp | {' '.join(u.source for u in gen_data)}: datagen "
          f"{ninja_path(xbe_path)} | {' '.join(ninja_path(p) for p in recipes)} "
          + " ".join(ninja_path(os.path.join(ROOT, "tools", "scripts", f))
                     for f in ("datagen.py", "xbe.py")))
        w(f"  units = {' '.join(u.name for u in gen_data)}")
    for o, u in objs:
        if u.source:
            w(f"build {o}: cc {ninja_path(os.path.join(ROOT, u.source))} | "
              "tools/scripts/cc.py tools/scripts/splits.py tools/scripts/objfix.py"
              # cc.py renames references by symbols.txt (second names, lbl_ of named addresses).
              + f" {CONFIG}/symbols.txt"
              + (f" {CONFIG}/statics.txt" if os.path.exists(os.path.join(cfg, "statics.txt")) else ""))
            w(f"  unit = {u.name}")
            text = [r for r in u.ranges if r.section == ".text"]
            if len(text) == 1:
                w(f"  tsize = {text[0].end - text[0].start:#x}")
            if u.name in unit_flags:
                w(f"  cflags = {cflags} {inc} {unit_flags[u.name]}")
    exe = f"{bdir}/shell3D.exe"
    w(f"build {exe}: link {' '.join(o for o, _ in objs)} | {bdir}/split.stamp "
      "tools/scripts/link.py tools/scripts/coff.py")
    w(f"  objs = {bdir}/objs.txt")
    if a.non_matching:
        # Sections may have moved: mkxbe.py takes every address from the link.
        w(f"build {bdir}/default.xbe: mkxbe {exe} | tools/scripts/mkxbe.py tools/scripts/xbe.py "
          f"{ninja_path(xbe_path)}")
        w(f"  orig = {quote(xbe_path)}")
        w("  flags = --relayout")
        w(f"default {bdir}/default.xbe")
    else:
        w(f"build {bdir}/default.xbe: mkxbe {exe} | tools/scripts/mkxbe.py {ninja_path(xbe_path)}")
        w(f"  orig = {quote(xbe_path)}")
        w(f"build {bdir}/default.xbe.ok: check {bdir}/default.xbe | {CONFIG}/default.sha1")
        w(f"default {bdir}/default.xbe.ok")
    with open(os.path.join(ROOT, ninja_file), "w") as f:
        f.write("\n".join(n) + "\n")
    print(f"configure: {len(plan)} units ({len(asm_objs)} asm), linker {os.path.basename(linker)}, "
          f"{'non-matching' if a.non_matching else 'matching'} build in {bdir}"
          + (f"; {len(gen_rdata)} src/rdata units generated from the XBE" if gen_rdata else "")
          + (f"; {len(gen_data)} src/data units generated from recipes" if gen_data else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
