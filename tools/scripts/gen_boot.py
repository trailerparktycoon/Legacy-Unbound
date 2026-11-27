"""Link the game's own x86 code into a Win32 program over the port's XDK layer.

The decomp splits the player's default.xbe into relocatable asm units
(decomp/docs/build.md). This script cuts the XDK out of that split and
links what is left, the game, fakeps2 and the C runtime functions that
never reach the Xbox kernel, into `gdlboot.exe`, a fixed-base Win32 image whose
sections sit at their original addresses (0x11000 to about 0xC00000). Each
cut function becomes an import, a `jmp [slot]` thunk that `gdlhost.dll`
fills at start-up with, in order of preference:

1. **lane**: a function of the same decorated name (or `gdl_<name>`, the
   README's form for names Win32 also exports) in the XDK lane libraries;
2. **glue**: `gdlboot_<name>` in `src/platform/boot/`, the boot defaults;
3. **host**: the host C runtime or kernel32 function of the same name,
   for the functions listed in HOST_CRT and HOST_WIN32;
4. **stub**: a generated stub that logs the call, pops the arguments the
   decorated name gives and returns 0.

Two steps, run by the `gdl_boot` CMake target:

    python tools/scripts/gen_boot.py prepare --out build/boot
        analysis, cut list and the import table object for gdlhost.dll
    python tools/scripts/gen_boot.py link --out build/boot --hostlib gdlhost.lib
        split, filler units and the gdlboot.exe link

The player's default.xbe comes from --xbe, GDL_XBE, assets/xbox/default.xbe
or the decomp's orig/xbox/default.xbe in this checkout or the main ones.
Everything written goes under --out (ignored by git): it holds game bytes.
"""

import argparse
import bisect
import json
import os
import re
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from decomp_dir import decomp_dir  # GDL_DECOMP_DIR, else decomp/
DECOMP = decomp_dir()
sys.path.insert(0, os.path.join(DECOMP, "tools", "scripts"))
import coff  # noqa: E402
import relocs as rl  # noqa: E402
import splits as sp  # noqa: E402
from xbe import Xbe  # noqa: E402

DECOMP_SYMBOLS = os.path.join(DECOMP, "config", "xbox", "symbols.txt")
# Port-side corrections, merged over the decomp's names (never edited).
SYMBOL_FIXES = os.path.join(ROOT, "src", "platform", "boot", "symbols_fix.txt")
SYMBOLS = DECOMP_SYMBOLS  # set to the merged copy in --out by merge_symbols()
OVERRIDES = os.path.join(DECOMP, "config", "xbox", "relocs.txt")
GLUE = os.path.join(ROOT, "src", "platform", "boot")

# Areas from symbols.txt (decomp/tools/scripts/areas.py). XDK functions are
# always cut; C runtime functions only when they reach the kernel or the XDK.
XDK_AREAS = {"xapi", "xpp", "kernel", "d3d8", "d3dx8", "xgraphics", "dsound", "wmvdec"}
CRT_AREAS = {"crt"}

# Impure C runtime functions the host C runtime provides with the same ABI.
# Anything not listed is stubbed until glue or a lane takes it.
HOST_CRT = {
    "_malloc", "_free", "_calloc", "_realloc", "_printf", "_sprintf", "_vsprintf",
    "_fprintf", "_puts", "_fopen", "_fclose", "_fread", "_fwrite", "_fseek", "_ftell",
    "_fflush", "_fgets", "_fputs", "_fgetc", "_fputc", "_rand", "_srand", "_strtok",
    "_atexit", "_exit", "_abort", "_strdup", "_sscanf", "_atoi", "_atof", "_strtol",
    "_strtod", "_tolower", "_toupper", "_getenv", "_floor", "_ceil", "_modf", "_fmod",
    "_sqrt", "_pow", "_exp", "_log", "_log10", "_sin", "_cos", "_tan", "_asin", "_acos",
    "_atan", "_atan2", "_ldexp", "_frexp",
    "??2@YAPAXI@Z", "??3@YAXPAX@Z", "??_U@YAPAXI@Z", "??_V@YAXPAX@Z",
    "___CxxFrameHandler", "__CxxThrowException@8",
}
# XAPI functions that are plain Win32 on the host. Under the XDK README's
# rule a lane implements these as gdl_<name>, which wins.
HOST_WIN32 = {
    "_lstrcpyA@8", "_lstrcatA@8", "_lstrlenA@4", "_lstrlenW@4", "_lstrcmpiA@8",
    "_OutputDebugStringA@4", "_CloseHandle@4", "_GetLastError@0", "_SetLastError@4",
    "_InitializeCriticalSection@4", "_EnterCriticalSection@4", "_LeaveCriticalSection@4",
    "_DeleteCriticalSection@4", "_CreateEventA@16", "_SetEvent@4", "_ResetEvent@4",
    "_WaitForSingleObject@8", "_WaitForMultipleObjects@16", "_CreateSemaphoreA@16",
    "_ReleaseSemaphore@12", "_InterlockedIncrement@4", "_InterlockedDecrement@4",
    "_InterlockedExchange@8", "_GetCurrentThreadId@0", "_GetCurrentThread@0",
    "_SetThreadPriority@8", "_GetThreadPriority@4", "_TlsAlloc@0", "_TlsGetValue@4",
    "_TlsSetValue@8", "_TlsFree@4", "_MultiByteToWideChar@24", "_WideCharToMultiByte@32",
    "_VirtualAlloc@16", "_VirtualFree@12", "_VirtualProtect@16", "_VirtualQuery@12",
    "_HeapAlloc@12", "_HeapFree@12", "_HeapReAlloc@16", "_HeapSize@12",
    "_GetProcessHeap@0", "_HeapCreate@12", "_HeapDestroy@4", "_RtlUnwind@16",
    "_ReadFile@20", "_WriteFile@20", "_SetFilePointer@16", "_GetFileSize@8",
    "_FlushFileBuffers@4", "_CreateThread@24", "_ExitThread@4", "_ResumeThread@4",
    "_SwitchToThread@0", "_WaitForSingleObjectEx@12", "_wvsprintfW@12", "_wsprintfA",
}
# Win32 names: the lane's version is gdl_<name> (src/platform/xdk/README.md).
LANE_WIN32_PREFIX = "gdl_"

