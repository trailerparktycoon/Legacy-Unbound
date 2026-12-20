#!/usr/bin/env python3
"""The Switch worklist: every function the game has, what the port has for
it, and stubs for what the Switch link still lacks.

Two steps:

    python tools/scripts/switch_stubs.py link --nm <aarch64 nm> --game libgdl_game.a \\
        --libs <port libraries...> --out build/switch/switch-stubs
        Run by the Switch build after gdl_game. Reads the archives' symbols,
        writes stubs.c (one stub per function gdl_game calls that nothing
        defines, one zeroed variable per such data symbol, and a trampoline
        to gdl_<name> for each one the platform defines under that prefix)
        and link.json. With --toolchain msvc (the 64-bit Windows game build,
        docs/pc64.md) --nm is dumpbin, the system libraries are the MSVC
        runtime's and the trampolines are MASM, in forward.asm.

    python tools/scripts/switch_stubs.py report --out <dir> [--link <dir>/link.json]
        [--boot-dir build/w32/boot] [--xbe default.xbe] [--lifted FILE] [--pdb DIR]
        Joins the link with the boot path's cut list and import table
        (plan.json, imports.txt), the decomp's symbols, splits and source
        files, and src/functional's lists. Writes switch_stubs.json, keyed by
        each function's original address, and switch_stubs.md, a summary.

Every function in symbols.txt gets an entry; nothing is left out. Fields:
name; import (the decorated name as imports.txt spells it, for cut
functions); cut (true: the boot path replaces it, the XDK and the C
runtime functions that reach the kernel; false: kept game code); binding
(lane, glue, host or stub, for cut ones); area; source and owner (lane,
matching, crt, xdk or none); status (matched C, non-matching C, C not built
for the Switch (a C++ unit, or one in src/game/switch_skip.txt), functional C,
lifted, host-bound, forwarded (a trampoline to the platform's gdl_<name>),
stubbed import, port C (defined by the port's own
code, such as src/game/fakelib_folded.c), missing); refs_xbe (references from
game code in the XBE: imports.txt's count, or a relocation count with
--xbe); refs_switch (gdl_game objects that call it) and unresolved (the
Switch link has no definition, so a stub stands in).

--lifted takes addresses (the first hex number on each line) of kept
functions a lifter turns into C; those count as covered. The stubs log
their name and address the first time they run, then stop the game
(stub_log.c), so a run on hardware gives the dynamic list.

Game files (the XBE, the PDB dumps) are only read, and everything written
goes under --out (build/, ignored by git).
"""

import argparse
import bisect
import json
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_layouts  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from decomp_dir import decomp_dir  # GDL_DECOMP_DIR, else decomp/
DECOMP = decomp_dir()
SYMBOLS = os.path.join(DECOMP, "config", "xbox", "symbols.txt")
SPLITS = os.path.join(DECOMP, "config", "xbox", "splits.txt")
NONMATCHING = os.path.join(DECOMP, "config", "xbox", "nonmatching.txt")
FUNCTIONAL = os.path.join(ROOT, "src", "functional")
SWITCH_SKIP = os.path.join(ROOT, "src", "game", "switch_skip.txt")


def read_list_lines(path):
    if not os.path.exists(path):
        return []
    with open(path, encoding="utf-8") as f:
        return [l for l in f if l.strip() and not l.lstrip().startswith("#")]

SYMBOL_LINE = re.compile(r"^\s*([^\s=]+)\s*=\s*(?:([^\s:;]+):)?(0x[0-9A-Fa-f]+);\s*//(.*)$")
XDK_AREAS = {"xapi", "xpp", "kernel", "d3d8", "d3dx8", "xgraphics", "dsound", "wmvdec"}
# The files the matching queue works (gdl-decomp tools/scripts/matching.py).
MATCH_QUEUE = {"player", "pmotion", "sfx", "select", "critter", "enemy", "camera"}


def fail(msg):
    sys.exit("switch_stubs: " + msg)


def write_if_changed(path, text):
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            if f.read() == text:
                return
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def c_name(dec):
    """The C identifier behind an MSVC name: _Foo, _Foo@8, @Foo@8 -> Foo.
    None for C++ names, whose GCC spelling differs."""
    m = re.match(r"^[_@]([A-Za-z_]\w*?)(@\d+)?$", dec)
    return m.group(1) if m else None


def load_symbols(path):
    """[{name, va, section, type, size, area}] from a symbols.txt."""
    out = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = SYMBOL_LINE.match(line)
            if not m:
                continue
            tags = dict(t.split(":", 1) for t in m.group(4).split() if ":" in t)
            out.append({"name": m.group(1), "section": m.group(2) or "", "va": int(m.group(3), 16),
                        "type": tags.get("type", ""), "size": int(tags.get("size", "0"), 16),
                        "area": tags.get("area", "")})
    return out


# ---- link: what gdl_game calls and nobody defines ----

# dumpbin /symbols: "009 00000000 SECT3  notype ()    External     | name".
DUMPBIN_SYM = re.compile(r"^[0-9A-F]{3,} ([0-9A-F]{8}) (SECT[0-9A-F]+|UNDEF|ABS)\s+\S+"
                         r"(?:\s+\(\))?\s+(External|WeakExternal)\s+\| (\S+)")


def dumpbin_symbols(dumpbin, archive):
    """nm_symbols for MSVC objects and libraries, from `dumpbin /symbols`.
    An UNDEF symbol with a value is a common (tentative) definition, which
    nm calls C."""
    p = subprocess.run([dumpbin, "/nologo", "/symbols", archive], capture_output=True, text=True,
                       errors="replace")
    if p.returncode:
        fail(f"dumpbin failed on {archive}: {(p.stderr or p.stdout).strip()[:400]}")
    out = {}
    member = os.path.basename(archive)
    for line in p.stdout.splitlines():
        if line.startswith("Archive member name at"):
            member = line.split(":", 1)[1].strip()
            continue
        m = DUMPBIN_SYM.match(line)
        if not m:
            continue
        d, u = out.setdefault(member, (set(), set()))
        value, sect, name = int(m.group(1), 16), m.group(2), m.group(4)
        if sect == "UNDEF" and not value and m.group(3) == "External":
            u.add(name)
        else:
            d.add(name)
    return out


def dumpbin_public(dumpbin, lib):
    """The names a library (import libraries too) defines, from its first
    linker member: what the MSVC runtime gives, without its objects."""
    p = subprocess.run([dumpbin, "/nologo", "/linkermember:1", lib], capture_output=True,
                       text=True, errors="replace")
    if p.returncode:
        fail(f"dumpbin failed on {lib}: {(p.stderr or p.stdout).strip()[:400]}")
    names = set()
    started = False
    for line in p.stdout.splitlines():
        if "public symbols" in line:
            started = True
            continue
        m = re.match(r"^\s+[0-9A-F]+ (\S+)$", line)
        if started and m:
            names.add(m.group(1))
    return {os.path.basename(lib): (names, set())}


def nm_symbols(nm, archive, toolchain="gnu"):
    """{member: (defined names, undefined names)} from `nm -A`."""
    if toolchain == "msvc":
        return dumpbin_symbols(nm, archive)
    p = subprocess.run([nm, "-A", archive], capture_output=True, text=True)
    if p.returncode:
        fail(f"nm failed on {archive}: {p.stderr.strip()}")
    out = {}
    for line in p.stdout.splitlines():
        # archive:member: [value] type name
        m = re.match(r"^(.*?):([^:]+):\s*(?:[0-9a-fA-F]+\s+)?([A-Za-z])\s+(\S+)$", line)
        if not m:
            continue
        d, u = out.setdefault(m.group(2), (set(), set()))
        kind, name = m.group(3), m.group(4)
        if kind == "U":
            u.add(name)
        elif kind.isupper() or kind in "vw" or (kind == "i" and toolchain in ("linux", "android")):
            # i: glibc's and bionic's IFUNCs (memcpy, strlen)
            d.add(name)
    if toolchain == "darwin":
        # Mach-O names have a leading underscore the C names don't
        # (docs/macos.md); everything below works on the C names.
        out = {m: ({darwin_name(n) for n in d}, {darwin_name(n) for n in u})
               for m, (d, u) in out.items()}
    return out


def darwin_name(n):
    return n[1:] if n.startswith("_") else n


def msvc_system_libs(dumpbin, asan=False):
    """The MSVC runtime's libraries for an x64 /MD link: the VC ones next to
    dumpbin (bin/Hostx64/x64 -> lib/x64) and the Windows SDK's UCRT, newest
    first. Windows' own DLLs (kernel32 and the rest) are left out on
    purpose: the Switch has none, so the game's calls to them get stubs or
    forwarders here too, never the real Windows function. With asan
    (/fsanitize=address), the same folder's clang_rt.asan*.lib too: the
    instrumented objects call __asan_* names, and a stub for one would win
    the /FORCE:MULTIPLE link over the runtime."""
    bin_dir = os.path.dirname(os.path.abspath(dumpbin))
    vc = os.path.normpath(os.path.join(bin_dir, "..", "..", "..", "lib", "x64"))
    out = [os.path.join(vc, n) for n in ("msvcrt.lib", "vcruntime.lib", "msvcprt.lib",
                                         "oldnames.lib", "legacy_stdio_definitions.lib")]
    if asan and os.path.isdir(vc):
        out += [os.path.join(vc, n) for n in sorted(os.listdir(vc))
                if n.startswith("clang_rt.asan") and n.endswith(".lib")]
    kits = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                        "Windows Kits", "10", "Lib")
    if os.path.isdir(kits):
        for v in sorted(os.listdir(kits), reverse=True):
            ucrt = os.path.join(kits, v, "ucrt", "x64", "ucrt.lib")
            if os.path.exists(ucrt):
                out.append(ucrt)
                break
    return [p for p in out if os.path.exists(p)]


