#!/usr/bin/env python3
"""Turn a player's crash report into functions and lines (docs/symbols.md).

    python tools/symbolize.py crash-20261128-101500.txt [more reports]
    python tools/symbolize.py fatal.txt --version 1.2.0 --platform switch
    python tools/symbolize.py crash.txt --fetch          # symbols from the private draft release
    python tools/symbolize.py --self-test

It reads the reports the game writes: src/game/win_crash.c (the PC's
crash-*.txt), src/game/linux_crash.c (Linux), src/platform/switch/nx_crash.c
(the Switch) and src/game/fatal_log.c (fatal.txt on any of them). The
version comes from the report's "version" line, else from last-run.log,
gdl.log or previous-run.log beside it (the settings folder, where the game
writes its reports), else --version. That version's symbols come from
--symbols (default build/symbols/<version>, as tools/release.py keeps them;
--fetch downloads them from the draft release symbols-v<version> of the
private repository first).

Each address given as module+0xoffset (or "(+0x...)", the game's own
module) is resolved in the stored binary with that module's file name, so
a report whose paths had the home folder replaced (<home>) still matches.
Addresses and offsets are used as they are. Resolvers, the first found:
llvm-symbolizer for everything; dbghelp (Windows) for gdl.exe's PDB;
addr2line for Linux's ELF; devkitA64's aarch64-none-elf-addr2line for the
Switch's gdl.elf. The report is printed again with " => function
(file:line)" after each address resolved.
"""

import argparse
import ctypes
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import binid  # noqa: E402

SYMBOLS_REPO = "trailerparktycoon/gdl-port"
SYMBOLS_LIST = "SYMBOLS.txt"
MAIN = {"windows": "gdl.exe", "linux": "gdl", "switch": "gdl.nro", "mac": "gdl"}
# An arm64 macOS executable's __TEXT starts here (mac_crash.c's offsets
# are from the loaded image's header, its slide taken out).
MAC_TEXT = 0x100000000
# The run before's log too: a start after a crash moves the log there.
SIBLING_LOGS = ("last-run.log", "gdl.log", "previous-run.log")

VERSION_RE = re.compile(r"^(?:gdl: (?:crash|fatal): |gdl: )?version (\S+)\s*$", re.M)
# "<16 hex digits> module+0xoffset" (win_crash.c, linux_crash.c).
MOD_RE = re.compile(r"\b([0-9a-fA-F]{16}) ([A-Za-z0-9_<][^\s+(]*)\+0x([0-9a-fA-F]+)")
# "(+0xoffset)" in the game's module (nx_crash.c, fatal_log.c).
OWN_RE = re.compile(r"\(\+0x([0-9a-fA-F]+)\)")
BUILD_ID_RE = re.compile(r"^build id ([0-9a-f]+)\s*$", re.M)


class SymError(Exception):
    pass


def find_version(text, path):
    m = VERSION_RE.search(text)
    if m:
        return m.group(1), "the report"
    folder = os.path.dirname(os.path.abspath(path))
    for n in SIBLING_LOGS:
        p = os.path.join(folder, n)
        try:
            with open(p, encoding="utf-8", errors="replace") as f:
                found = VERSION_RE.findall(f.read())
        except OSError:
            continue
        if found:
            return found[-1], n
    return None, None


def find_platform(text, path):
    if "gdl crash report" in text or BUILD_ID_RE.search(text) or re.search(r"^esr [0-9A-F]{8}", text, re.M):
        return "switch"
    if re.search(r"gdl\.exe(\+0x| base )", text):
        return "windows"
    # mac_crash.c: Linux's lines, with arm64 registers (esr, x0-x28).
    if re.search(r"^gdl: crash:\s+esr [0-9a-f]{8} far ", text, re.M):
        return "mac"
    if re.search(r" gdl\+0x|gdl: crash: gdl at ", text):
        return "linux"
    # fatal.txt: MSVC prints %p as bare hex, glibc and newlib as 0x...
    frames = re.findall(r"#\d+ (\S+) \(\+0x", text)
    if frames:
        if not frames[0].startswith("0x"):
            return "windows"
        hint = ""
        folder = os.path.dirname(os.path.abspath(path))
        for n in SIBLING_LOGS:
            try:
                with open(os.path.join(folder, n), encoding="utf-8", errors="replace") as f:
                    hint += f.read(1 << 16)
            except OSError:
                pass
        if "64-bit Windows game build" in hint:
            return "windows"
        if "sdmc:" in hint or "Switch" in hint:
            return "switch"
        if re.match(r"0x5[5-6][0-9a-f]{10}$", frames[0]):
            return "linux"
        return "switch"
    return None