THUNK_SECTION = ".gdlimp"
# The game's .text links under another name, so code the linker adds for
# the DLL import (its jmp thunk) can't grow it and move every later section.
RENAME = {".text": ".xtext", ".text$x": ".xtext$x"}
SLOT_SIZE = 8              # jmp [slot] (6 bytes), padded
BOOT_MAGIC = 0x474C4442    # 'BDLG'
BOOT_VERSION = 2

SYMBOL_LINE = re.compile(r"^\s*([^\s=]+)\s*=\s*(?:([^\s:;]+):)?(0x[0-9A-Fa-f]+);\s*//(.*)$")


def fail(msg):
    sys.exit("gen_boot: " + msg)


def note(msg):
    print("gen_boot: " + msg)


def find_xbe(arg):
    cands = [arg, os.environ.get("GDL_XBE"), os.path.join(ROOT, "assets", "xbox", "default.xbe"),
             os.path.join(DECOMP, "orig", "xbox", "default.xbe")]
    # Worktrees have no orig/; the main checkouts sit next to this one.
    parent = os.path.dirname(ROOT)
    for d in (parent, os.path.dirname(parent)):
        cands.append(os.path.join(d, "gdl-decomp", "orig", "xbox", "default.xbe"))
    for c in cands:
        if c and os.path.isfile(c):
            return c
    fail("no default.xbe; pass --xbe or set GDL_XBE (the player's own copy)")


class Sym:
    def __init__(self, name, va, kind, size, area):
        self.name, self.va, self.kind, self.size, self.area = name, va, kind, size, area


def merge_symbols(out):
    """Write out/symbols.txt: symbols_fix.txt first, then the decomp's lines
    for every address and name it doesn't replace."""
    global SYMBOLS
    fixes = []
    if os.path.exists(SYMBOL_FIXES):
        with open(SYMBOL_FIXES, encoding="utf-8") as f:
            fixes = [l for l in f if SYMBOL_LINE.match(l)]
    addrs = {int(SYMBOL_LINE.match(l).group(3), 16) for l in fixes}
    taken = {SYMBOL_LINE.match(l).group(1) for l in fixes}
    with open(DECOMP_SYMBOLS, encoding="utf-8") as f:
        rest = [l for l in f if not ((m := SYMBOL_LINE.match(l))
                                     and (int(m.group(3), 16) in addrs or m.group(1) in taken))]
    SYMBOLS = os.path.join(out, "symbols.txt")
    write_if_changed(SYMBOLS, "".join(fixes + rest).encode("utf-8"))


def load_redirects():
    """[(lane symbol, va, size)]: symbols_fix.txt data entries tagged
    redirect:1. Game code's references into each range are patched at
    start-up to the lane's variable of that name (docs/boot.md)."""
    out = []
    if os.path.exists(SYMBOL_FIXES):
        with open(SYMBOL_FIXES, encoding="utf-8") as f:
            for line in f:
                m = SYMBOL_LINE.match(line)
                if m and "redirect:1" in m.group(4):
                    tags = dict(t.split(":", 1) for t in m.group(4).split() if ":" in t)
                    out.append((m.group(1), int(m.group(3), 16), int(tags["size"], 16)))
    return out


def load_symbol_table(path):
    """Functions and data from symbols.txt with their size and area tags."""
    out = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = SYMBOL_LINE.match(line)
            if not m:
                continue
            tags = dict(t.split(":", 1) for t in m.group(4).split() if ":" in t)
            out.append(Sym(m.group(1), int(m.group(3), 16), tags.get("type", ""),
                           int(tags.get("size", "0"), 16), tags.get("area", "")))
    return out


def stack_pop(name):
    """Bytes a callee pops, from the MSVC decorated name; None if unknown."""
    m = re.match(r"^_[^@?]+@(\d+)$", name)
    if m:
        return int(m.group(1))                 # __stdcall
    m = re.match(r"^@[^@]+@(\d+)$", name)
    if m:
        return max(0, int(m.group(1)) - 8)     # __fastcall: ecx, edx first
    if name.startswith("_lbl_"):
        return None
    if name.startswith("$E"):
        return 0                               # compiler-made static initialiser
    if re.match(r"^_[A-Za-z_][\w$]*$", name):
        return 0                               # __cdecl
    if name.startswith("?"):
        return cxx_pop(name)
    return None


