#!/usr/bin/env python3
"""Names that more than one split unit defines, as the port builds them.

    python tools/scripts/dupdefs.py [--port DIR] [--ref REF] [--cc GCC] [-j N] [--verbose]

The port (gdl-port) compiles every splits.txt .c/.cpp unit for aarch64 and
links them with --allow-multiple-definition (/FORCE:MULTIPLE on pc64), so
when two units define the same global, the first one linked wins. Whole-file
includes make many identical copies, which is fine. A draft or stand-in
whose body or signature differs from the real function is not: Switch run
42 called select.4.c's draft do_player_select(int) in place of select.5.c's
do_player_select(void).

This builds the units the way the port does: gdl-port's gen_game.py
transform (patches.txt, _MSC_VER -> GDL_XBOX_MSVC, the .bss widening) into
build/dupdefs/gen, then aarch64 GCC with gdl-port's port_compat.h, minus
switch_skip.txt. Each global function or data object defined in more than
one unit is compared across its copies: size, bytes and relocations
(targets by name, string literals by content). Copies that all match are
OK; copies that differ are errors. -O0 keeps inlining out of it, so a
copy's code depends only on its own body and the prototypes it sees.

gdl-port's files are read from REF (default origin/main) with git archive,
so its working tree is never touched. With no gdl-port checkout or no
devkitA64 GCC, it says so and exits 0 (tools/ci.py runs it that way).
Exit 1 when a name has different copies.
"""

import argparse
import io
import os
import re
import shutil
import struct
import subprocess
import sys
import tarfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "build", "dupdefs")
SPLITS = os.path.join(ROOT, "config", "xbox", "splits.txt")
DEFAULT_CC = r"C:\devkitPro\devkitA64\bin\aarch64-none-elf-gcc.exe" if os.name == "nt" \
    else "/opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc"
PORT_FILES = ["include", "tools/scripts", "src/game/patches.txt",
              "src/game/switch_skip.txt"]


def main_checkout():
    """The main checkout (a worktree's common dir's parent)."""
    try:
        common = subprocess.run(["git", "rev-parse", "--path-format=absolute", "--git-common-dir"],
                                cwd=ROOT, capture_output=True, text=True).stdout.strip()
        return os.path.dirname(common) if common else ROOT
    except OSError:
        return ROOT


def find_port(arg):
    for cand in [arg, os.environ.get("GDL_PORT"),
                 os.path.join(os.path.dirname(main_checkout()), "gdl-port"),
                 os.path.join(os.path.dirname(ROOT), "gdl-port")]:
        if cand and os.path.isdir(os.path.join(cand, ".git")) or \
                cand and os.path.isfile(os.path.join(cand, ".git")):
            return cand
    return None


def fetch_port(port, ref, dst):
    """gdl-port's transform, headers and lists at ref, into dst."""
    p = subprocess.run(["git", "-C", port, "archive", "--format=tar", ref] + PORT_FILES,
                       capture_output=True)
    if p.returncode:
        sys.exit("dupdefs: git archive %s in %s failed: %s" % (ref, port, p.stderr.decode().strip()))
    if os.path.isdir(dst):
        shutil.rmtree(dst)
    with tarfile.open(fileobj=io.BytesIO(p.stdout)) as t:
        for m in t.getmembers():
            if m.name.startswith("/") or ".." in m.name.split("/"):
                sys.exit("dupdefs: bad path in archive: " + m.name)
        if hasattr(tarfile, "data_filter"):
            t.extractall(dst, filter="data")
        else:
            t.extractall(dst)