def addresses(text, platform):
    """[(line index, module file name, offset)] in the report's order."""
    out = []
    for i, line in enumerate(text.splitlines()):
        m = MOD_RE.search(line)
        if m:
            mod = re.split(r"[\\/]", m.group(2))[-1]
            out.append((i, mod, int(m.group(3), 16)))
            continue
        m = OWN_RE.search(line)
        if m:
            out.append((i, MAIN[platform], int(m.group(1), 16)))
    return out


def load_symbols(folder):
    """binary name (lower case) -> list of rows {file, binary, sha, id}."""
    path = os.path.join(folder, SYMBOLS_LIST)
    if not os.path.isfile(path):
        raise SymError("no %s in %s" % (SYMBOLS_LIST, folder))
    rows = {}
    with open(path, encoding="ascii", errors="replace") as f:
        for ln in f:
            if ln.startswith("#") or not ln.strip():
                continue
            sha, rel, binary, bsha, ident = ln.rstrip("\n").split("  ")
            rows.setdefault(binary.lower(), []).append(
                {"file": os.path.join(folder, *rel.split("/")), "rel": rel, "binary": binary,
                 "sha": bsha, "id": ident})
    return rows


def fetch(version, root, gh=None):
    gh = gh or shutil.which("gh")
    if not gh:
        raise SymError("gh isn't installed; download symbols-%s.zip from the draft release by hand" % version)
    tag = "symbols-v" + version
    tmp = tempfile.mkdtemp(prefix="gdl-symbols-")
    try:
        p = subprocess.run([gh, "release", "download", tag, "--repo", SYMBOLS_REPO, "--pattern", "*.zip",
                            "--dir", tmp], capture_output=True, text=True)
        if p.returncode:
            raise SymError("gh release download %s failed: %s" % (tag, p.stderr.strip()))
        for z in glob.glob(os.path.join(tmp, "*.zip")):
            with zipfile.ZipFile(z) as zf:
                for n in zf.namelist():
                    parts = n.replace("\\", "/").split("/")
                    if parts[0] != version or ".." in parts or n.startswith("/"):
                        raise SymError("%s holds %s, outside %s/; not unpacking" % (z, n, version))
                zf.extractall(root)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return os.path.join(root, version)


def tool(*names):
    for n in names:
        p = shutil.which(n)
        if p:
            return p
    return None


def devkit_addr2line():
    for base in (os.environ.get("DEVKITPRO"), r"C:\devkitPro", "/opt/devkitpro"):
        if not base:
            continue
        for exe in ("aarch64-none-elf-addr2line.exe", "aarch64-none-elf-addr2line"):
            p = os.path.join(base, "devkitA64", "bin", exe)
            if os.path.isfile(p):
                return p
    return tool("aarch64-none-elf-addr2line")


def run_llvm(sym, obj, addrs):
    p = subprocess.run([sym, "--obj=" + obj, "--functions=linkage", "--demangle", "--inlining=false"]
                       + ["0x%x" % a for a in addrs], capture_output=True, text=True)
    blocks = [b for b in p.stdout.strip().split("\n\n")]
    out = []
    for b in blocks:
        lines = b.strip().splitlines()
        out.append((lines[0], lines[1]) if len(lines) >= 2 else ("??", "??:0"))
    return out + [("??", "??:0")] * (len(addrs) - len(out))