def cxx_pop(name):
    """Argument bytes for an MSVC C++ name whose convention pops them."""
    i = name.find("@@")
    if i < 0:
        return None
    s, j = name[i + 2:], 0
    if s[:1] == "Y":                           # free function
        cc, j = s[1:2], 2
    elif s[:1] in "AEIMQUBFJNRV":              # member: access, cv, convention
        cc, j = s[2:3], 3
    else:
        return None
    if cc == "A":
        return 0                               # __cdecl
    if cc not in "EGI":                        # __thiscall, __stdcall, __fastcall
        return None
    if s[j:j + 1] == "?":
        j += 2                                 # return-type cv qualifier
    sizes = []
    j = skip_type(s, j, None)                  # return type
    if j is None:
        return None
    if s[j:j + 1] == "X":
        return 0
    while j is not None and j < len(s) and s[j] not in "@Z":
        size = 8 if s[j] == "N" or s[j:j + 2] in ("_J", "_K") else 4
        if s[j] in "UVT":
            return None                        # class by value
        sizes.append(size)
        j = skip_type(s, j, None)
    if j is None:
        return None
    total = sum(sizes)
    return max(0, total - 8) if cc == "I" else total


def skip_type(s, j, _):
    """Index past one mangled type, or None for forms this doesn't parse."""
    if j >= len(s):
        return None
    c = s[j]
    if c.isdigit() or c in "CDEFGHIJKMNOX":
        return j + 1
    if c == "_":
        return j + 2
    if c in "PQRSA":
        if s[j + 1:j + 2] == "6":              # function pointer
            k = skip_type(s, j + 3, None)      # convention letter, then return type
            while k is not None and k < len(s) and s[k] not in "@Z":
                k = skip_type(s, k, None)
            if k is None or k >= len(s):
                return None
            return k + 1 if s[k] == "Z" else k + 2
        return skip_type(s, j + 2, None)       # cv letter, then the pointee
    if c in "UVTW":
        k = s.find("@@", j)
        return None if k < 0 else k + 2
    return None


def pure_crt(x, syms, found):
    """Names of C runtime functions that never reach the kernel or the XDK."""
    funcs = sorted((s for s in syms if s.kind == "function" and s.size), key=lambda s: s.va)
    starts = [f.va for f in funcs]

    def owner(va):
        i = bisect.bisect_right(starts, va) - 1
        if i >= 0 and va < funcs[i].va + funcs[i].size:
            return funcs[i]
        return None

    thunk = x.kernel_thunk()
    sites = sorted(found.items())
    keys = [s for s, _ in sites]
    import capstone
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    calls, impure = {}, set()
    for f in funcs:
        if f.area not in CRT_AREAS:
            continue
        out = set()
        for k in range(bisect.bisect_left(keys, f.va), bisect.bisect_left(keys, f.va + f.size)):
            _, (kind, t) = sites[k]
            if thunk <= t < thunk + 0x400:
                impure.add(f.name)              # kernel import
            g = owner(t)
            if g is None or g is f:
                continue
            if g.area in XDK_AREAS:
                impure.add(f.name)
            elif g.area in CRT_AREAS:
                out.add(g.name)
        calls[f.name] = out
        s = x.section_at(f.va)
        code = bytes(s.data[f.va - s.vaddr: f.va - s.vaddr + f.size])
        for ins in md.disasm(code, f.va):
            # fs: is the Xbox KPCR, not the Win32 TEB, except fs:[0] (SEH).
            if ins.bytes[:1] == b"\x64" and "fs:[0]" not in ins.op_str.replace(" ", ""):
                impure.add(f.name)
                break
    changed = True
    while changed:
        changed = False
        for n, out in calls.items():
            if n not in impure and out & impure:
                impure.add(n)
                changed = True
    return {n for n in calls if n not in impure}


def scan_defs(root, pattern):
    """Function names defined in C/C++ sources under root that match pattern."""
    found = set()
    if not os.path.isdir(root):
        return found
    rx = re.compile(r"^[A-Za-z_][\w\s\*]*?\b(" + pattern + r")\s*\([^;]*$", re.M)
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d != "tests"]
        for fn in filenames:
            if fn.endswith((".c", ".cc", ".cpp")):
                with open(os.path.join(dirpath, fn), encoding="utf-8", errors="replace") as f:
                    found |= set(rx.findall(f.read()))
    return found


def base_name(dec):
    """The C name inside a decorated name: _Foo@8 -> Foo, @Foo@8 -> Foo, _foo -> foo."""
    m = re.match(r"^[_@]([^@]+)(@\d+)?$", dec)
    return m.group(1) if m else None


def with_base(dec, new):
    m = re.match(r"^([_@])([^@]+)(@\d+)?$", dec)
    return m.group(1) + new + (m.group(3) or "")