def archives_of(path):
    """An archive, or the archives a GNU ld script in its place names
    (glibc's libm.a is GROUP ( libm-2.x.a libmvec.a ))."""
    with open(path, "rb") as f:
        head = f.read(8)
    if head == b"!<arch>\n":
        return [path]
    with open(path, errors="replace") as f:
        text = f.read(65536)
    out = []
    for w in re.findall(r"[^\s()]+\.a\b", text):
        q = w if os.path.isabs(w) else os.path.join(os.path.dirname(path), w)
        if os.path.exists(q):
            out += archives_of(q)
    return out


def linux_system_libs(cc):
    """64-bit Linux (docs/linux.md): glibc, libm, libgcc and the C++
    runtime as the host compiler finds them. What they define isn't
    stubbed, as newlib's isn't on the Switch. SDL2 and GL are the
    platform's, which the game never calls by their own names."""
    out = []
    for n in ("libc.a", "libm.a", "libpthread.a", "libstdc++.a", "libsupc++.a", "libgcc.a",
              "libgcc_eh.a"):
        try:
            p = subprocess.run([cc or "cc", "-print-file-name=" + n], capture_output=True,
                               text=True).stdout.strip()
        except OSError:
            p = ""
        if p and os.path.isabs(p) and os.path.exists(p):
            out += archives_of(p)
    # A distribution without the static archives: the shared libraries'
    # dynamic symbols say the same.
    if not any(os.path.basename(p) == "libc.a" for p in out):
        fail("linux: no libc.a from the C compiler (install the C library's static "
             "archives, libc6-dev or glibc-static)")
    return out


def android_system_libs(cc, target, sysroot):
    """Android (docs/android.md): bionic's static libc, libm and libdl,
    libc++ and the compiler's builtins from the NDK, for the target the
    build compiles for. What they define isn't stubbed. SDL2 and GLES are
    the platform's, which the game never calls by their own names."""
    base = [cc or "clang"] + (["--target=" + target] if target else []) + \
        (["--sysroot=" + sysroot] if sysroot else [])
    out = []
    for n in ("libc.a", "libm.a", "libdl.a", "libc++_static.a", "libc++abi.a", "libunwind.a"):
        try:
            p = subprocess.run(base + ["-print-file-name=" + n], capture_output=True,
                               text=True).stdout.strip()
        except OSError:
            p = ""
        if p and os.path.isabs(p) and os.path.exists(p):
            out += archives_of(p)
    try:
        p = subprocess.run(base + ["--rtlib=compiler-rt", "-print-libgcc-file-name"],
                           capture_output=True, text=True).stdout.strip()
    except OSError:
        p = ""
    if p and os.path.isabs(p) and os.path.exists(p):
        out.append(p)
    if not any(os.path.basename(p) == "libc.a" for p in out):
        fail("android: no libc.a from the NDK's clang (--cc, --cc-target, --sysroot)")
    return out


def tbd_symbols(path):
    """The names a text-based dylib stub (.tbd) exports, every document
    in it (libSystem's lists libsystem_c, _m, _pthread and the rest)."""
    with open(path, errors="replace") as f:
        text = f.read()
    out = set()
    for m in re.finditer(r"\b(?:weak-symbols|symbols|thread-local-symbols):\s*\[([^\]]*)\]", text):
        for w in m.group(1).split(","):
            w = w.strip().strip("'")
            if w:
                out.add(darwin_name(w))
    return out


def darwin_system_defs(cc):
    """arm64 macOS (docs/macos.md): what libSystem (the C library, libm,
    pthreads), libc++ and the compiler's runtime define, from the SDK's
    .tbd stubs and clang's libclang_rt.osx.a. None of it is stubbed."""
    try:
        sdk = subprocess.run(["xcrun", "--show-sdk-path"], capture_output=True,
                             text=True).stdout.strip()
    except OSError:
        sdk = ""
    if not sdk or not os.path.isdir(sdk):
        fail("darwin: no macOS SDK (xcrun --show-sdk-path; install the Command Line Tools)")
    out = set()
    for n in ("libSystem.B.tbd", "libc++.1.tbd", "libc++abi.tbd"):
        p = os.path.join(sdk, "usr", "lib", n)
        if os.path.exists(p):
            out |= tbd_symbols(p)
    if "sprintf" not in out:
        fail(f"darwin: no C library names in {sdk}/usr/lib/libSystem.B.tbd")
    return out


def darwin_system_libs(cc):
    """clang's own runtime archive (libclang_rt.osx.a: __udivti3 and the
    like), read as an archive."""
    try:
        p = subprocess.run([cc or "cc", "-print-file-name=libclang_rt.osx.a"], capture_output=True,
                           text=True).stdout.strip()
    except OSError:
        p = ""
    if p and os.path.isabs(p) and os.path.exists(p):
        return [p]
    rt = subprocess.run([cc or "cc", "-print-resource-dir"], capture_output=True,
                        text=True).stdout.strip()
    q = os.path.join(rt, "lib", "darwin", "libclang_rt.osx.a")
    return [q] if os.path.exists(q) else []


def system_libs(nm, toolchain="gnu", asan=False, cc=None, cc_target=None, sysroot=None):
    """The Switch toolchain's own archives, found from nm's folder
    (devkitA64/bin): newlib, libgcc, libnx and the switch-sdl2/Mesa
    portlibs. What they define isn't stubbed."""
    if toolchain == "msvc":
        return msvc_system_libs(nm, asan)
    if toolchain == "linux":
        return linux_system_libs(cc)
    if toolchain == "android":
        return android_system_libs(cc, cc_target, sysroot)
    if toolchain == "darwin":
        return darwin_system_libs(cc)
    bin_dir = os.path.dirname(os.path.abspath(msys_to_host(nm)))
    a64 = os.path.dirname(bin_dir)
    dkp = os.path.dirname(a64)
    out = []
    # The C++ runtime too: the game's .cpp units use operator new and delete,
    # and a stub for one would also take Mesa's (hardware run 7 crashed in
    # the GL start-up on a stubbed operator new[] returning NULL).
    for d in (os.path.join(a64, "aarch64-none-elf", "lib", "pic"),):
        out += [os.path.join(d, n) for n in ("libc.a", "libm.a", "libpthread.a", "libsysbase.a",
                                             "libstdc++.a", "libsupc++.a")]
    gcc = os.path.join(a64, "lib", "gcc", "aarch64-none-elf")
    if os.path.isdir(gcc):
        for v in sorted(os.listdir(gcc)):
            out.append(os.path.join(gcc, v, "pic", "libgcc.a"))
            out.append(os.path.join(gcc, v, "libgcc.a"))
    out.append(os.path.join(dkp, "libnx", "lib", "libnx.a"))
    port = os.path.join(dkp, "portlibs", "switch", "lib")
    out += [os.path.join(port, n) for n in ("libSDL2.a", "libEGL.a", "libglapi.a", "libdrm_nouveau.a")]
    return [p for p in out if os.path.exists(p)]


def msys_to_host(p):
    """/c/x and /opt/devkitpro/x as the Windows Python sees them."""
    if os.name == "nt" and p.startswith("/"):
        m = re.match(r"^/([A-Za-z])(/.*)?$", p)
        if m:
            return m.group(1).upper() + ":" + (m.group(2) or "/")
        if p.startswith("/opt/devkitpro"):
            return (os.environ.get("GDL_DEVKITPRO_WIN") or r"C:\devkitPro") + p[len("/opt/devkitpro"):]
    return p


DATA_KINDS = {"raw": 0, "ptr": 1, "ptrarray": 2, "struct": 3}
DATA_FLAGGED = 0x10     # raw, but the decomp's type says it may hold pointers
DATA_CODE, DATA_CDATA = 8, 9
EXTERN_RE = re.compile(r"(?m)^[ \t]*extern\s+([^;]*);")


DATA_OVERRIDES = os.path.join(ROOT, "src", "game", "data_overrides.txt")


def split_declarators(d):
    """'int *a, *b[4]' -> ['int *a', 'int *b[4]']: the base type with each
    top-level declarator (commas inside () or [] don't split)."""
    parts, depth, cur = [], 0, ""
    for ch in d:
        if ch in "([":
            depth += 1
        elif ch in ")]":
            depth -= 1
        if ch == "," and depth == 0:
            parts.append(cur)
            cur = ""
        else:
            cur += ch
    parts.append(cur)
    if len(parts) == 1:
        return parts
    first = parts[0]
    m = re.match(r"^(.*?)([\s*(]*\w+\s*(?:\)\s*\(.*\))?\s*(?:\[[^\]]*\]\s*)*)$", first)
    base = m.group(1) if m else ""
    return [first] + [base + " " + p.strip() for p in parts[1:]]