def run_addr2line(exe, obj, addrs):
    p = subprocess.run([exe, "-a", "-f", "-C", "-e", obj] + ["0x%x" % a for a in addrs],
                       capture_output=True, text=True)
    out, cur = [], None
    for ln in p.stdout.splitlines():
        if re.match(r"^0x[0-9a-f]+$", ln):
            cur = []
            out.append(cur)
        elif cur is not None:
            cur.append(ln.strip())
    return [(c[0], c[1]) if len(c) >= 2 else ("??", "??:0") for c in out]


class Dbghelp:
    """dbghelp.dll on Windows: an image and its PDB loaded at its own base,
    no process involved."""
    SYMOPT = 0x2 | 0x10 | 0x200 | 0x80000   # UNDNAME, LOAD_LINES, FAIL_CRITICAL_ERRORS, NO_PROMPTS

    def __init__(self, exe, info):
        self.d = ctypes.WinDLL("dbghelp")
        self.h = ctypes.c_void_p(0x67646C)
        d = self.d
        d.SymSetOptions.argtypes = [ctypes.c_uint32]
        d.SymInitializeW.argtypes = [ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_int]
        d.SymLoadModuleExW.restype = ctypes.c_uint64
        d.SymLoadModuleExW.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_wchar_p,
                                       ctypes.c_uint64, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32]
        d.SymFromAddrW.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.POINTER(ctypes.c_uint64),
                                   ctypes.c_void_p]
        d.SymGetLineFromAddrW64.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.POINTER(ctypes.c_uint32),
                                            ctypes.c_void_p]
        d.SymCleanup.argtypes = [ctypes.c_void_p]
        d.SymSetOptions(self.SYMOPT)
        if not d.SymInitializeW(self.h, os.path.dirname(exe), 0):
            raise SymError("SymInitialize failed")
        self.base = info["base"]
        if not d.SymLoadModuleExW(self.h, None, exe, None, self.base, info["size"], None, 0):
            d.SymCleanup(self.h)
            raise SymError("dbghelp couldn't load %s" % exe)

    def resolve(self, offsets):
        class LINE(ctypes.Structure):
            _fields_ = [("SizeOfStruct", ctypes.c_uint32), ("Key", ctypes.c_void_p),
                        ("LineNumber", ctypes.c_uint32), ("FileName", ctypes.c_wchar_p),
                        ("Address", ctypes.c_uint64)]
        out = []
        for off in offsets:
            a = self.base + off
            buf = ctypes.create_string_buffer(88 + 2 * 1024)
            ctypes.c_uint32.from_buffer(buf, 0).value = 88       # sizeof(SYMBOL_INFOW)
            ctypes.c_uint32.from_buffer(buf, 80).value = 1024    # MaxNameLen
            disp = ctypes.c_uint64(0)
            if self.d.SymFromAddrW(self.h, a, ctypes.byref(disp), buf):
                n = ctypes.c_uint32.from_buffer(buf, 76).value
                name = ctypes.wstring_at(ctypes.addressof(buf) + 84, n) + "+0x%x" % disp.value
            else:
                name = "??"
            line = LINE()
            line.SizeOfStruct = ctypes.sizeof(LINE)
            ld = ctypes.c_uint32(0)
            where = "%s:%d" % (line.FileName, line.LineNumber) if self.d.SymGetLineFromAddrW64(
                self.h, a, ctypes.byref(ld), ctypes.byref(line)) else "??:0"
            out.append((name, where))
        return out

    def close(self):
        self.d.SymCleanup(self.h)