def lib_symbols(path):
    """Public symbols of a COFF archive (.lib), from its first linker member."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"!<arch>\n":
        fail(f"{path} is not a COFF archive")
    size = int(data[8 + 48: 8 + 58].decode().strip())
    body = data[8 + 60: 8 + 60 + size]
    n = struct.unpack_from(">I", body, 0)[0]
    names = body[4 + 4 * n:].split(b"\0")[:n]
    return {x.decode("latin-1") for x in names}


def resolve(imports, lanes, glue, functional=()):
    """[(import, host symbol, source)] in slot order. lanes holds the
    decorated names the lane libraries define."""
    out = []
    for name in imports:
        b = base_name(name)
        # gdl_<name> stands in for XDK names Win32 also has; the lanes'
        # gdl_ C runtime helpers (gdl_fopen) have other contracts, except
        # for the functional C, which replaces C runtime functions.
        if (b and (name not in HOST_CRT or name in functional)
                and with_base(name, LANE_WIN32_PREFIX + b) in lanes):
            out.append((name, with_base(name, LANE_WIN32_PREFIX + b), "lane"))
        elif name in lanes:
            out.append((name, name, "lane"))
        elif b and b in glue:
            out.append((name, with_base(name, "gdlboot_" + b), "glue"))
        elif name in HOST_CRT or name in HOST_WIN32:
            out.append((name, name, "host"))
        else:
            out.append((name, None, "stub"))
    return out


class Plan:
    pass


def load_functional(paths):
    """Names from functions.txt lists (src/functional/*/functions.txt): kept
    functions the functional C replaces, cut like the XDK's."""
    out = set()
    for path in paths or []:
        with open(path, encoding="utf-8") as f:
            out |= {l.split("#")[0].strip() for l in f} - {""}
    return out


def analyse(xbe_path, functional=frozenset()):
    x = Xbe.load(xbe_path)
    syms = load_symbol_table(SYMBOLS)
    names = sp.load_symbols(SYMBOLS)
    found, stats = rl.recover(x, names, rl.load_overrides(OVERRIDES))
    pure = pure_crt(x, syms, found)

    cut = []
    for s in syms:
        if s.kind != "function" or not s.size:
            continue
        if (s.area in XDK_AREAS or (s.area in CRT_AREAS and s.name not in pure)
                or s.name in functional):
            cut.append(s)
    missing = functional - {s.name for s in cut}
    if missing:
        fail("functional C names not in symbols.txt: " + " ".join(sorted(missing)))
    cut.sort(key=lambda s: s.va)
    # Overlapping or nested entries (folded functions) merge into one range.
    ranges = []
    for s in cut:
        sec = x.section_at(s.va).name
        end = min(s.va + s.size, x.section_at(s.va).vaddr + x.section_at(s.va).raw_size)
        if ranges and ranges[-1][0] == sec and s.va < ranges[-1][2]:
            ranges[-1][2] = max(ranges[-1][2], end)
            ranges[-1][3].append((s.name, s.va))
        else:
            ranges.append([sec, s.va, end, [(s.name, s.va)]])
    units = []
    for sec, lo, hi, members in ranges:
        u = sp.Unit(f"cut/{lo:08X}")
        u.ranges.append(sp.Range(sec, lo, hi))
        u.members = members
        units.append(u)
    planned = sp.plan(x, list(units))
    cut_names = {u.name for u in units}

    # The imports: every relocation from a kept unit whose target is cut.
    owners = sp_owners(x, planned)
    imports, interior = {}, 0
    for site, (kind, t) in found.items():
        o, ot = owners(site), owners(t)
        if o is None or ot is None or o[0].name in cut_names or ot[0].name not in cut_names:
            continue
        r = o[0].ranges[o[1]]
        if site + 4 > r.end:
            continue
        label = names.get(t) or f"_lbl_{t:08X}"
        if label.startswith("_lbl_"):
            interior += 1
        imports.setdefault(label, []).append((site, kind))
    # Every cut function's own address jumps to its import too, so a call
    # the recovery missed (it keeps its original displacement) still lands.
    for u in units:
        for _, va in u.members:
            imports.setdefault(names[va], [])

    redirects = load_redirects()
    sites = []
    for site, (kind, t) in sorted(found.items()):
        o = owners(site)
        if kind != rl.DIR32 or o is None or o[0].name in cut_names:
            continue
        for k, (_, va, size) in enumerate(redirects):
            if va <= t < va + size:
                sites.append((site, k))

    p = Plan()
    p.redirects, p.redirect_sites = redirects, sites
    p.x, p.syms, p.names, p.found, p.stats = x, syms, names, found, stats
    p.units, p.planned, p.cut_names, p.imports, p.interior = units, planned, cut_names, imports, interior
    p.pure = pure
    return p


def sp_owners(x, units):
    spans = sorted(((r.start, r.end, u, i) for u in units for i, r in enumerate(u.ranges)),
                   key=lambda t: t[0])
    starts = [s[0] for s in spans]

    def find(va):
        i = bisect.bisect_right(starts, va) - 1
        if i >= 0 and va < spans[i][1]:
            return spans[i][2], spans[i][3]
        return None
    return find


def cinit_tables(x, names):
    """__cinit's three tables, read from its code: the FP init pointer and
    the C (xi) and C++ (xc) initialiser ranges."""
    va = next((a for a, n in names.items() if n == "__cinit@0"), None)
    if va is None:
        fail("no __cinit@0 in symbols.txt")
    s = x.section_at(va)
    b = bytes(s.data[va - s.vaddr: va - s.vaddr + 0x60])
    fp = struct.unpack_from("<I", b, 1)[0] if b[0] == 0xA1 else 0
    imms = [struct.unpack_from("<I", b, i + 1)[0] for i in range(len(b) - 5)
            if b[i] in (0xB8, 0xBE, 0xBF) and 0x10000 <= struct.unpack_from("<I", b, i + 1)[0] < 0x1000000]
    if len(imms) < 4:
        fail("__cinit@0 doesn't look like the CRT's; can't find its tables")
    return fp, imms[0], imms[1], imms[2], imms[3]


def ret_pop(x, va):
    """Bytes popped by the first ret at or after va, decoding straight on;
    None if none turns up. A guess for names that don't say."""
    import capstone
    s = x.section_at(va)
    if s is None:
        return None
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    code = bytes(s.data[va - s.vaddr: min(va - s.vaddr + 0x800, s.raw_size)])
    for ins in md.disasm(code, va):
        if ins.mnemonic == "ret":
            return int(ins.op_str, 0) if ins.op_str else 0
        if ins.mnemonic == "jmp" or ins.mnemonic == "int3":
            return None
    return None


def import_pops(x, imports, names):
    by_name = {n: va for va, n in names.items()}
    pops, guessed = {}, set()
    for n in imports:
        pop = stack_pop(n)
        if pop is None:
            va = int(n[5:], 16) if n.startswith("_lbl_") else by_name.get(n)
            pop = ret_pop(x, va) if va is not None else None
            if pop is not None:
                guessed.add(n)
        pops[n] = pop
    return pops, guessed


def write_host_object(path, resolved, pops, redirects):
    """The import table gdlhost.dll links: function pointers in slot order,
    names, pop counts, and a logging stub for each slot."""
    w = coff.ObjectWriter()
    n = len(resolved)
    stub = bytearray()
    stub_offs = []
    log = w.ref("_gdl_stub_log")
    for k, (name, _, _) in enumerate(resolved):
        pop = pops[name]
        stub_offs.append(len(stub))
        stub += b"\x68" + struct.pack("<I", k)        # push k
        stub += b"\xE8" + bytes(4)                     # call _gdl_stub_log
        stub_rel = len(stub) - 4
        stub += b"\x83\xC4\x04"                        # add esp, 4
        stub += b"\xC2" + struct.pack("<H", pop) if pop else b"\xC3"
        stub_offs[-1] = (stub_offs[-1], stub_rel)
    sec_code = w.add_section(".text$gd", coff.characteristics(True, False), bytes(stub))
    for k, (off, rel) in enumerate(stub_offs):
        w.add_symbol(f"_gdlstub_{k}", sec_code, off, function=True)
        w.add_reloc(sec_code, rel, log, coff.REL_I386_REL32)

    strings = bytearray()
    str_offs = []
    for name, sym, src in resolved:
        str_offs.append(len(strings))
        strings += name.encode() + b"\0"
    table = bytearray(struct.pack("<I", n))
    fns_off = len(table)
    table += bytes(4 * n)
    stubs_off = len(table)
    table += bytes(4 * n)
    names_off = len(table)
    table += bytes(4 * n)
    info_off = len(table)
    srcs = {"lane": 1, "glue": 2, "host": 3, "stub": 0}
    for name, sym, src in resolved:
        pop = pops[name]
        table += struct.pack("<HH", 0xFFFF if pop is None else pop, srcs[src])
    str_base = len(table)
    table += strings
    sec = w.add_section(".rdata$g", coff.characteristics(False, False), bytes(table))
    w.add_symbol("_gdl_import_count", sec, 0)
    w.add_symbol("_gdl_import_fns", sec, fns_off)
    w.add_symbol("_gdl_import_stubs", sec, stubs_off)
    w.add_symbol("_gdl_import_names", sec, names_off)
    w.add_symbol("_gdl_import_info", sec, info_off)
    w.add_symbol("_gdl_import_strings", sec, str_base)
    strs = w.index["_gdl_import_strings"]
    directives = []
    for k, (name, sym, src) in enumerate(resolved):
        target = sym or f"_gdlstub_{k}"
        if sym:
            # A scan that guessed wrong falls back to the stub, not a link error.
            directives.append(f"/ALTERNATENAME:{sym}=_gdlstub_{k}")
        w.add_reloc(sec, fns_off + 4 * k, w.ref(target), coff.REL_I386_DIR32)
        w.add_reloc(sec, stubs_off + 4 * k, w.index[f"_gdlstub_{k}"], coff.REL_I386_DIR32)
        struct.pack_into("<I", table, names_off + 4 * k, str_offs[k])
        w.add_reloc(sec, names_off + 4 * k, strs, coff.REL_I386_DIR32)
    w.sections[sec - 1] = (".rdata$g", w.sections[sec - 1][1], bytes(table), len(table))
    # Data redirects: the lane variable (or null), the original VA and size.
    red = bytearray(struct.pack("<I", len(redirects)))
    for _ in redirects:
        red += bytes(12)
    rsec = w.add_section(".rdata$h", coff.characteristics(False, False), bytes(red))
    w.add_symbol("_gdl_redirects", rsec, 0)
    for k, (name, va, size) in enumerate(redirects):
        struct.pack_into("<II", red, 4 + 12 * k + 4, va, size)
        w.add_reloc(rsec, 4 + 12 * k, w.ref(name), coff.REL_I386_DIR32)
        directives.append(f"/ALTERNATENAME:{name}=_gdl_redirect_none")
    w.sections[rsec - 1] = (".rdata$h", w.sections[rsec - 1][1], bytes(red), len(red))
    drectve = (" ".join(directives) + " ").encode()
    w.add_section(".drectve", 0x00000A00, drectve)  # LNK_INFO | LNK_REMOVE
    w.write(path)


def write_thunk_object(path, imports, boot, redirect_sites, defined=()):
    """The exe side: a jmp [slot] thunk per import, the slots, the boot
    info block and the entry point that hands it to gdlhost.dll."""
    w = coff.ObjectWriter()
    n = len(imports)
    data = bytearray()
    thunk_off = 0
    data += b"\xCC" * (SLOT_SIZE * n)
    slots_off = len(data)
    data += bytes(4 * n)
    info_off = len(data)
    fields = [BOOT_MAGIC, BOOT_VERSION, 0, n, boot["kthunk"], boot["fpinit"],
              boot["xi_a"], boot["xi_z"], boot["xc_a"], boot["xc_z"], 0,
              boot["image_lo"], boot["image_hi"], 0, len(redirect_sites)]
    data += struct.pack("<%dI" % len(fields), *fields)
    sites_off = len(data)
    for site, k in redirect_sites:
        data += struct.pack("<II", site, k)
    entry_off = len(data)
    # push offset info; call [__imp__gdl_host_main@4]; ret
    data += b"\x68" + bytes(4) + b"\xFF\x15" + bytes(4) + b"\xC3"
    sec = w.add_section(THUNK_SECTION, coff.characteristics(True, True), bytes(data))
    for k, name in enumerate(imports):
        o = thunk_off + SLOT_SIZE * k
        data[o:o + 2] = b"\xFF\x25"
        if name not in defined:  # else the filler defines it at its own address
            w.add_symbol(name, sec, o, function=True)
        w.add_reloc(sec, o + 2, w.ref("_gdl_slots"), coff.REL_I386_DIR32)
        struct.pack_into("<I", data, o + 2, slots_off + 4 * k)  # addend
    w.add_symbol("_gdl_slots", sec, 0)
    # _gdl_slots marks the section start; the addends above hold the offsets.
    w.add_symbol("_gdl_boot_info", sec, info_off)
    w.add_reloc(sec, info_off + 8, w.index["_gdl_slots"], coff.REL_I386_DIR32)
    struct.pack_into("<I", data, info_off + 8, slots_off)
    w.add_reloc(sec, info_off + 40, w.ref("_main"), coff.REL_I386_DIR32)
    w.add_reloc(sec, info_off + 52, w.index["_gdl_slots"], coff.REL_I386_DIR32)
    struct.pack_into("<I", data, info_off + 52, sites_off)
    w.add_reloc(sec, entry_off + 1, w.index["_gdl_slots"], coff.REL_I386_DIR32)
    struct.pack_into("<I", data, entry_off + 1, info_off)
    w.add_reloc(sec, entry_off + 7, w.ref("__imp__gdl_host_main@4"), coff.REL_I386_DIR32)
    w.add_symbol("_gdl_entry", sec, entry_off, function=True)
    w.sections[sec - 1] = (THUNK_SECTION, w.sections[sec - 1][1], bytes(data), len(data))
    w.write(path)


def write_filler(path, x, u, entries, slot_of, names):
    """A cut range: int3 bytes, with a jmp [slot] at each function start.
    The function's name is defined there, at its original address, so a
    reference that isn't a call (an immediate the recovery took for a
    pointer, a function pointer compared with a constant) keeps its value.
    Returns the names defined."""
    r = u.ranges[0]
    exe, wr = xbe_flags(x, r.section)
    w = coff.ObjectWriter()
    data = bytearray(b"\xCC" * (r.end - r.start))
    relocs = []
    last = -6
    for va in entries:
        o = va - r.start
        if o < last + 6 or o + 6 > len(data):
            continue                       # folded into the previous one
        data[o:o + 2] = b"\xFF\x25"
        struct.pack_into("<I", data, o + 2, slot_of(va))
        relocs.append(o + 2)
        last = o
    sec = w.add_section(RENAME.get(r.section, r.section), coff.characteristics(exe, wr),
                        bytes(data))
    for o in relocs:
        w.add_reloc(sec, o, w.ref("_gdl_slots"), coff.REL_I386_DIR32)
    defined = []
    for o in relocs:
        name = names[r.start + o - 2]
        w.add_symbol(name, sec, o - 2, function=True)
        defined.append(name)
    for name, size in u.tails.items():
        exe, wr = xbe_flags(x, name)
        w.add_section(RENAME.get(name, name), coff.characteristics(exe, wr), bytes(size))
    w.write(path)
    return defined


def xbe_flags(x, name):
    """(executable, writable) of the XBE section an object section belongs
    to: `.rdata$x` is .rdata, `.data$zz` (the decomp's .bss) is .data.

    The boot path keeps the XBE's own flags for every section, code-classed
    from .text to DOLBY as the XBE has them, so the linker keeps them all in
    image order. The decomp's split marks .rdata and later sections as data,
    which suits its own link; here the linker would then put the import
    thunks (.gdlimp, code) ahead of .rdata."""
    base = RENAME_BACK.get(name, name).split("$")[0]
    sec = x.section(base)
    return sp.section_flags(sec) if sec is not None else None


RENAME_BACK = {v: k for k, v in RENAME.items()}
TYPE_BITS = 0x000000E0 | 0xE0000000       # code/data kind and execute, read, write


def rename_sections(path, x):
    """Apply RENAME to an object's section headers in place, and give each
    section its XBE section's flags (xbe_flags)."""
    with open(path, "r+b") as f:
        hdr = f.read(20)
        nsec, opt = struct.unpack_from("<H", hdr, 2)[0], struct.unpack_from("<H", hdr, 16)[0]
        for i in range(nsec):
            off = 20 + opt + 40 * i
            f.seek(off)
            name = f.read(8).rstrip(b"\0").decode("latin-1")
            if name in RENAME:
                f.seek(off)
                f.write(RENAME[name].encode().ljust(8, b"\0"))
            flags = xbe_flags(x, name)
            if flags is None:
                continue
            f.seek(off + 16)
            raw_size, raw_ptr = struct.unpack("<II", f.read(8))
            f.seek(off + 36)
            ch = struct.unpack("<I", f.read(4))[0]
            if raw_size and not raw_ptr:
                # Zero fill without contents (the decomp's .bss, .data$zz):
                # a section of .data's kind needs real bytes, so write the
                # zeros at the end of the file, as older splits did.
                f.seek(0, os.SEEK_END)
                raw_ptr = f.tell()
                f.write(bytes(raw_size))
                f.seek(off + 20)
                f.write(struct.pack("<I", raw_ptr))
            ch = (ch & ~TYPE_BITS) | (coff.characteristics(*flags) & TYPE_BITS)
            f.seek(off + 36)
            f.write(struct.pack("<I", ch & 0xFFFFFFFF))


def write_if_changed(path, data):
    if os.path.exists(path):
        with open(path, "rb") as f:
            if f.read() == data:
                return
    with open(path, "wb") as f:
        f.write(data)


def cmd_prepare(a):
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    xbe = find_xbe(a.xbe)
    merge_symbols(out)
    functional = load_functional(a.functional)
    p = analyse(xbe, functional)
    lanes = set()
    for lib in a.lanes or []:
        lanes |= lib_symbols(lib)
    glue = {n[len("gdlboot_"):] for n in scan_defs(GLUE, r"gdlboot_\w+")}
    imports = sorted(p.imports)
    resolved = resolve(imports, lanes, glue, functional)
    unbound = sorted(n for n, _, src in resolved if n in functional and src != "lane")
    if unbound:
        fail("functional C names without a gdl_ binding: " + " ".join(unbound))
    pops, guessed = import_pops(p.x, imports, p.names)

    fp, xi_a, xi_z, xc_a, xc_z = cinit_tables(p.x, p.names)
    secs = sp.linked_sections(p.x)
    boot = {"kthunk": p.x.kernel_thunk(), "fpinit": fp, "xi_a": xi_a, "xi_z": xi_z,
            "xc_a": xc_a, "xc_z": xc_z, "image_lo": p.x.h["base"],
            # The import thunks (.gdlimp) follow the last section; leave them room.
            "image_hi": max(s.vaddr + s.vsize for s in secs) + 0x100000}

    # Splits: one unit per cut range. The split emits every other byte.
    lines = ["# Generated by gen_boot.py: the functions cut from the port's link."]
    for u in p.units:
        r = u.ranges[0]
        lines.append(f"{u.name}:  # {' '.join(n for n, _ in u.members[:3])}")
        lines.append(f"\t{r.section:<11} start:{r.start:#010x} end:{r.end:#010x}")
    write_if_changed(os.path.join(out, "splits.txt"), ("\n".join(lines) + "\n").encode())
    write_if_changed(os.path.join(out, "compiled.txt"),
                     ("\n".join(u.name for u in p.units) + "\n").encode())
    write_host_object(os.path.join(out, "imports.obj"), resolved, pops, p.redirects)

    plan = {"xbe": xbe, "imports": imports, "boot": boot, "redirect_sites": p.redirect_sites,
            "entries": {u.name: sorted({va for _, va in u.members}) for u in p.units},
            "resolved": [[n, s, src] for n, s, src in resolved]}
    write_if_changed(os.path.join(out, "plan.json"), json.dumps(plan, indent=1).encode())

    # A plain-text report and a symbol list for crash logs.
    by_src = {}
    for n, s, src in resolved:
        by_src.setdefault(src, []).append(n)
    cut_bytes = sum(u.ranges[0].end - u.ranges[0].start for u in p.units)
    rep = [f"xbe {xbe}",
           f"cut {len(p.units)} ranges, {cut_bytes:#x} bytes; {len(p.pure)} pure CRT functions kept",
           f"imports {len(imports)} ({p.interior} sites into the middle of a cut function)"]
    for src in ("lane", "glue", "host", "stub"):
        rep.append(f"  {src:5} {len(by_src.get(src, []))}")
    rep.append("")
    rep.append("source, bytes popped (~ read from its ret), references, name")
    for n, s, src in resolved:
        pop = pops[n]
        mark = "~" if n in guessed else " "
        rep.append(f"{src:5} {'?' if pop is None else pop:>3}{mark} {len(p.imports[n]):>4} {n}"
                   + (f" -> {s}" if s and s != n else ""))
    write_if_changed(os.path.join(out, "imports.txt"), ("\n".join(rep) + "\n").encode())
    syms = sorted(p.names.items())
    write_if_changed(os.path.join(out, "gdl.syms"),
                     "".join(f"{va:08x} {n}\n" for va, n in syms).encode())
    note("%d cut ranges, %d imports (lane %d, glue %d, host %d, stub %d)" % (
        len(p.units), len(imports), *(len(by_src.get(s, [])) for s in ("lane", "glue", "host", "stub"))))


def find_linker(arg):
    if arg:
        return arg
    if os.environ.get("GDL_LINK"):
        return os.environ["GDL_LINK"]
    vswhere = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                           "Microsoft Visual Studio", "Installer", "vswhere.exe")
    if os.path.exists(vswhere):
        vs = subprocess.run([vswhere, "-latest", "-products", "*", "-property", "installationPath"],
                            capture_output=True, text=True).stdout.strip()
        tools = os.path.join(vs, "VC", "Tools", "MSVC")
        if os.path.isdir(tools):
            for ver in sorted(os.listdir(tools), reverse=True):
                p = os.path.join(tools, ver, "bin", "Hostx64", "x86", "link.exe")
                if os.path.exists(p):
                    return p
    fail("no link.exe; pass --linker or set GDL_LINK")


def cmd_link(a):
    out = os.path.abspath(a.out)
    with open(os.path.join(out, "plan.json")) as f:
        plan = json.load(f)
    merge_symbols(out)
    x = Xbe.load(plan["xbe"])
    units = sp.plan(x, sp.load_splits(os.path.join(out, "splits.txt")))
    with open(os.path.join(out, "compiled.txt")) as f:
        cut = {l.strip() for l in f if l.strip()}

    asm_dir = os.path.join(out, "asm")
    split = os.path.join(DECOMP, "tools", "scripts", "split.py")
    stamp = os.path.join(out, "split.stamp")
    inputs = [plan["xbe"], os.path.join(out, "splits.txt"), SYMBOLS, OVERRIDES, split]
    if not os.path.exists(stamp) or any(os.path.getmtime(i) > os.path.getmtime(stamp)
                                        for i in inputs if os.path.exists(i)):
        args = [sys.executable, split, "--xbe", plan["xbe"], "--splits",
                os.path.join(out, "splits.txt"), "--symbols", SYMBOLS,
                "--compiled", os.path.join(out, "compiled.txt"), "--out", asm_dir,
                "--report", os.path.join(out, "relocs.txt"), "--stamp", stamp]
        if os.path.exists(OVERRIDES):
            args += ["--relocs", OVERRIDES]
        p = subprocess.run(args, capture_output=True, text=True)
        # Interior targets are imports here, so their notes are expected.
        sys.stdout.write("".join(l + "\n" for l in (p.stdout + p.stderr).splitlines()
                                 if "the C must define" not in l))
        if p.returncode:
            fail("split failed")

    names = sp.load_symbols(SYMBOLS)
    index = {n: k for k, n in enumerate(plan["imports"])}
    nimp = len(plan["imports"])

    def slot_of(va):
        # Offset of the slot in .gdlimp, relative to _gdl_slots (its start).
        return SLOT_SIZE * nimp + 4 * index[names[va]]

    fill_dir = os.path.join(out, "cut")
    os.makedirs(fill_dir, exist_ok=True)
    objs = []
    defined = set()
    for u in units:
        if u.name in cut:
            path = os.path.join(fill_dir, u.obj_name)
            defined.update(write_filler(path, x, u, plan["entries"][u.name], slot_of, names))
        else:
            path = os.path.join(asm_dir, u.obj_name)
            rename_sections(path, x)
        objs.append(path)
    thunks = os.path.join(out, "thunks.obj")
    write_thunk_object(thunks, plan["imports"], plan["boot"], plan["redirect_sites"], defined)
    objs.append(thunks)
    objs.append(os.path.abspath(a.hostlib))
    lst = os.path.join(out, "objs.txt")
    write_if_changed(lst, ("\n".join(objs) + "\n").encode())

    exe = os.path.join(out, "gdlboot.exe")
    link = os.path.join(DECOMP, "tools", "scripts", "link.py")
    first = sp.linked_sections(x)[0].vaddr
    p = subprocess.run([sys.executable, link, "--linker", find_linker(a.linker), "--objs", lst,
                        "--out", exe, "--base", f"{x.h['base']:#x}", "--first", f"{first:#x}",
                        "--", "/ENTRY:gdl_entry", "/SUBSYSTEM:CONSOLE",
                        "/STACK:0x400000"],
                       capture_output=True, text=True)
    sys.stdout.write(p.stdout + p.stderr)
    if p.returncode:
        fail("link failed")
    # Every original section must be where the XBE had it.
    pe = coff.PeImage.load(exe)
    bad = []
    for s in sp.linked_sections(x):
        q = pe.section(RENAME.get(s.name, s.name))
        if q is None or q.vaddr != s.vaddr or q.vsize < s.vsize:
            bad.append(f"{s.name} at {q.vaddr if q else 0:#x} size {q.vsize if q else 0:#x} "
                       f"(want {s.vaddr:#x} size {s.vsize:#x})")
    if bad:
        fail("sections moved: " + "; ".join(bad))
    note(f"{exe}: {len(objs) - 2} units, {len(plan['imports'])} imports; "
         f"sections at their XBE addresses")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    pr = sub.add_parser("prepare")
    pr.add_argument("--out", default=os.path.join(ROOT, "build", "boot"))
    pr.add_argument("--xbe")
    pr.add_argument("--lanes", nargs="*", help="the XDK lane libraries (.lib) gdlhost.dll links")
    pr.add_argument("--functional", nargs="*",
                    help="functions.txt lists of functions the functional C replaces (GDL_FUNCTIONAL_C)")
    lk = sub.add_parser("link")
    lk.add_argument("--out", default=os.path.join(ROOT, "build", "boot"))
    lk.add_argument("--hostlib", required=True, help="gdlhost.lib, the DLL's import library")
    lk.add_argument("--linker")
    a = ap.parse_args()
    if not os.path.isdir(os.path.join(DECOMP, "tools", "scripts")):
        fail("decomp/ is empty; run git submodule update --init")
    {"prepare": cmd_prepare, "link": cmd_link}[a.cmd](a)


if __name__ == "__main__":
    main()