def read_data_overrides(path=None):
    """{name: (kind, count, fields)} from src/game/data_overrides.txt: data
    the decomp has no usable declaration for (a placeholder, or a struct the
    headers can't lay out), whose layout is known. Lines:
        name ptr | ptrarray [count] | raw
        name struct COUNT FIELD,FIELD,...
    A struct line lists the fields in order, each ptr, int, short or char,
    with xN for an array (char x8): datafill.c fills COUNT of them in the
    host layout (override_layout)."""
    out = {}
    path = path or DATA_OVERRIDES
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            for i, line in enumerate(f, 1):
                p = line.split("#")[0].split()
                if len(p) >= 2 and p[1] in ("ptr", "ptrarray", "raw"):
                    out[p[0]] = (p[1], int(p[2], 0) if len(p) > 2 else 0, None)
                elif len(p) in (4, 5) and p[1] == "struct":
                    override_layout(p[3], f"{path}:{i}")   # fails on a bad field list
                    out[p[0]] = ("struct", int(p[2], 0), p[3])
                    if len(p) == 5:
                        if not re.match(r"^[\w/.]+\.h:\w+$", p[4]):
                            fail(f"{path}:{i}: the check is header.h:Type, not {p[4]}")
                        OVERRIDE_CHECKS["ovr_" + p[0]] = p[4]
                elif len(p) == 4 and p[1] == "bss":
                    # name bss COUNT header.h:Type: .bss (zero in the XBE), so
                    # no layout to convert, but the stub must hold COUNT host
                    # Types; datafill_checks.cpp asserts it.
                    if not re.match(r"^[\w/.]+\.h:\w+$", p[3]):
                        fail(f"{path}:{i}: the type is header.h:Type, not {p[3]}")
                    out[p[0]] = ("raw", 0, None)
                    BSS_SIZE_CHECKS[p[0]] = (int(p[2], 0), p[3])
                elif p:
                    fail(f"{path}:{i}: can't read {line.strip()}")
    return out


OVERRIDE_FIELDS = {"ptr": (4, 8), "int": (4, 4), "short": (2, 2), "char": (1, 1)}
OVERRIDE_CHECKS = {}    # "ovr_<stub>": "header.h:Type", checked in datafill_checks.cpp
BSS_SIZE_CHECKS = {}    # "<stub>": (count, "header.h:Type"): a .bss stub's room, checked there too


def split_fields(spec):
    """Top-level comma-separated items of a field list ("(a,b)" kept whole)."""
    out, depth, cur = [], 0, ""
    for ch in spec:
        depth += ch == "("
        depth -= ch == ")"
        if ch == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
        else:
            cur += ch
    out.append(cur.strip())
    return out


def override_layout(spec, where="data_overrides.txt", prefix="f"):
    """(leaves, Xbox size, host size, Xbox align, host align) for a
    data_overrides.txt field list. Items are ptr, int, short or char, with
    xN for an array (charx8), or N*(items) for an array of a nested struct,
    which keeps its own alignment (a struct holding a pointer starts on an
    8-byte boundary on the host). Each leaf is (name, xoff, xsize, hoff,
    pointer count or 0). The Xbox side aligns each field to its size (all
    are 4 bytes or less, as MSVC does), the host side too, which is
    AArch64's rule, so a pointer is 8 bytes on an 8-byte boundary there."""
    leaves, xo, ho, xa, ha = [], 0, 0, 1, 1
    for k, tok in enumerate(split_fields(spec)):
        g = re.match(r"^(\d+)\*\((.*)\)$", tok)
        m = re.match(r"^(ptr|int|short|char)(?:x(\d+))?$", tok)
        if g:
            n = int(g.group(1))
            sub, sx, sh, sxa, sha = override_layout(g.group(2), where, f"{prefix}{k}_")
            xo = (xo + sxa - 1) // sxa * sxa
            ho = (ho + sha - 1) // sha * sha
            for i in range(n):
                leaves += [(f"{nm}[{i}]", xo + i * sx + a, s, ho + i * sh + b, pc)
                           for nm, a, s, b, pc in sub]
            xo, ho = xo + n * sx, ho + n * sh
            xa, ha = max(xa, sxa), max(ha, sha)
            continue
        if not m:
            fail(f"{where}: unknown field {tok!r} (ptr, int, short or char, xN arrays, N*(...) groups)")
        xs, hs = OVERRIDE_FIELDS[m.group(1)]
        n = int(m.group(2) or 1)
        xo = (xo + xs - 1) // xs * xs
        ho = (ho + hs - 1) // hs * hs
        leaves.append((f"{prefix}{k}", xo, xs * n, ho, n if m.group(1) == "ptr" else 0))
        xo, ho = xo + xs * n, ho + hs * n
        xa, ha = max(xa, xs), max(ha, hs)
    return leaves, (xo + xa - 1) // xa * xa, (ho + ha - 1) // ha * ha, xa, ha


def file_aliases(text, names):
    """{alias: name} for one file's #define ALIAS NAME lines where NAME is
    one of names."""
    out = {}
    for m in re.finditer(r"(?m)^[ \t]*#[ \t]*define[ \t]+(\w+)[ \t]+(\w+)[ \t]*(?:/[*/].*)?$", text):
        if m.group(2) in names:
            out[m.group(1)] = m.group(2)
    return out


INT_DEF_RE = re.compile(r"(?m)^(?:static\s+)?((?:unsigned\s+|signed\s+)?(?:int|long|short|char))\s+"
                        r"(\w+)\s*((?:\[[^\]]*\]\s*)*)(?:=|;)")


def int_pointer_globals(gen):
    """Globals the generated src/bss and src/data units (after patches.txt)
    define as integers while some .c, .cpp or .h declares them as pointers:
    4 bytes where the code reads and writes 8 on aarch64 (MBNodeHead and
    pbg, hardware runs 9 and 11). [(unit, name, its type, a pointer decl)]."""
    src = os.path.join(gen, "src")
    skipped = {l.split("#")[0].strip() for l in read_list_lines(SWITCH_SKIP)}
    defs = {}
    for tree in ("bss", "data"):
        for dp, _, files in os.walk(os.path.join(src, tree)):
            for f in files:
                if f.endswith((".c", ".cpp")):
                    p = os.path.join(dp, f)
                    if os.path.relpath(p, gen).replace(os.sep, "/") in skipped:
                        continue    # not built: its names are data stubs (datafill.c)
                    with open(p, encoding="utf-8", errors="replace") as fh:
                        for m in INT_DEF_RE.finditer(fh.read()):
                            defs[m.group(2)] = (os.path.relpath(p, gen).replace(os.sep, "/"),
                                                m.group(1) + (" " + m.group(3).strip() if m.group(3) else ""))
    texts = []
    for tree in ("src", "include"):
        for dp, _, files in os.walk(os.path.join(gen, tree)):
            d = dp.replace(os.sep, "/")
            if "/src/bss" in d or "/src/data" in d:
                continue
            for f in files:
                if f.endswith((".c", ".cpp", ".h")):
                    with open(os.path.join(dp, f), encoding="utf-8", errors="replace") as fh:
                        texts.append(fh.read())
    hits = {}
    for text in texts:
        # #define aliases count only in the file that defines them: pb_objregs'
        # #define CurMode lbl_00150AC8 (a file-static int there) says nothing
        # about audio's own s_audmode *CurMode.
        alias = file_aliases(text, defs)
        for m in EXTERN_RE.finditer(text):
            d = re.sub(r"/\*.*?\*/", "", m.group(1)).split("=")[0].strip()
            d = re.sub(r'^"C"\s*', "", d)
            if d.startswith("{"):
                continue
            for one in split_declarators(d):
                mm = re.search(r"\b(\w+)\s*(\)\s*\(.*\))?\s*((?:\[[^\]]*\])*)$", one)
                if not mm:
                    continue
                name = alias.get(mm.group(1), mm.group(1))
                if name in defs and name not in hits and \
                        re.search(r"\*\s*" + re.escape(mm.group(1)) + r"\b", one):
                    hits[name] = (defs[name][0], name, defs[name][1], re.sub(r"\s+", " ", one))
    return sorted(hits.values())