def resolve(platform, row, offsets):
    """[(function, file:line)] for each offset in the stored binary."""
    f = row["file"]
    sym = tool("llvm-symbolizer")
    if platform == "windows":
        exe = f if f.lower().endswith(".exe") else None
        if not exe:
            raise SymError("no stored image for %s" % row["binary"])
        if sym:
            info = binid.pe_info(exe)
            return run_llvm(sym, exe, [info["base"] + o for o in offsets])
        if os.name != "nt":
            raise SymError("PDBs need llvm-symbolizer off Windows")
        d = Dbghelp(exe, binid.pe_info(exe))
        try:
            return d.resolve(offsets)
        finally:
            d.close()
    if platform == "mac":
        # The dSYM's DWARF file, at the executable's link-time addresses.
        if sym:
            return run_llvm(sym, f, [MAC_TEXT + o for o in offsets])
        atos = tool("atos")
        if not atos:
            raise SymError("no llvm-symbolizer or atos (run it on a Mac, or install LLVM)")
        p = subprocess.run([atos, "-o", f, "-l", hex(MAC_TEXT)] + [hex(MAC_TEXT + o) for o in offsets],
                           capture_output=True, text=True)
        out = []
        for ln in p.stdout.splitlines():
            m = re.match(r"(.+?) \(in [^)]*\) \((.+)\)$", ln.strip())
            out.append((m.group(1), m.group(2)) if m else (ln.strip() or "??", "??:0"))
        return out + [("??", "??:0")] * (len(offsets) - len(out))
    if sym:
        return run_llvm(sym, f, offsets)
    a2l = devkit_addr2line() if platform == "switch" else tool("addr2line")
    if not a2l:
        raise SymError("no %s found" % ("aarch64-none-elf-addr2line (devkitA64)" if platform == "switch"
                                        else "addr2line or llvm-symbolizer (run it in Linux or WSL)"))
    return run_addr2line(a2l, f, offsets)


def pick_row(rows, platform, module):
    """The stored file for a module, by its file name."""
    cands = rows.get(module.lower(), [])
    if platform == "windows":
        cands = [r for r in cands if r["rel"].lower().endswith(".exe")]
    elif platform == "switch":
        cands = [r for r in cands if r["rel"].endswith(".elf")]
    elif platform == "mac":
        cands = [r for r in cands if r["rel"].startswith("mac/")]
    else:
        cands = [r for r in cands if r["rel"].startswith("linux/")]
    return cands[0] if cands else None


def symbolize(path, a, resolver=resolve, out=sys.stdout):
    with open(path, encoding="utf-8", errors="replace") as f:
        text = f.read()
    version, where = (a.version, "--version") if a.version else find_version(text, path)
    platform = a.platform or find_platform(text, path)
    if not platform:
        raise SymError("%s: no crash or fatal report lines to read (--platform windows|linux|switch?)" % path)
    if not version:
        raise SymError("%s: no version in it or in %s beside it; give --version" % (path, " or ".join(
            SIBLING_LOGS)))
    if version == "dev":
        raise SymError("%s is from a dev build: no release symbols; use the build folder's own PDB/ELF" % path)
    folder = a.symbols
    if folder and not os.path.isfile(os.path.join(folder, SYMBOLS_LIST)):
        folder = os.path.join(folder, version)
    if not folder:
        root = os.path.join(ROOT, "build", "symbols")
        folder = os.path.join(root, version)
        if a.fetch and not os.path.isfile(os.path.join(folder, SYMBOLS_LIST)):
            folder = fetch(version, root, getattr(a, "gh", None))
    rows = load_symbols(folder)
    print("symbolize: %s: version %s (from %s), %s, symbols %s" % (path, version, where, platform, folder),
          file=out)
    if platform == "switch":
        m = BUILD_ID_RE.search(text)
        row = pick_row(rows, platform, "gdl.nro")
        if m and row and not binid.nro_matches(m.group(1).ljust(64, "0"), row["id"].split(":", 1)[1]):
            print("symbolize: WARNING: the report's build id %s isn't %s's %s; the lines below may be wrong"
                  % (m.group(1), row["rel"], row["id"]), file=out)
    found = addresses(text, platform)
    by_mod = {}
    for i, mod, off in found:
        by_mod.setdefault(mod, []).append((i, off))
    notes = {}
    for mod, items in by_mod.items():
        row = pick_row(rows, platform, mod)
        if not row:
            continue                    # a system or third-party module
        res = resolver(platform, row, [off for _, off in items])
        for (i, _), (fn, loc) in zip(items, res):
            notes[i] = "%s (%s)" % (fn, loc)
    lines = text.splitlines()
    for i, ln in enumerate(lines):
        print(ln + ("  => " + notes[i] if i in notes else ""), file=out)
    return len(notes)