def generate(portdir, gen):
    """build/gen as gen_game.py makes it, from this checkout. Patches whose
    old text this checkout lacks are skipped with a note (the port's
    patches.txt follows its pinned decomp, not this branch)."""
    sys.path.insert(0, os.path.join(portdir, "tools", "scripts"))
    import gen_game  # noqa: E402
    notes = []
    files = {}
    for tree in gen_game.TREES:
        base = os.path.join(ROOT, tree)
        for dirpath, dirnames, filenames in os.walk(base):
            for name in filenames:
                if name in gen_game.SKIP:
                    continue
                src = os.path.join(dirpath, name)
                rel = os.path.relpath(src, ROOT).replace(os.sep, "/")
                with open(src, "rb") as f:
                    files[rel] = f.read()
    # Port patches are (target, old, new, line) and, since gdl-port #187,
    # an optional flag; one that doesn't apply here is skipped either way.
    patches = gen_game.read_patches(os.path.join(portdir, "src", "game", "patches.txt"))
    for target, old, new, line, *_ in patches:
        if target not in files or files[target].count(old) != 1:
            notes.append("patches.txt:%d (%s) does not apply here; skipped" % (line, target))
            continue
        files[target] = files[target].replace(old, new)
    for rel in files:
        if rel.endswith(gen_game.SOURCE_EXTS):
            files[rel] = gen_game.MSC_VER.sub(b"GDL_XBOX_MSVC", files[rel])
    wide = gen_game.struct_typed_names(files)
    for rel in files:
        if rel.startswith(("src/bss/", "src/common/")) and rel.endswith(".c"):
            files[rel] = gen_game.widen_bss(files[rel], wide)
    for rel, data in files.items():
        dst = os.path.join(gen, rel)
        if os.path.exists(dst):
            with open(dst, "rb") as f:
                if f.read() == data:
                    continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with open(dst, "wb") as f:
            f.write(data)
    return notes


def units(portdir):
    skip = set()
    with open(os.path.join(portdir, "src", "game", "switch_skip.txt")) as f:
        for line in f:
            line = re.sub(r"\s*#.*$", "", line).strip()
            if line.startswith("src/"):
                skip.add(line)
    out, seen = [], set()
    with open(SPLITS) as f:
        for line in f:
            m = re.match(r"^(src/[^ :]+\.(?:c|cpp)):", line)
            if m and m.group(1) not in seen and m.group(1) not in skip \
                    and os.path.exists(os.path.join(ROOT, m.group(1))):
                seen.add(m.group(1))
                out.append(m.group(1))
    return out


# --- ELF64 (little-endian relocatable) --------------------------------------

SHT_SYMTAB, SHT_RELA, SHT_NOBITS = 2, 4, 8
SHF_MERGE, SHF_STRINGS = 0x10, 0x20
STT_SECTION = 3