def classify_data(gen, data):
    """{name: (kind, count)} for each data stub, from its extern
    declarations in the generated decomp (gen/src, gen/include):
    ptr (T *x, or a function pointer), ptrarray (T *x[N][M]: count N * M), raw
    (scalars and arrays of non-pointers), or flagged (a struct, conflicting
    declarations, or none found: copied raw and listed at start-up)."""
    decls = {n: set() for n in data}
    texts = []
    if gen and os.path.isdir(gen):
        for tree in ("src", "include"):
            for dp, _, files in os.walk(os.path.join(gen, tree)):
                for f in files:
                    # .cpp too: the engine's C++ units declare data with
                    # extern "C" (pb_obj_info, a pointer, was filled raw
                    # because only .c and .h were read; hardware run 9c).
                    if f.endswith((".c", ".cpp", ".h")):
                        with open(os.path.join(dp, f), encoding="utf-8", errors="replace") as fh:
                            texts.append(fh.read())
    # #define aliases (#define pb_obj_info lbl_0012F62C): a declaration of
    # the alias declares the stub, in the file that defines the alias.
    for text in texts:
        alias = file_aliases(text, decls)
        for m in EXTERN_RE.finditer(text):
            d = re.sub(r"/\*.*?\*/", "", m.group(1)).split("=")[0].strip()
            d = re.sub(r'^"C"\s*', "", d)   # extern "C" T *x; in the .cpp units
            if d.startswith("{"):
                continue                     # an extern "C" { block, not a declaration
            # One declaration per declarator: extern int *a, *b, c[4];
            for one in split_declarators(d):
                mm = re.search(r"\b(\w+)\s*(\)\s*\(.*\))?\s*((?:\[[^\]]*\])*)$", one)
                if not mm:
                    continue
                name = alias.get(mm.group(1), mm.group(1))
                if name in decls:
                    decls[name].add(re.sub(r"\s+", " ", one.replace(mm.group(1), name)))
    forced = read_data_overrides()
    headers = headers_for(gen) if gen and os.path.isdir(gen) else None
    out = {}
    for n, ds in decls.items():
        kinds = set()
        count = 0
        stypes = set()
        for d in ds:
            arr = re.findall(r"\[([^\]]*)\]", d)
            st = struct_type(headers, d, n)
            if st:
                kinds.add("struct")
                stypes.add((st, arr[0].strip() if arr else None))
            elif "(*" in d.replace(" ", ""):
                kinds.add("ptr")
            elif re.search(r"\*\s*" + re.escape(n) + r"\b", d):
                if arr:
                    kinds.add("ptrarray")
                    # Every dimension: T *x[4][5] is 20 pointers. The first
                    # alone gave WeapHoldFxTree 4 slots (0x50 bytes, its
                    # Xbox size); players 3 and 4's rows ran on into
                    # PlayerMissileTreeInfo, and their missiles' node flags
                    # came out as host pointer bits (docs/handoff.md).
                    if arr[0].strip():
                        try:
                            n_slots = 1
                            for dim in arr:
                                n_slots *= int(dim, 0)
                            count = max(count, n_slots)
                        except ValueError:
                            pass
                else:
                    kinds.add("ptr")
            elif re.match(r"(struct|union)\b", d) and not arr:
                kinds.add("other struct")
            else:
                kinds.add("raw")
        # A struct type the headers lay out, the only reading: filled field
        # by field into the host layout (datafill.c), count elements.
        if kinds == {"struct"} and len({t for t, _ in stypes}) == 1 and n not in forced:
            t = next(iter(stypes))[0]
            dims = {dim for _, dim in stypes}
            xsize = headers.layout(t)[3]
            count = 1
            if dims - {None}:
                try:
                    count = max(int(dim, 0) for dim in dims - {None, ""})
                except ValueError:
                    count = 0
                if not count:     # T x[] or a symbolic size: the room it has
                    count = max(1, (data[n].get("xsize") or data[n]["size"]) // xsize)
            out[n] = ("struct", count, t)
            continue
        # One clear reading, or the pointer one when declarations disagree
        # (int x in one unit, T *x in another), flagged; structs and names
        # with no declaration found are raw, flagged.
        if len(kinds) == 1 and kinds <= {"raw", "ptr", "ptrarray"}:
            k = next(iter(kinds))
        elif "ptrarray" in kinds:
            k = "ptrarray+flagged"
        elif "ptr" in kinds:
            k = "ptr+flagged"
        else:
            k = "raw+flagged"
        if k.startswith("ptrarray") and not count:
            # T *x[]: symbols.txt's size, else the room up to the next
            # symbol (which can run past the array into its strings).
            count = max(1, (data[n].get("xsize") or data[n]["size"]) // 4)
        if k.startswith("ptr") and not k.startswith("ptrarray"):
            count = 1
        if n in forced:      # src/game/data_overrides.txt
            k, c, fields = forced[n]
            if k == "struct":
                OVERRIDE_TYPES["ovr_" + n] = fields
                out[n] = ("struct", c, "ovr_" + n)
                continue
            count = c or (max(1, (data[n].get("xsize") or data[n]["size"]) // 4) if k == "ptrarray" else 1)
        out[n] = (k, count, None)
    return out


# Struct types from data_overrides.txt field lists, "ovr_<stub>": fields.
OVERRIDE_TYPES = {}


def struct_type(headers, d, n):
    """The type name in declaration d of n (T n, T n[N], struct T n) when
    it is a struct the headers can lay out (gen_layouts.Headers), else None."""
    if not headers or "*" in d or "(" in d:
        return None
    m = re.match(r"^(.*?)\b" + re.escape(n) + r"\s*(?:\[[^\]]*\]\s*)?$", d.strip())
    if not m:
        return None
    words = re.sub(r"\b(const|volatile|static|struct)\b", " ", m.group(1)).split()
    if not words or words[-1] in gen_layouts.SCALARS or re.search(r"\b(union|enum)\b", m.group(1)):
        return None
    try:
        if headers.scalar(m.group(1)):
            return None
        headers.layout(words[-1])
    except gen_layouts.LayoutError:
        return None
    return words[-1]


def datafill_table(data, defined, by_c, room, aliased=frozenset(), asm_prefix=None):
    """datafill_table.c: every game symbol the link has (functions, C data,
    data stubs) by Xbox address, for turning the XBE's 32-bit pointers into
    host ones, and which entries are stubs to fill."""
    rows = {}
    for n in sorted(defined & set(by_c)):
        s = by_c[n]
        if s["va"]:
            code = (s["type"] or "data") == "function"
            # C data with a size from the PDB covers that much: the host
            # object is only that big, and what follows it on the Xbox
            # (unnamed strings, say) isn't next to it here, so an address
            # past it goes to the image shadow. border_names' strings start
            # at announcer_interval_tab's end, and with the room up to the
            # next symbol they were read past the host array (ASan).
            # lbl_ labels' sizes are guesses, so they keep the room.
            exact = code or (s["size"] and not n.startswith("lbl_"))
            rows[n] = (s["va"], s["size"] if exact else room(s["va"], s["size"]),
                       DATA_CODE if code else DATA_CDATA, 0, None)
    for n, u in data.items():
        kind = u["kind"]
        base = kind.split("+")[0]
        k = DATA_KINDS.get(base, 0) | (DATA_FLAGGED if "flagged" in kind else 0)
        rows[n] = (u["va"], u["size"], k, u["count"], u.get("stype"))
    order = sorted(rows.items(), key=lambda kv: (kv[1][0], kv[0]))
    sha1 = ""
    p = os.path.join(DECOMP, "config", "xbox", "default.sha1")
    if os.path.exists(p):
        with open(p) as f:
            sha1 = f.read().split()[0]
    out = ["/* Generated by tools/scripts/switch_stubs.py: the game's symbols by Xbox",
           " * address, for src/game/datafill.c. Addresses and names only: the bytes",
           " * come from the player's XBE at run time. */",
           '#include "datafill.h"', '#include "layouts.h"', ""]
    # MSVC won't declare its intrinsics (floor, memchr, ...) as char[], even
    # with /Oi-, so on MSVC each C runtime name (`aliased`) gets a name of its
    # own that the linker maps onto it: the table only needs the address.
    # The game's own names stay as they are, so debuggers show them.
    # Apple clang won't either (exit, malloc, sin: "redefinition as a
    # different kind of symbol", -fno-builtin or not), so there they get
    # the same name of their own with an asm label for the real one; and
    # the NDK's clang the same, without Mach-O's underscore.
    for n, _ in order:
        if n in aliased and asm_prefix is not None:
            out.append(f'extern char gdl_ds_{n}[] __asm__("{asm_prefix}{n}");')
        elif n in aliased:
            out += [f'#pragma comment(linker, "/alternatename:gdl_ds_{n}={n}")',
                    f"extern char gdl_ds_{n}[];"]
        else:
            out.append(f"extern char {n}[];")

    def ref(n):
        return f"gdl_ds_{n}" if n in aliased else n
    out += [f"extern const GdlLayout gdl_dlayout_{t};"
            for t in sorted({r[4] for _, r in order if r[4]})]
    out += ["", "const GdlDataSym gdl_data_syms[] = {"]
    out += [f'    {{0x{va:08X}u, 0x{size:X}u, {kind}, {count}, {ref(n)}, "{n}", '
            f'{"&gdl_dlayout_" + t if t else "0"}}},'
            for n, (va, size, kind, count, t) in order]
    out += ["};", f"const unsigned gdl_data_nsyms = {len(order)};",
            f'const char gdl_data_sha1[] = "{sha1}";', ""]
    return "\n".join(out)


_HEADERS = {}


def headers_for(gen):
    if gen not in _HEADERS:
        _HEADERS[gen] = gen_layouts.Headers(os.path.join(gen, "include"))
    return _HEADERS[gen]


def gen_layouts_xsize(gen, stype):
    if stype in OVERRIDE_TYPES:
        return override_layout(OVERRIDE_TYPES[stype])[1]
    return headers_for(gen).layout(stype)[3]


def override_table(t):
    """C for gdl_dlayout_<t> from a data_overrides.txt field list: numbers
    on both sides, as there is no C type to take offsetof over."""
    leaves, xsize, hsize, _, _ = override_layout(OVERRIDE_TYPES[t])
    rows = [f"    {{\"{n}\", 0x{xo:X}, 0x{xs:X}, 0x{ho:X}, {pc or 1}, "
            f"{'GDL_FIELD_PTR' if pc else 'GDL_FIELD_RAW'}}},"
            for n, xo, xs, ho, pc in leaves]
    return "\n".join([f"static const GdlField dfields_{t}[] = {{"] + rows + ["};",
                     f"const GdlLayout gdl_dlayout_{t} = {{\"{t}\", 0x{xsize:X}, 0x{hsize:X}, "
                     f"{len(leaves)}, dfields_{t}}};", ""])


def datafill_checks(data):
    """datafill_checks.cpp: for each data_overrides.txt field list with a
    header.h:Type check, that the host size the list gives is sizeof(Type),
    so a list that has drifted from the decomp's type stops the build."""
    out = ["// Generated by tools/scripts/switch_stubs.py: data_overrides.txt field",
           "// lists against the decomp's types (datafill_layouts.c has the tables).", ""]
    checks = sorted((t, OVERRIDE_CHECKS[t]) for t in {u.get("stype") for u in data.values()}
                    if t in OVERRIDE_CHECKS)
    bss = sorted((n, BSS_SIZE_CHECKS[n]) for n in data if n in BSS_SIZE_CHECKS)
    heads = []
    for c in [c for _, c in checks] + [c for _, (_, c) in bss]:
        h = c.split(":")[0]
        if h not in heads:
            heads.append(h)
    out += [f'#include "{h}"' for h in heads] + [""]
    for t, c in checks:
        typ = c.split(":")[1]
        _, _, hsize, _, _ = override_layout(OVERRIDE_TYPES[t])
        out.append(f'static_assert(sizeof({typ}) == 0x{hsize:X}, "data_overrides.txt: '
                   f'{t[4:]}\'s field list gives 0x{hsize:X} bytes, not sizeof({typ})");')
    for n, (count, c) in bss:
        typ = c.split(":")[1]
        room = data[n]["host_size"]
        out.append(f'static_assert({count} * sizeof({typ}) <= 0x{room:X}, "data_overrides.txt: '
                   f'{n} needs {count} host {typ}s; its stub has 0x{room:X} bytes");')
    out.append(f"extern \"C\" const unsigned gdl_dlayout_checks = {len(checks) + len(bss)};")
    return "\n".join(out) + "\n"


def datafill_layouts(gen, data):
    """datafill_layouts.c: the flattened layout of each struct type a data
    stub has (gen_layouts.flat_table), offsetof from the decomp's headers
    giving the host side."""
    types = sorted({u["stype"] for u in data.values() if u.get("stype")})
    out = ["/* Generated by tools/scripts/switch_stubs.py: the struct layouts of the",
           " * data stubs datafill.c fills field by field (gen_layouts.py). */",
           "#include <stddef.h>", '#include "layouts.h"']
    body, heads = [], []
    if types:
        headers = headers_for(gen)
        for t in types:
            if t in OVERRIDE_TYPES:
                body.append(override_table(t))
                continue
            h, text, xsize = gen_layouts.flat_table(headers, t)
            if h not in heads:
                heads.append(h)
            # stubs.c sizes each struct stub for twice the Xbox size.
            tag = headers.layout(t)[1]
            body.append(text + f"_Static_assert(sizeof(struct {tag}) <= 2 * 0x{xsize:X}, "
                        f"\"{t}: over twice its Xbox size; stubs.c's room is short\");\n")
    out += [f'#include "{h}"' for h in heads] + [""] + body
    out.append(f"const unsigned gdl_dlayout_count = {len(types)};")
    return "\n".join(out) + "\n"


def aliased_stubs(data, defined, by_c):
    """Data stubs whose Xbox address falls inside another object: a symbol
    the game's C defines, or another data stub with a known size
    (symbols.txt's). [(stub, va, object, object va, object size, offset)].

    A unit that reads a field of an object through its own lbl_ extern (the
    address of the field) gets a stub, a separate zeroed copy on the
    Switch, instead of the object's field: hardware run 32 loaded a model
    the attract path never loads because LoadGauntWorldStart read
    Options.gen_active that way, and run 33 crashed in SetItem because the
    item table pointer lbl_00BAC2A8 is WorldInfo+0x68 (WorldInfo.iteminfo),
    which InitItemInfoData sets through WorldInfo."""
    spans = sorted((s["va"], s["size"], n) for n, s in by_c.items()
                   if n in defined and s["va"] and s["size"] and (s["type"] or "data") != "function")
    spans += [(u["va"], u["xsize"], n) for n, u in data.items() if u.get("va") and u.get("xsize")]
    spans.sort()
    starts = [v for v, _, _ in spans]
    out = []
    for n, u in sorted(data.items()):
        va = u.get("va")
        if not va:
            continue
        i = bisect.bisect_right(starts, va) - 1     # the last C symbol starting at or before va
        if i < 0:
            continue
        dva, dsz, d = spans[i]
        if d != n and dva <= va < dva + dsz:
            out.append((n, va, d, dva, dsz, va - dva))
    return out


# A C++ global variable's name as cl mangles it: ?name@@3 and its type.
MSVC_CXX_VAR = re.compile(r"^\?([A-Za-z_][A-Za-z_0-9]*)@@3")


def mangled_c_splits(game):
    """MSVC only: variables a C++ unit defines with C++ linkage (cl mangles
    them, ?HILITE_FRAC@@3MA) while another unit reads them by their plain C
    name (extern "C"), which no game object defines. GCC and clang don't
    mangle variables, so there the two meet; under cl the C name would get
    a zero-filled stub here, and the reader would see 0 forever (gdl-decomp
    mb_blit.6.cpp's HILITE_ statics: the menu frames' sweep was off on
    Windows only). [(name, mangled, readers)]."""
    defined, mangled, used = set(), {}, {}
    for member, (d, u) in game.items():
        defined |= d
        for n in d:
            m = MSVC_CXX_VAR.match(n)
            if m:
                mangled.setdefault(m.group(1), n)
        for n in u:
            used.setdefault(n, set()).add(member)
    return sorted((n, mangled[n], sorted(used[n])) for n in used
                  if n in mangled and n not in defined and "_" + n not in defined)


def self_test():
    fails = []
    game = {"mb_blit.6.obj": ({"?HILITE_FRAC@@3MA", "?k@@3HA", "BlitInstanceList", "?Draw@@YAXXZ"}, set()),
            "mb_blit_draw.obj": ({"DrawBlit"}, {"HILITE_FRAC", "BlitInstanceList", "Draw"}),
            "other.obj": ({"k"}, {"k"})}
    got = mangled_c_splits(game)
    if got != [("HILITE_FRAC", "?HILITE_FRAC@@3MA", ["mb_blit_draw.obj"])]:
        fails.append("split: %s" % got)
    game["mb_blit.6.obj"][0].add("HILITE_FRAC")   # extern "C": both names meet
    if mangled_c_splits(game):
        fails.append("a C-linkage definition still counted as a split")
    for f in fails:
        print("FAIL " + f)
    print("switch_stubs self-test: " + ("FAIL" if fails else "PASS"))
    return 1 if fails else 0


def cmd_link(a):
    os.makedirs(a.out, exist_ok=True)
    syms = load_symbols(SYMBOLS)
    by_c = {}
    for s in syms:
        n = c_name(s["name"])
        if n:
            by_c.setdefault(n, s)
    msvc = a.toolchain == "msvc"
    game = nm_symbols(a.nm, a.game, a.toolchain)
    # The MSVC linker makes __ImageBase itself (jump tables are relative to
    # it); a stub in its place broke every switch statement.
    defined, used = ({"__ImageBase"} if msvc else set()), {}
    if a.toolchain in ("linux", "android"):
        defined.add("_GLOBAL_OFFSET_TABLE_")   # the linker makes it
    for member, (d, u) in game.items():
        defined |= d
        for n in u:
            used.setdefault(n, set()).add(member)
    # The port owns every data_overrides.txt symbol at its host size (a
    # struct in the host layout, or a bss stub with room for COUNT host
    # types). If a gdl_game object defines one too (an Xbox-sized unit
    # such as gdl-decomp #207's src/common/lbl_00BEB238.c, unguarded), the
    # game's copy takes the name, the stub and its size check are skipped
    # silently, and the code overruns it on 64-bit.
    if msvc:
        split = mangled_c_splits(game)
        for n, mangled, readers in split:
            print(f"switch_stubs: {n} is defined only as C++ {mangled} but read by its C name in "
                  f"{', '.join(readers)}", file=sys.stderr)
        if split:
            fail(f"{len(split)} variables defined with C++ linkage and read by their C name; under cl "
                 "the readers would get a stub, not the variable: put the definitions in extern \"C\"")
    owned = set(read_data_overrides())
    clash = sorted((n, m) for m, (d, _) in game.items() for n in owned
                   if n in d or "_" + n in d)
    if clash:
        for n, m in clash:
            print(f"switch_stubs: {m} defines {n}, which data_overrides.txt has the port "
                  "own at its host size", file=sys.stderr)
        fail(f"{len(clash)} data_overrides.txt symbols defined by gdl_game objects; keep "
             "those units off 64-bit builds (an Xbox-only guard) or drop the line")
    platform = {os.path.abspath(p) for p in (a.platform or [])}
    platform_defs, side_defs, side_used = set(), set(), set()
    syslibs = system_libs(a.nm, a.toolchain, a.asan, a.cc, a.cc_target, a.sysroot)
    sys_defs = darwin_system_defs(a.cc) if a.toolchain == "darwin" else set()
    defined |= sys_defs
    for lib in (a.libs or []) + syslibs:
        if os.path.exists(lib) and os.path.abspath(lib) != os.path.abspath(a.game):
            if msvc and lib in syslibs:
                symbols = dumpbin_public(a.nm, lib)
            else:
                symbols = nm_symbols(a.nm, lib, a.toolchain)
            for d, u in symbols.values():
                defined |= d
                if lib in syslibs:
                    sys_defs |= d
                if os.path.abspath(lib) in platform:
                    platform_defs |= d
                elif lib in (a.libs or []):
                    side_defs |= d   # the port's game-side libraries (fakelib, functional C)
                    side_used |= u
    # A data symbol's room: up to the next known address, as the original
    # laid it out (zero-sized entries and lbl_ labels say no more).
    starts = sorted({s["va"] for s in syms})

    def room(va, size):
        i = bisect.bisect_right(starts, va)
        nxt = starts[i] if i < len(starts) else va + 16
        return max(size, min(nxt - va, 0x100000), 16)
    # Pointers the data units define as integers break on aarch64; a new one
    # stops the build here (src/game/patches.txt or the decomp fixes it).
    if a.gen and os.path.isdir(a.gen):
        bad = int_pointer_globals(a.gen)
        if bad:
            for unit, name, typ, decl in bad:
                print(f"switch_stubs: {unit}: {typ} {name}, but declared {decl}", file=sys.stderr)
            fail(f"{len(bad)} pointer globals defined as integers (4 bytes on aarch64); "
                 "type them as pointers in src/game/patches.txt")
    unresolved = {}
    for n, members in sorted(used.items()):
        if n in defined:
            continue
        s = by_c.get(n)
        m = re.match(r"^lbl_([0-9A-Fa-f]{8})$", n)
        if s:
            u = {"symbol": s["name"], "va": s["va"], "type": s["type"] or "data", "size": s["size"]}
        elif m:
            u = {"symbol": n, "va": int(m.group(1), 16), "type": "data", "size": 0}
        else:
            u = {"symbol": n, "va": 0, "type": "function", "size": 0}   # not in symbols.txt
        if u["type"] != "function":
            u["xsize"] = u["size"]          # symbols.txt's size, 0 if it gives none
            u["size"] = room(u["va"], u["size"])
        u["refs"] = len(members)
        unresolved[n] = u
    # The platform layer implements Windows and XDK functions under a gdl_
    # prefix (include/xdk/xapi.h: #define GetTickCount gdl_GetTickCount), so
    # the game's plain names stay unresolved. Each one the platform defines
    # gets a one-instruction trampoline instead of a stub: a tail branch
    # passes every argument and the result through unchanged, variadic
    # ones included, so no prototype has to be restated here.
    forwarded = {n: u for n, u in unresolved.items()
                 if u["type"] == "function" and "gdl_" + n in defined}
    for n in forwarded:
        del unresolved[n]
    # --override (arm64 macOS): the libraries gdl links ahead of the stubs
    # (gdl_movie_play's PlayVQMovie, the statehash library's gdl_wt_mark).
    # GNU ld takes theirs first; Apple's would take the weak stub, since one
    # stub needed loads stubs.c's object with all of them and then no name
    # is left for those libraries to supply. Their names get no stub in
    # gdl; gdl_game_link, which doesn't link them, gets a placeholder in
    # forward_check.c instead.
    overridden = {}
    over_defs = set()
    for lib in a.override or []:
        if os.path.exists(lib):
            for d, _ in nm_symbols(a.nm, lib, a.toolchain).values():
                over_defs |= d
    for n in [n for n in unresolved if n in over_defs]:
        overridden[n] = unresolved.pop(n)
    head = ["#include <stdint.h>", "#if defined(_MSC_VER)", "#include <intrin.h>",
            "#define GDL_STUB_CALLER _ReturnAddress()",
            "#define GDL_STUB_ALIGN __declspec(align(16))", "#else",
            "#define GDL_STUB_CALLER __builtin_return_address(0)",
            "#define GDL_STUB_ALIGN __attribute__((aligned(16)))", "#endif",
            # Apple's linker has no --allow-multiple-definition: the stubs
            # are weak there, so any real definition wins (docs/macos.md).
            "#if defined(__APPLE__)", "#define GDL_STUB_WEAK __attribute__((weak))", "#else",
            "#define GDL_STUB_WEAK", "#endif", "",
            "long gdl_stub_hit(const char *name, uint32_t va, const void *caller, int *seen);", ""]
    # MSVC's C++ names (?f@@YAXXZ) aren't C identifiers. Their stub gets a C
    # name and the linker maps the real one onto it with /ALTERNATENAME, which
    # applies only when nothing else defines the name, like the stub itself.
    alt_names = {}

    def c_ident(n):
        if re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", n):
            return n
        if n not in alt_names:
            alt_names[n] = f"gdl_cxx_stub_{len(alt_names)}"
        return alt_names[n]

    def alt_pragma(n):
        cn = c_ident(n)
        return [] if cn == n else [f'#pragma comment(linker, "/alternatename:{n}={cn}")']

    def stub(n, u):
        return "\n".join(alt_pragma(n) + [
            f'GDL_STUB_WEAK long {c_ident(n)}(void) {{ static int seen; return gdl_stub_hit("{u["symbol"]}", '
            f'0x{u["va"]:08X}u, GDL_STUB_CALLER, &seen); }}'])
    # Each data stub's layout, from how the decomp declares it (datafill.c
    # fills them from the player's XBE at start-up): pointers and pointer
    # arrays get 8-byte slots, everything else keeps the Xbox bytes.
    data = {n: u for n, u in unresolved.items() if u["type"] != "function"}
    aliased = aliased_stubs(data, defined, by_c)
    write_if_changed(os.path.join(a.out, "aliased_stubs.txt"),
                     "".join(f"{n} 0x{va:08X} inside {d} 0x{dva:08X}+0x{off:X} (size 0x{dsz:X})\n"
                             for n, va, d, dva, dsz, off in aliased))
    if aliased:
        print(f"switch_stubs: {len(aliased)} data stubs alias part of a symbol the game's C "
              f"defines (a separate zeroed copy on the Switch); list in aliased_stubs.txt",
              file=sys.stderr)
        for n, va, d, dva, dsz, off in aliased[:20]:
            print(f"switch_stubs:   {n} is {d}+0x{off:X}", file=sys.stderr)
        if os.environ.get("GDL_STUB_ALIAS") == "fail":
            fail("data stubs alias C-defined symbols (GDL_STUB_ALIAS=fail)")
    for n, (kind, count, stype) in classify_data(a.gen, data).items():
        u = data[n]
        u["kind"] = kind
        is_ptr = kind.startswith("ptr")
        u["count"] = count if is_ptr or kind == "struct" else 0
        if stype:
            u["stype"] = stype
        # Raw stubs get twice their Xbox size, and at least 0x800 bytes. A C
        # type with pointers in it is up to twice as big on aarch64, and the
        # game writes it at its host size (pb_global, a 0x48-byte PBGLOBAL on
        # the Xbox, is 0x90 here; hardware run 8 crashed on the neighbour it
        # overwrote). The room up to the next symbol isn't a safe bound
        # either: labels sit inside structs, and some stubs are declared
        # with a placeholder type the code casts to a bigger one
        # (pb_global_geom: 0x10 of room, overran into pb_global in run 9).
        # The fill still copies only the Xbox bytes. About 4 MB in all.
        u["host_size"] = max(16, 8 * count, u["size"]) if is_ptr else max(0x800, 2 * u["size"])
        if stype:   # count host structs, each at most twice the Xbox one (datafill_layouts.c checks)
            u["host_size"] = max(u["host_size"], 2 * count * gen_layouts_xsize(a.gen, stype))
        if n in BSS_SIZE_CHECKS:   # room for COUNT host Types (datafill_checks.cpp asserts it)
            bcount, btype = BSS_SIZE_CHECKS[n]
            try:
                bss_room = 2 * bcount * gen_layouts_xsize(a.gen, btype.split(":")[1])
            except Exception:   # gen_layouts can't lay it out; the C++ check still guards
                bss_room = bcount * 0x400
            u["host_size"] = max(u["host_size"], bss_room)
    lines = ["/* Generated by tools/scripts/switch_stubs.py: what gdl_game calls and nothing",
             " * defines. Each function stub logs once and stops the game, or returns 0",
             " * with GDL_STUBS=continue (stub_log.c). Data comes from the XBE at",
             " * start-up (datafill.c, datafill_table.c). */"] + head
    for n, u in sorted(unresolved.items(), key=lambda kv: kv[1]["va"]):
        if u["type"] == "function":
            lines.append(stub(n, u))
        else:
            lines.append(f"/* {u['symbol']} at 0x{u['va']:08X}: {u['kind']} */")
            lines += alt_pragma(n)
            lines.append(f"GDL_STUB_WEAK GDL_STUB_ALIGN unsigned char {c_ident(n)}[0x{u['host_size']:X}];")
    write_if_changed(os.path.join(a.out, "stubs.c"), "\n".join(lines) + "\n")
    write_if_changed(os.path.join(a.out, "datafill_table.c"),
                     datafill_table(data, defined, by_c, room,
                                    sys_defs if msvc or a.toolchain in ("darwin", "android") else set(),
                                    {"darwin": "_", "android": ""}.get(a.toolchain)))
    write_if_changed(os.path.join(a.out, "datafill_layouts.c"), datafill_layouts(a.gen, data))
    write_if_changed(os.path.join(a.out, "datafill_checks.cpp"), datafill_checks(data))
    # The trampolines go in the gdl NRO, whose link proves each gdl_ target
    # exists. gdl_game_link keeps every section (--no-gc-sections), where
    # pulling in the platform would drag SDL and Mesa's unused objects in,
    # so it gets ordinary stubs for the same names instead.
    fwd = ["/* Generated by tools/scripts/switch_stubs.py: the game's plain names for",
           " * functions the platform defines as gdl_<name>, each a tail branch. */", ""]
    # x86-64 Linux: a tail jump through the PLT, which a PIE executable
    # resolves to its own gdl_ function at link time.
    branch = "jmp gdl_{}@PLT" if a.toolchain == "linux" else "b gdl_{}"
    for n in sorted(forwarded):
        if a.toolchain == "darwin":
            # Mach-O: underscored names, no .type or .size.
            fwd.append(f'__asm__(".text\\n.globl _{n}\\n.p2align 2\\n'
                       f'_{n}:\\n\\tb _gdl_{n}");')
            continue
        fwd.append(f'__asm__(".text\\n.globl {n}\\n.type {n}, %function\\n.p2align 2\\n'
                   f'{n}:\\n\\t{branch.format(n)}\\n.size {n}, . - {n}");')
    write_if_changed(os.path.join(a.out, "forward.c"), "\n".join(fwd) + "\n")
    if msvc:
        # The same tail jumps for x64 MASM. A jump keeps the caller's stack
        # and registers, so it needs no unwind data of its own.
        asm = ["; Generated by tools/scripts/switch_stubs.py: the game's plain names for",
               "; functions the platform defines as gdl_<name>, each a tail jump.",
               "OPTION CASEMAP:NONE", ""]
        asm += [f"EXTERN gdl_{n}:PROC" for n in sorted(forwarded)]
        asm += ["", ".code"]
        for n in sorted(forwarded):
            asm += [f"PUBLIC {n}", f"{n} PROC", f"    jmp gdl_{n}", f"{n} ENDP"]
        asm += ["END"]
        write_if_changed(os.path.join(a.out, "forward.asm"), "\n".join(asm) + "\n")
    # gdl_game_link doesn't link the platform: with every section kept, its
    # graphics would drag in SDL and Mesa objects that never resolve. Each
    # platform name the game side uses gets a placeholder object instead;
    # the NRO's own link proves the real ones exist.
    game_defs = set().union(*(d for d, _ in game.values())) if game else set()
    needed = (set(used) | side_used) & platform_defs
    needed -= game_defs | side_defs | set(forwarded) | set(unresolved)
    chk = ["/* Generated by tools/scripts/switch_stubs.py: for gdl_game_link only.",
           " * forward.c's names as stubs, and a placeholder for each platform name",
           " * the game side uses (the check doesn't link the platform). */"] + head
    chk += [stub(n, u) for n, u in sorted(forwarded.items())]
    for n, u in sorted(overridden.items()):
        chk += [stub(n, u)] if u["type"] == "function" else \
            alt_pragma(n) + [f"GDL_STUB_WEAK GDL_STUB_ALIGN unsigned char {c_ident(n)}[0x{u['host_size'] if 'host_size' in u else max(0x800, 2 * u['size']):X}];"]
    for n in sorted(needed):
        chk += alt_pragma(n) + [f"GDL_STUB_WEAK GDL_STUB_ALIGN char {c_ident(n)}[16];"]
    write_if_changed(os.path.join(a.out, "forward_check.c"), "\n".join(chk) + "\n")
    link = {"defined": sorted(defined & set(by_c)), "used": {n: len(m) for n, m in used.items()},
            "unresolved": unresolved, "forwarded": forwarded}
    write_if_changed(os.path.join(a.out, "link.json"), json.dumps(link, indent=1, sort_keys=True) + "\n")
    print(f"switch_stubs: gdl_game calls {len(used)} names; {len(unresolved)} have no definition "
          f"({sum(1 for u in unresolved.values() if u['type'] == 'function')} functions), stubbed; "
          f"{len(forwarded)} forwarded to the platform's gdl_ functions")


# ---- report: the whole worklist ----

def read_list(path):
    out = set()
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            out = {l.split("#")[0].strip() for l in f} - {""}
    return out


def load_units():
    """[(start, end, unit path)] of .text ranges in splits.txt whose source
    exists, and the set of non-matching units."""
    units, cur = [], None
    if os.path.exists(SPLITS):
        with open(SPLITS, encoding="utf-8") as f:
            for line in f:
                m = re.match(r"^(\S[^:#]*):", line)
                if m and not line[0].isspace():
                    cur = m.group(1).strip()
                    continue
                m = re.match(r"^\s+\.text\s+start:(0x[0-9A-Fa-f]+)\s+end:(0x[0-9A-Fa-f]+)", line)
                if m and cur and os.path.exists(os.path.join(DECOMP, cur)):
                    units.append((int(m.group(1), 16), int(m.group(2), 16), cur))
    units.sort()
    return units, read_list(NONMATCHING)


def find_pdb_dumps(arg):
    cands = [arg, os.path.join(DECOMP, "analysis", "pdb", "dia")]
    parent = os.path.dirname(ROOT)
    for d in (parent, os.path.dirname(parent)):
        cands.append(os.path.join(d, "gdl-decomp", "analysis", "pdb", "dia"))
    return next((c for c in cands if c and os.path.exists(os.path.join(c, "f.txt"))), None)


def source_files(dia):
    """{function name: source path under the game tree} from the PDB dumps
    (gdl-decomp tools/scripts/pdbmap.py and areas.py)."""
    if not dia:
        return {}
    sys.path.insert(0, os.path.join(DECOMP, "tools", "scripts"))
    try:
        import areas
        import pdbmap
    except ImportError:
        return {}
    _, funcs = pdbmap.read_dumps(dia)
    files = areas.read_files(os.path.join(dia, "f.txt"))

    def base(m):
        return os.path.basename(m.replace("\\", "/")).lower()
    src = {}
    for mod, srcs in files.items():
        stem = os.path.splitext(base(mod))[0]
        for s in srcs:
            m = re.search(r"gauntlet[\\/](.+\.(c|cpp))$", s, re.I)
            if m and os.path.splitext(os.path.basename(m.group(1).replace("\\", "/")))[0].lower() == stem:
                src[base(mod)] = m.group(1).replace("\\", "/").lower()
                break
    out = {}
    for f in funcs:
        s = src.get(base(f.module))
        if s:
            out.setdefault(f.name, s)
    return out


def owner_of(area, source):
    """Who writes the C for a function: a matching lane by its file, the
    matching queue, or nobody (the C runtime and the XDK aren't matched)."""
    if area in XDK_AREAS:
        return "xdk"
    if area == "crt":
        return "crt"
    if not source:
        return "lane (file unknown)"
    path = source.replace("\\", "/")
    stem = os.path.splitext(os.path.basename(path))[0]
    if path.startswith("code/game/"):
        if stem in MATCH_QUEUE:
            return "matching"
        c = stem[:1]
        return "lane game-af" if c <= "f" else "lane game-go" if c <= "o" else "lane game-pz"
    if path.startswith("code/mb/"):
        return "lane mb-pb" if re.match(r"(pb_|inf|zutil|vsprintf)", stem) else "lane mb-ml"
    if path.startswith(("code/iop/", "code/fakeps2/", "bigape/", "shell3d/")) \
            or path == "code/g3dmain.cpp":
        return "lane iop-cpp"
    return "none"


def load_lifted(path):
    out = set()
    if path:
        with open(path, encoding="utf-8") as f:
            for line in f:
                m = re.search(r"(?:0x)?([0-9A-Fa-f]{5,8})\b", line)
                if m:
                    out.add(int(m.group(1), 16))
    return out


def xbe_refs(xbe, out, syms):
    """{function va: relocated references from code outside it} (cached)."""
    cache = os.path.join(out, "xbe_refs.json")
    if os.path.exists(cache) and os.path.getmtime(cache) >= os.path.getmtime(xbe):
        with open(cache) as f:
            return {int(k): v for k, v in json.load(f).items()}
    sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
    import gen_boot as gb
    x = gb.Xbe.load(xbe)
    names = gb.sp.load_symbols(gb.SYMBOLS)
    found, _ = gb.rl.recover(x, names, gb.rl.load_overrides(gb.OVERRIDES))
    funcs = sorted((s for s in syms if s["type"] == "function" and s["size"]), key=lambda s: s["va"])
    starts = [s["va"] for s in funcs]

    def owner(va):
        i = bisect.bisect_right(starts, va) - 1
        return funcs[i] if i >= 0 and va < funcs[i]["va"] + funcs[i]["size"] else None
    refs = {}
    for site, (_, t) in found.items():
        g = owner(t)
        if g is None or g["va"] != t or owner(site) is g:
            continue
        refs[t] = refs.get(t, 0) + 1
    with open(cache, "w") as f:
        json.dump(refs, f)
    return refs


def cmd_report(a):
    os.makedirs(a.out, exist_ok=True)
    boot = a.boot_dir
    sym_path = os.path.join(boot, "symbols.txt") if boot and os.path.exists(os.path.join(boot, "symbols.txt")) else SYMBOLS
    syms = [s for s in load_symbols(sym_path) if s["type"] == "function"]
    link = {}
    if a.link and os.path.exists(a.link):
        with open(a.link) as f:
            link = json.load(f)
    defined = set(link.get("defined", []))
    used = link.get("used", {})
    unresolved = link.get("unresolved", {})
    forwarded = link.get("forwarded", {})

    plan, imports, import_refs = None, {}, {}
    if boot and os.path.exists(os.path.join(boot, "plan.json")):
        with open(os.path.join(boot, "plan.json")) as f:
            plan = json.load(f)
        imports = {n: (h, src) for n, h, src in plan["resolved"]}
        with open(os.path.join(boot, "imports.txt"), encoding="utf-8") as f:
            for line in f:
                p = line.split()
                if len(p) >= 4 and p[0] in ("lane", "glue", "host", "stub"):
                    import_refs[p[3]] = int(p[2])
    cut_vas = set()
    if plan:
        for vas in plan["entries"].values():
            cut_vas.update(vas)

    units, nonm = load_units()
    skipped = {l.split("#")[0].strip() for l in read_list_lines(SWITCH_SKIP)}
    ustarts = [u[0] for u in units]
    functional = set()
    if os.path.isdir(FUNCTIONAL):
        for d in os.listdir(FUNCTIONAL):
            functional |= read_list(os.path.join(FUNCTIONAL, d, "functions.txt"))
    lifted = load_lifted(a.lifted)
    sources = source_files(find_pdb_dumps(a.pdb))
    refs = xbe_refs(a.xbe, a.out, syms) if a.xbe else {}

    entries = {}
    for s in syms:
        va, name, area = s["va"], s["name"], s["area"]
        i = bisect.bisect_right(ustarts, va) - 1
        unit = units[i][2] if i >= 0 and va < units[i][1] else None
        cname = c_name(name)
        cut = va in cut_vas if plan else (area in XDK_AREAS)
        imp = imports.get(name)
        src = sources.get(name) or (unit[len("src/"):] if unit else None)
        if unit and (unit in skipped or unit.endswith(".cpp")):    # C++ isn't built yet
            status = "C not built for the Switch"
        elif unit and unit not in nonm:
            status = "matched C"
        elif unit:
            status = "non-matching C"
        elif name in functional:
            status = "functional C"
        elif va in lifted:
            status = "lifted"
        elif cut and imp and imp[1] != "stub":
            status = "host-bound"
        elif cname and cname in forwarded:  # a trampoline to the platform's gdl_<name>
            status = "forwarded"
        elif cut:
            status = "stubbed import"
        elif cname and cname in defined:    # the port's own C (src/game/fakelib_folded.c)
            status = "port C"
        else:
            status = "missing"
        e = {"name": name, "size": s["size"], "area": area, "cut": cut,
             "import": name if imp else None, "binding": imp[1] if imp else None,
             "host_symbol": imp[0] if imp and imp[0] != name else None,
             "source": src, "unit": unit, "owner": owner_of(area, src), "status": status,
             "refs_xbe": import_refs.get(name, refs.get(va)) if imp else refs.get(va),
             "refs_switch": used.get(cname, 0) if cname else 0,
             "unresolved": bool(cname and cname in unresolved),
             "switch_defined": bool(cname and cname in defined)}
        entries[f"0x{va:08X}"] = e
    # Imports that aren't function entries: jumps into the middle of a cut
    # function (_lbl_<address>), as imports.txt lists them.
    for name, (host, src) in imports.items():
        m = re.match(r"^_lbl_([0-9A-Fa-f]{8})$", name)
        key = f"0x{int(m.group(1), 16):08X}" if m else None
        if key and key not in entries:
            entries[key] = {
                "name": name, "size": 0, "area": "", "cut": True, "import": name, "binding": src,
                "host_symbol": host if host and host != name else None, "source": None, "unit": None,
                "owner": "interior label", "status": "stubbed import" if src == "stub" else "host-bound",
                "refs_xbe": import_refs.get(name), "refs_switch": 0, "unresolved": False,
                "switch_defined": False}
    entries = dict(sorted(entries.items()))
    with open(os.path.join(a.out, "switch_stubs.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"generated_by": "tools/scripts/switch_stubs.py", "functions": entries}, f, indent=1)
    write_if_changed(os.path.join(a.out, "switch_stubs.md"), summary(entries, plan is not None, bool(refs), lifted))
    print(f"switch_stubs: {len(entries)} functions -> {os.path.join(a.out, 'switch_stubs.json')}")


def summary(entries, have_boot, have_refs, lifted):
    from collections import Counter
    rows = list(entries.items())
    lines = ["# Switch worklist", "",
             "Generated by `tools/scripts/switch_stubs.py`. "
             "Every function in symbols.txt is in switch_stubs.json, keyed by original address.", ""]
    st = Counter(e["status"] for _, e in rows)
    lines.append("| Status | Functions |")
    lines.append("| --- | ---: |")
    for k, v in st.most_common():
        lines.append(f"| {k} | {v} |")
    lines.append("")
    if not have_boot:
        lines += ["Without --boot-dir the cut list and bindings come only from the areas.", ""]

    def refkey(kv):
        return -(kv[1]["refs_xbe"] or 0), kv[0]

    # 1. The import layer: what the boot path replaces, by binding.
    cut = [(k, e) for k, e in rows if e["cut"]]
    lines += ["## 1. The import layer (cut functions)", "",
              "The boot path replaces these: the XDK, and C runtime functions that reach "
              "the kernel. On the Switch each needs a native version: lane code is portable C "
              "and builds there; glue is boot-path only; host means the PC's C runtime or "
              "kernel32 stands in, so the Switch needs its own; a stub means nothing does.", ""]
    bc = Counter(e["binding"] or "none" for _, e in cut)
    lines.append("| Binding | Functions | Referenced by game code |")
    lines.append("| --- | ---: | ---: |")
    for k in ("lane", "glue", "host", "stub", "none"):
        if bc.get(k):
            n_ref = sum(1 for _, e in cut if (e["binding"] or "none") == k and e["refs_xbe"])
            lines.append(f"| {k} | {bc[k]} | {n_ref} |")
    lines.append("")
    for kind in ("host", "glue", "stub"):
        top = sorted(((k, e) for k, e in cut if e["binding"] == kind and e["refs_xbe"]), key=refkey)
        if not top:
            continue
        lines.append(f"Bound to {kind}, most referenced first ({len(top)} referenced):")
        lines.append("")
        for k, e in top[:25]:
            to = f" -> `{e['host_symbol']}`" if e["host_symbol"] else ""
            lines.append(f"- `{e['import']}`{to} at {k}, {e['refs_xbe']} refs ({e['area']})")
        lines.append("")

    # 2. Kept game code with no C yet.
    kept = [(k, e) for k, e in rows if not e["cut"] and e["status"] == "missing"]
    lines += ["## 2. Kept functions with no C", "",
              f"{len(kept)} functions run as original bytes on the PC and have no C "
              f"(matched, non-matching, functional{', lifted' if lifted else ''}). "
              + ("These are what the lifter skips." if lifted else
                 "Pass the lifter's list with --lifted to leave only what it skips."), ""]
    oc = Counter(e["owner"] for _, e in kept)
    lines.append("| Owner | Functions |")
    lines.append("| --- | ---: |")
    for k, v in oc.most_common():
        lines.append(f"| {k} | {v} |")
    lines.append("")
    top = sorted(kept, key=refkey) if have_refs else sorted(kept, key=lambda kv: -kv[1]["size"])
    lines.append("Most referenced first:" if have_refs else "Largest first (no --xbe for counts):")
    lines.append("")
    for k, e in top[:40]:
        lines.append(f"- `{e['name']}` at {k}, {e['refs_xbe'] or 0} refs, {e['size']} bytes, "
                     f"{e['source'] or '?'} ({e['owner']})")
    lines.append("")

    # 3. The Switch link today.
    unres = [(k, e) for k, e in rows if e["unresolved"]]
    lines += ["## 3. The Switch link", "",
              f"The decomp C compiled for the Switch (gdl_game) calls {len(unres)} functions "
              "nothing defines; generated stubs stand in so the link closes, and log the "
              "first call on hardware.", ""]
    for k, e in sorted(unres, key=lambda kv: -kv[1]["refs_switch"])[:40]:
        lines.append(f"- `{e['name']}` at {k}: {e['refs_switch']} objects, {e['status']}, {e['owner']}")
    lines.append("")
    return "\n".join(lines)


def main():
    if sys.argv[1:] == ["--self-test"]:
        sys.exit(self_test())
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    lk = sub.add_parser("link")
    lk.add_argument("--nm", required=True, help="nm, or dumpbin with --toolchain msvc")
    lk.add_argument("--toolchain", choices=("gnu", "msvc", "linux", "darwin", "android"), default="gnu",
                    help="msvc: the 64-bit Windows game build (docs/pc64.md); "
                         "linux: x86-64 Linux with the host GCC or clang (docs/linux.md); "
                         "darwin: arm64 macOS with Apple clang (docs/macos.md); "
                         "android: arm64 Android with the NDK's clang (docs/android.md)")
    lk.add_argument("--cc", help="linux, darwin, android: the C compiler, to find the C library's archives")
    lk.add_argument("--cc-target", help="android: the compiler's target triple (with the API level)")
    lk.add_argument("--sysroot", help="android: the NDK's sysroot")
    lk.add_argument("--override", nargs="*",
                    help="darwin: libraries gdl links ahead of the stubs; their names aren't stubbed")
    lk.add_argument("--asan", action="store_true",
                    help="msvc with /fsanitize=address: the ASan runtime's names aren't stubbed")
    lk.add_argument("--game", required=True, help="the gdl_game archive")
    lk.add_argument("--libs", nargs="*", help="port archives linked with it")
    lk.add_argument("--platform", nargs="*",
                    help="those of --libs that are the platform layer (gdl_game_link gets placeholders)")
    lk.add_argument("--gen", help="the generated decomp copy (build/gen), for the data stubs' types")
    lk.add_argument("--out", required=True)
    rp = sub.add_parser("report")
    rp.add_argument("--out", required=True)
    rp.add_argument("--link", help="link.json from the link step")
    rp.add_argument("--boot-dir", help="the boot build's folder (plan.json, imports.txt)")
    rp.add_argument("--xbe", help="the player's default.xbe, for reference counts of kept functions")
    rp.add_argument("--lifted", help="addresses of kept functions a lifter covers")
    rp.add_argument("--pdb", help="gdl-decomp's analysis/pdb/dia, for source files")
    a = ap.parse_args()
    for p in ("out", "link", "boot_dir"):
        v = getattr(a, p, None)
        if v and os.path.realpath(v).startswith(os.path.realpath(DECOMP)):
            fail(f"--{p.replace('_', '-')} must not be inside decomp/")
    {"link": cmd_link, "report": cmd_report}[a.cmd](a)


if __name__ == "__main__":
    main()