def self_test():
    """Each platform's report shape, the version from the report, from
    last-run.log beside it and from --version, a <home> path, a module
    without symbols, and the Switch's build id check."""
    import io
    tmp = tempfile.mkdtemp(prefix="gdl-symbolize-test-")
    try:
        sym = os.path.join(tmp, "symbols", "1.2.0")
        os.makedirs(sym)
        rows = [("pc/gdl.exe", "gdl.exe", "pdb:00"), ("pc/gdl.pdb", "gdl.exe", "pdb:00"),
                ("switch/gdl.elf", "gdl.nro", "build-id:" + "ab" * 20),
                ("linux/gdl", "gdl", "build-id:" + "cd" * 20),
                ("mac/gdl.dSYM/Contents/Resources/DWARF/gdl", "gdl", "uuid:" + "A" * 8)]
        with open(os.path.join(sym, SYMBOLS_LIST), "w") as f:
            f.write("# test\n")
            for rel, b, ident in rows:
                f.write("%s  %s  %s  %s  %s\n" % ("0" * 64, rel, b, "1" * 64, ident))
        calls = []

        def fake(platform, row, offsets):
            calls.append((platform, row["rel"], list(offsets)))
            return [("fn_%x" % o, "src/x.c:%d" % o) for o in offsets]

        reports = {
            "win": ("gdl: crash: access violation (0xC0000005) on thread 7\n"
                    "gdl: crash: version 1.2.0\n"
                    "gdl: crash: gdl.exe base 00007ff6a0000000\n"
                    "gdl: crash: pc  00007ff6a0012345 gdl.exe+0x12345\n"
                    "gdl: crash:   #0  00007ff6a0012345 gdl.exe+0x12345\n"
                    "gdl: crash:   #1  00007ffb10001000 ntdll.dll+0x1000\n"
                    "gdl: crash:   #2  00007ff6a0000500 <home>\\Games\\gdl.exe+0x500\n",
                    "windows", "pc/gdl.exe", [0x12345, 0x12345, 0x500]),
            "linux": ("gdl: crash: SIGSEGV (access violation), signal 11 code 1\n"
                      "gdl: crash: version 1.2.0\n"
                      "gdl: crash: gdl at 000055d0c0000000\n"
                      "gdl: crash: rip 000055d0c0001234 gdl+0x1234\n"
                      "gdl: crash:   #0  00007f0000002000 libc.so.6+0x2000\n", "linux", "linux/gdl", [0x1234]),
            "mac": ("gdl: crash: SIGSEGV (access violation), signal 11 code 2\n"
                    "gdl: crash: version 1.2.0\n"
                    "gdl: crash: gdl at 0000000102340000\n"
                    "gdl: crash:   esr 92000006 far 0000000000000010\n"
                    "gdl: crash:   x0  0000000000000000\n"
                    "gdl: crash: pc 0000000102345678 gdl+0x5678\n"
                    "gdl: crash:   #0  0000000102345678 gdl+0x5678\n"
                    "gdl: crash:   #1  000000019a000000 libsystem_c.dylib+0x1000\n",
                    "mac", "mac/gdl.dSYM/Contents/Resources/DWARF/gdl", [0x5678, 0x5678]),
            "nx": ("gdl crash report\nreason: data abort or other exception (0x101)\n"
                   "module base 0000000008000000 size 1000000\nbuild id " + "ab" * 20 + "\nversion 1.2.0\n\n"
                   "pc   0000000008001000  (+0x1000)\nlr   0000000008002000  (+0x2000)\n"
                   "sp   0000000010000000\n", "switch", "switch/gdl.elf", [0x1000, 0x2000]),
        }
        for name, (text, plat, rel, offs) in reports.items():
            p = os.path.join(tmp, name, "crash-20261128-000000.txt")
            os.makedirs(os.path.dirname(p))
            with open(p, "w") as f:
                f.write(text)
            calls.clear()
            buf = io.StringIO()
            ns = argparse.Namespace(version=None, platform=None, symbols=os.path.join(tmp, "symbols"), fetch=False)
            n = symbolize(p, ns, resolver=fake, out=buf)
            assert calls == [(plat, rel, offs)], (name, calls)
            assert n == len(offs), (name, n)
            assert "version 1.2.0 (from the report), %s" % plat in buf.getvalue(), buf.getvalue()
            assert "=> fn_%x (src/x.c:%d)" % (offs[0], offs[0]) in buf.getvalue()
        # fatal.txt with the version only in last-run.log beside it (Windows %p).
        d = os.path.join(tmp, "fatal")
        os.makedirs(d)
        with open(os.path.join(d, "fatal.txt"), "w") as f:
            f.write("the game stopped with an error: boom\ngdl: fatal:   #0 00007FF6A0001000 (+0x1000)\n")
        with open(os.path.join(d, "last-run.log"), "w") as f:
            f.write("gdl: version 1.2.0\ngdl: 64-bit Windows game build (the Switch's C)\n")
        calls.clear()
        buf = io.StringIO()
        symbolize(os.path.join(d, "fatal.txt"), argparse.Namespace(version=None, platform=None,
                  symbols=sym, fetch=False), resolver=fake, out=buf)
        assert calls == [("windows", "pc/gdl.exe", [0x1000])], calls
        assert "(from last-run.log)" in buf.getvalue()
        # No version anywhere: refused; --version gives it.
        with open(os.path.join(d, "last-run.log"), "w") as f:
            f.write("nothing\n")
        try:
            symbolize(os.path.join(d, "fatal.txt"), argparse.Namespace(version=None, platform=None, symbols=sym,
                      fetch=False), resolver=fake, out=io.StringIO())
            raise AssertionError("no version, not refused")
        except SymError as e:
            print("refused as it should: %s" % e)
        calls.clear()
        symbolize(os.path.join(d, "fatal.txt"), argparse.Namespace(version="1.2.0", platform="windows",
                  symbols=sym, fetch=False), resolver=fake, out=io.StringIO())
        assert calls == [("windows", "pc/gdl.exe", [0x1000])], calls
        # A Switch report from another build: warned.
        p = os.path.join(tmp, "nx2", "crash.txt")
        os.makedirs(os.path.dirname(p))
        with open(p, "w") as f:
            f.write(reports["nx"][0].replace("ab" * 20, "ee" * 20))
        buf = io.StringIO()
        symbolize(p, argparse.Namespace(version=None, platform=None, symbols=sym, fetch=False),
                  resolver=fake, out=buf)
        assert "WARNING: the report's build id" in buf.getvalue()
        print("symbolize.py self-test: PASS")
        return 0
    except (AssertionError, SymError) as e:
        print("symbolize.py self-test: FAIL %r" % e)
        return 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("reports", nargs="*")
    ap.add_argument("--version", help="the build's version, when the report and its logs don't say")
    ap.add_argument("--platform", choices=("windows", "linux", "switch", "mac"))
    ap.add_argument("--symbols", help="a symbols folder (with SYMBOLS.txt) or their root "
                                      "(default build/symbols/<version>)")
    ap.add_argument("--fetch", action="store_true",
                    help="download the version's symbols from %s's draft release first" % SYMBOLS_REPO)
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if not a.reports:
        ap.error("give one or more crash reports")
    rc = 0
    for p in a.reports:
        try:
            if symbolize(p, a) == 0:
                print("symbolize: %s: nothing resolved (no address in the game's own modules)" % p)
        except (SymError, binid.BinError, OSError) as e:
            print("symbolize: " + str(e), file=sys.stderr)
            rc = 1
    return rc


if __name__ == "__main__":
    sys.exit(main())