def read_elf(path):
    """[(name, kind, bind, fingerprint)] for each defined function or object."""
    with open(path, "rb") as f:
        d = f.read()
    shoff, = struct.unpack_from("<Q", d, 0x28)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", d, 0x3A)
    secs = []
    for i in range(shnum):
        nm, typ, flags, _, off, size, link, info, _, entsize = \
            struct.unpack_from("<IIQQQQIIQQ", d, shoff + i * shentsize)
        secs.append(dict(nm=nm, type=typ, flags=flags, off=off, size=size, link=link,
                         info=info, entsize=entsize))
    shstr = secs[shstrndx]

    def cstr(base, o):
        e = d.index(b"\0", base + o)
        return d[base + o:e]

    for s in secs:
        s["name"] = cstr(shstr["off"], s["nm"]).decode("latin-1")
    symtab = next(s for s in secs if s["type"] == SHT_SYMTAB)
    strtab = secs[symtab["link"]]
    syms = []
    for i in range(symtab["size"] // 24):
        nm, info, _, shndx, value, size = struct.unpack_from("<IBBHQQ", d, symtab["off"] + i * 24)
        syms.append(dict(name=cstr(strtab["off"], nm).decode("latin-1"), bind=info >> 4,
                         type=info & 15, shndx=shndx, value=value, size=size))
    relas = {}
    for s in secs:
        if s["type"] == SHT_RELA:
            lst = relas.setdefault(s["info"], [])
            for i in range(s["size"] // 24):
                off, info, add = struct.unpack_from("<QQq", d, s["off"] + i * 24)
                lst.append((off, info & 0xFFFFFFFF, info >> 32, add))

    def target(symi, add):
        sym = syms[symi]
        if sym["type"] != STT_SECTION:
            return "%s+%d" % (sym["name"], add)
        if sym["shndx"] >= len(secs):
            return "abs+%d" % add
        ts = secs[sym["shndx"]]
        if ts["flags"] & SHF_STRINGS and ts["type"] != SHT_NOBITS:
            e = d.index(b"\0", ts["off"] + add)
            return "str:" + d[ts["off"] + add:e].decode("latin-1")
        if ts["flags"] & SHF_MERGE and ts["entsize"] and ts["type"] != SHT_NOBITS:
            return "cst:" + d[ts["off"] + add:ts["off"] + add + ts["entsize"]].hex()
        return "%s+%d" % (ts["name"], add)

    out = []
    for sym in syms:
        if sym["shndx"] == 0 or sym["shndx"] >= 0xFF00 or sym["type"] not in (1, 2):
            continue
        bind = {0: "local", 1: "global", 2: "weak"}.get(sym["bind"])
        if bind is None:
            continue
        sec = secs[sym["shndx"]]
        kind = "func" if sym["type"] == 2 else "data"
        lo, hi = sym["value"], sym["value"] + sym["size"]
        body = b"" if sec["type"] == SHT_NOBITS else d[sec["off"] + lo:sec["off"] + hi]
        rel = tuple((o - lo, t, target(si, a)) for o, t, si, a in sorted(relas.get(sym["shndx"], []))
                    if lo <= o < hi)
        fp = (kind, sym["size"], sec["type"] == SHT_NOBITS, body, rel)
        out.append((sym["name"], kind, bind, fp))
    return out


# --- compile -----------------------------------------------------------------

def compile_unit(cc, portdir, gen, objdir, rel):
    src = os.path.join(gen, rel)
    obj = os.path.join(objdir, rel + ".o")
    os.makedirs(os.path.dirname(obj), exist_ok=True)
    cpp = rel.endswith(".cpp")
    exe = cc
    if cpp:
        exe = re.sub(r"gcc(\.exe)?$", lambda m: "g++" + (m.group(1) or ""), cc)
    cmd = [exe, "-c", "-O0", "-w", "-fno-common", "-ffunction-sections", "-fdata-sections",
           "-fno-strict-aliasing", "-fwrapv",
           "-std=gnu++17" if cpp else "-std=gnu11", "-fpermissive",
           "-include", os.path.join(portdir, "include", "port_compat.h"),
           "-I", os.path.join(portdir, "include"), "-I", os.path.join(gen, "include"),
           "-o", obj, src]
    if cpp:
        cmd[1:1] = ["-fno-exceptions", "-fno-rtti"]
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode:
        first = next((l for l in p.stderr.splitlines() if "error" in l), p.stderr.strip()[:200])
        return rel, None, first
    return rel, obj, None


def def_line(rel, name):
    """Where rel (or a .c/.cpp file it includes) defines name, for the report."""
    pat = re.compile(r"^(?!\s|#|/|\*|extern\b|return\b)[^;=(]*\b%s\s*[(\[=;]" % re.escape(name))
    seen = set()

    def scan(path):
        if path in seen or not os.path.exists(path):
            return None
        seen.add(path)
        with open(path, encoding="latin-1") as f:
            lines = f.readlines()
        for i, l in enumerate(lines):
            # A definition: a function head (no ';') or an initialised object.
            if pat.match(l) and (not l.rstrip().endswith(";") or "=" in l):
                return "%s:%d" % (os.path.relpath(path, ROOT).replace(os.sep, "/"), i + 1)
        for l in lines:
            m = re.match(r'\s*#\s*include\s+"([^"]+\.(?:c|cpp|h))"', l)
            if m:
                r = scan(os.path.normpath(os.path.join(os.path.dirname(path), m.group(1))))
                if r:
                    return r
        return None

    where = scan(os.path.join(ROOT, rel))
    if not where:
        return rel
    return where if where.startswith(rel + ":") else "%s (%s)" % (rel, where)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--port", help="gdl-port checkout (default: $GDL_PORT, or ../gdl-port)")
    ap.add_argument("--ref", default="origin/main", help="gdl-port ref to read (default origin/main)")
    ap.add_argument("--cc", default=os.environ.get("GDL_A64_GCC", DEFAULT_CC))
    ap.add_argument("-j", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--verbose", action="store_true", help="also list identical duplicates")
    ap.add_argument("--shadows", action="store_true",
                    help="list file statics that differ from a global of the same name")
    a = ap.parse_args()

    port = find_port(a.port)
    if not port:
        print("dupdefs: skipped (no gdl-port checkout; pass --port or set GDL_PORT)")
        return 0
    if not shutil.which(a.cc) and not os.path.isfile(a.cc):
        print("dupdefs: skipped (no aarch64 GCC at %s; pass --cc or set GDL_A64_GCC)" % a.cc)
        return 0
    portdir = os.path.join(a.out, "port")
    gen = os.path.join(a.out, "gen")
    objdir = os.path.join(a.out, "obj")
    fetch_port(port, a.ref, portdir)
    notes = generate(portdir, gen)
    todo = units(portdir)

    failed = []
    defs = {}  # name -> [(unit, kind, bind, fp)]
    with ThreadPoolExecutor(max_workers=a.j) as ex:
        for rel, obj, err in ex.map(lambda r: compile_unit(a.cc, portdir, gen, objdir, r), todo):
            if err:
                failed.append((rel, err))
                continue
            for name, kind, bind, fp in read_elf(obj):
                defs.setdefault(name, []).append((rel, kind, bind, fp))

    def groups_of(copies):
        g = {}
        for rel, kind, bind, fp in copies:
            g.setdefault(fp, []).append(rel)
        return list(g.items())

    errors, weak, shadows, same = [], [], [], 0
    for name in sorted(defs):
        strong = [c for c in defs[name] if c[2] == "global"]
        weaks = [c for c in defs[name] if c[2] == "weak"]
        local = [c for c in defs[name] if c[2] == "local"]
        linked = strong + weaks
        if not linked:
            continue
        kind = linked[0][1]
        # The one the link keeps: the first strong copy (splits.txt order),
        # else the first weak one.
        win = (strong or weaks)[0][3]
        if len(strong) > 1 and len(groups_of(strong)) > 1:
            errors.append((name, kind, groups_of(strong)))
        elif any(c[3] != win for c in weaks):
            weak.append((name, kind, groups_of(linked)))
        elif len(linked) > 1:
            same += 1
            if a.verbose:
                print("ok    %s: %d identical copies" % (name, len(linked)))
        if any(c[3] != win for c in local):
            shadows.append((name, kind, groups_of(linked[:1] + [c for c in local if c[3] != win])))

    def show(tag, items):
        for name, kind, groups in items:
            print("%s %s (%s): %d different copies" % (tag, name, kind, len(groups)))
            for fp, rels in groups:
                print("    size %#x: %s" % (fp[1], ", ".join(def_line(r, name) for r in rels)))

    for n in notes:
        print("note: " + n)
    for rel, err in failed:
        print("note: %s does not build for aarch64 here: %s" % (rel, err))
    show("ERROR", errors)
    # A weak (inline or template) copy that differs: the strong one wins the
    # GNU link, but it is still a one-definition break worth a look.
    show("warn ", weak)
    if a.shadows:
        # A file static that differs from the global of the same name: the
        # unit's own callers get the static. Fine for an unrelated static of
        # the same name; a stand-in left unguarded otherwise.
        show("static", shadows)
    print("dupdefs: %d units, %d names with identical copies, %d with different copies, "
          "%d weak mismatches, %d differing statics%s"
          % (len(todo) - len(failed), same, len(errors), len(weak), len(shadows),
             "" if a.shadows else " (--shadows lists them)"))
    return 1 if errors else 0

if __name__ == "__main__":
    sys.exit(main())
