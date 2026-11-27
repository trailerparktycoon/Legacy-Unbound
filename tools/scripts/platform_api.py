#!/usr/bin/env python3
"""Count the platform calls the game makes, from the player's XBE and PDB.

    python3 tools/scripts/platform_api.py [--orig ~/repos/gdl-decomp/orig/xbox]

Reads shell3D.pdb (module list, source files, procedures and publics) and
default.xbe (code), with the names and addresses from
decomp/config/xbox/symbols.txt. Every direct call site (call rel32, a tail
jmp to a function start, call [kernel thunk]) is attributed to the module
of the caller and the callee. Prints markdown tables of names and counts
only, for docs/platform-api.md; nothing from the game is copied.

Needs capstone (pip install capstone). Indirect calls (vtables, function
pointers) are not counted.
"""

import argparse
import bisect
import collections
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from decomp_dir import decomp_dir  # GDL_DECOMP_DIR, else decomp/
sys.path.insert(0, os.path.join(decomp_dir(), "tools", "scripts"))

# --- PDB 2.00 (the old "JG" container with 16-bit page numbers) ---


class Pdb:
    MAGIC = b"Microsoft C/C++ program database 2.00\r\n\x1aJG\0\0"

    def __init__(self, path):
        with open(path, "rb") as f:
            d = f.read()
        if not d.startswith(self.MAGIC):
            sys.exit("platform_api: %s is not a PDB 2.00 file" % path)
        ps, = struct.unpack_from("<I", d, 44)
        root_size, = struct.unpack_from("<I", d, 52)
        n = (root_size + ps - 1) // ps
        root = b"".join(d[p * ps:(p + 1) * ps] for p in struct.unpack_from("<%dH" % n, d, 60))
        count, = struct.unpack_from("<H", root, 0)
        sizes = [struct.unpack_from("<I", root, 4 + 8 * i)[0] for i in range(count)]
        off = 4 + 8 * count
        self.streams = []
        for size in sizes:
            size = 0 if size == 0xFFFFFFFF else size
            k = (size + ps - 1) // ps
            pages = struct.unpack_from("<%dH" % k, root, off)
            off += 2 * k
            self.streams.append(b"".join(d[p * ps:(p + 1) * ps] for p in pages)[:size])
        self.dbi = self.streams[3]
        self.hdr = struct.unpack_from("<iIIHHHHHHiiiiiIIIHHI", self.dbi, 0)

    def modules(self):
        """[(module name, object or library path, stream, symbol bytes)]"""
        o, end, mods = 64, 64 + self.hdr[9], []
        while o < end:
            sn, cbs = struct.unpack_from("<HI", self.dbi, o + 34)
            q = self.dbi.index(b"\0", o + 64)
            name = self.dbi[o + 64:q].decode("latin-1")
            r = self.dbi.index(b"\0", q + 1)
            obj = self.dbi[q + 1:r].decode("latin-1")
            mods.append((name, obj, sn, cbs))
            o = (r + 4) & ~3
        return mods

    def contributions(self):
        """[(section, offset, size, module)] sorted by section and offset."""
        o = 64 + self.hdr[9]
        sc = self.dbi[o + 4:o + self.hdr[10]]
        return sorted(struct.unpack_from("<hxxiixxxxh", sc, i)[:4] for i in range(0, len(sc) - 27, 28))

    def source_files(self):
        o = 64 + sum(self.hdr[9:12])
        fi = self.dbi[o:o + self.hdr[12]]
        cm, = struct.unpack_from("<H", fi, 0)
        starts = struct.unpack_from("<%dH" % cm, fi, 4)
        counts = struct.unpack_from("<%dH" % cm, fi, 4 + 2 * cm)
        offs = struct.unpack_from("<%dI" % sum(counts), fi, 4 + 4 * cm)
        names = 4 + 4 * cm + 4 * sum(counts)
        out = []
        for i in range(cm):
            fs = []
            for j in range(counts[i]):
                q = names + offs[starts[i] + j]
                fs.append(fi[q + 1:q + 1 + fi[q]].decode("latin-1"))
            out.append(fs)
        return out

    def publics(self):
        """[(decorated name, section, offset)] from the symbol record stream."""
        s = self.streams[struct.unpack_from("<H", self.dbi, 20)[0]]
        o, out = 0, []
        while o + 4 <= len(s):
            ln, kind = struct.unpack_from("<HH", s, o)
            if kind == 0x1009:  # S_PUB32_ST
                off, seg = struct.unpack_from("<IH", s, o + 8)
                out.append((s[o + 15:o + 15 + s[o + 14]].decode("latin-1"), seg, off))
            if kind in (0x400, 0x401, 0x403, 0x404):
                # Reference records: the length leaves out the trailing name.
                q = o + 2 + ln
                o = (q + 1 + s[q] + 3) & ~3
            else:
                o += 2 + ln
        return out

    def procs(self, mods):
        """{name: [(module, length)]} for every procedure in the module streams."""
        out = collections.defaultdict(list)
        for i, (_, _, sn, cbs) in enumerate(mods):
            if sn == 0xFFFF:
                continue
            s, o = self.streams[sn][:cbs], 4
            while o + 4 <= len(s):
                ln, kind = struct.unpack_from("<HH", s, o)
                if ln < 2:
                    break
                if kind in (0x100A, 0x100B):  # S_LPROC32_ST, S_GPROC32_ST
                    length, = struct.unpack_from("<I", s, o + 16)
                    out[s[o + 40:o + 40 + s[o + 39]].decode("latin-1")].append((i, length))
                o += 2 + ln
        return out


# --- Which side of the port each module is on ---

# Source folders of the game objects, most specific first. "shared" is the
# PS2 code base; "layer" is what the Xbox build added on top of it.
FOLDERS = [
    ("code\\fakeps2", "layer", "fakeps2"),
    ("hardware.obj", "layer", "fakeps2"),
    ("bigape", "layer", "g3d"),
    ("_xbx_", "layer", "g3d"),
    ("shell3d", "layer", "shell3d"),
    ("g3dmain", "layer", "shell3d"),
    ("wmvplayer", "layer", "wmvplayer"),
    ("code\\iop", "shared", "iop"),
    ("pb_", "shared", "pb"),
    ("code\\mb", "shared", "mb"),
    ("code\\mov", "shared", "mov"),
    ("code\\game", "shared", "game"),
]


def module_side(mods, files, i):
    name, obj, _, _ = mods[i]
    if name != obj:
        return ("xdk", obj.split("\\")[-1].lower().replace(".lib", ""))
    src = [f.lower() for f in files[i] if re.search(r"\.(c|cpp)$", f, re.I)]
    key = src[0] if src else name.lower()
    for pat, side, group in FOLDERS:
        if pat in key:
            return (side, group)
    return ("shared", "game")


# Platform area of a callee, by name. First match wins.
AREAS = [
    ("pad", r"Pad|Mtap|XInput|XGetDevice|XInitDevices|ControlPad|Rumble"),
    ("audio", r"DirectSound|IDirectSound|sceSd|Sound"),
    ("movie", r"Movie|Wmv"),
    ("save", r"SaveGame|XFind|XCalculateSignature|DiskFreeSpace|XDeleteSave"),
    ("file", r"sceOpen|sceClose|sceRead|sceWrite|sceLseek|sceIoctl|sceFile|CreateFile|ReadFile|"
             r"WriteFile|CloseHandle|^_f(open|close|read|write|seek|tell)$"),
    ("timer", r"timeSetEvent|VSync|Alarm|^_time$|QueryPerformance|GetTickCount"),
    ("math", r"sceVu0|pbApply|pbScale|pbVec|^_(modf|floor|_ftol)$"),
    ("gfx", r"D3D|Direct3D|XGraphics|sceGs|sceDma|sceVif|RenderState|g3d"),
    ("os", r"."),
]


def area(name):
    for a, pat in AREAS:
        if re.search(pat, name):
            return a
    return "os"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--orig", default=os.path.expanduser("~/repos/gdl-decomp/orig/xbox"),
                    help="folder with the player's default.xbe and shell3D.pdb")
    ap.add_argument("--symbols", default=os.path.join(decomp_dir(), "config", "xbox", "symbols.txt"))
    args = ap.parse_args()
    try:
        import capstone
    except ImportError:
        sys.exit("platform_api: needs capstone (pip install capstone)")
    import xbe

    def find(name):
        for f in os.listdir(args.orig):
            if f.lower() == name:
                return os.path.join(args.orig, f)
        sys.exit("platform_api: no %s in %s" % (name, args.orig))

    pdb = Pdb(find("shell3d.pdb"))
    mods, files = pdb.modules(), pdb.source_files()
    sc = pdb.contributions()
    keys = [(s, o) for s, o, _, _ in sc]

    def module_at(seg, off):
        i = bisect.bisect_right(keys, (seg, off)) - 1
        if i >= 0 and sc[i][0] == seg and sc[i][1] <= off < sc[i][1] + sc[i][2]:
            return sc[i][3]
        return None

    by_public = {}
    for name, seg, off in pdb.publics():
        m = module_at(seg, off)
        if m is not None:
            by_public.setdefault(name, m)
    procs = pdb.procs(mods)

    funcs = []  # (va, size, name, (side, group))
    for line in open(args.symbols):
        m = re.match(r"(\S+) = (\S+):0x([0-9A-F]+); // type:function size:0x([0-9A-F]+)", line)
        if not m:
            continue
        name, sec, va, size = m.group(1), m.group(2), int(m.group(3), 16), int(m.group(4), 16)
        base = re.sub(r"(@0x[0-9A-Fa-f]+|_[0-9A-F]{8})$", "", name)
        mi = by_public.get(base)
        if mi is None:  # statics have no public; match by name and size
            cand = procs.get(base) or procs.get(base.lstrip("_")) or []
            cand = [c for c in cand if c[1] == size] or cand
            mi = cand[0][0] if cand else None
        side = module_side(mods, files, mi) if mi is not None else ("xdk", sec.lower())
        funcs.append((va, size, name, side))
    funcs.sort()
    by_start = {f[0]: f for f in funcs}

    image = xbe.Xbe.load(find("default.xbe"))
    thunk = image.kernel_thunk()
    cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    calls = collections.Counter()      # (caller side, callee side, callee)
    unnamed = collections.Counter()    # (caller side, section)
    for va, size, name, side in funcs:
        sec = image.section_at(va)
        code = sec.data[va - sec.vaddr:va - sec.vaddr + size]
        for ins in cs.disasm(code, va):
            b = ins.bytes
            if b[0] in (0xE8, 0xE9) and ins.mnemonic in ("call", "jmp"):
                t = int(ins.op_str, 16)
                if va <= t < va + size or (b[0] == 0xE9 and t not in by_start):
                    continue
                if t in by_start:
                    calls[(side, by_start[t][3], by_start[t][2])] += 1
                else:
                    s = image.section_at(t)
                    unnamed[(side, s.name if s else "?")] += 1
            elif b[:2] == b"\xff\x15":
                slot, = struct.unpack_from("<I", b, 2)
                if thunk <= slot < thunk + 4 * 512:
                    calls[(side, ("xdk", "xboxkrnl"), "kernel import %d" % ((slot - thunk) // 4))] += 1

    # Summary: calls between sides.
    edges = collections.Counter()
    for (a, b, _), n in calls.items():
        if a[0] != "xdk" and a != b and not (a[0] == b[0] == "shared"):
            edges[(a, b)] += n
    print("## Calls across the boundary\n")
    print("| Caller | Callee | Calls |\n| --- | --- | ---: |")
    for (a, b), n in sorted(edges.items(), key=lambda e: -e[1]):
        print("| %s:%s | %s:%s | %d |" % (a + b + (n,)))
    print("\nUnnamed callees (CRT holes and folded stubs): %s\n" % ", ".join(
        "%s:%s -> %s %d" % (a[0], a[1], s, n) for (a, s), n in unnamed.most_common() if a[0] != "xdk"))

    # The platform API: callees outside the shared code, called from
    # shared code or from the Xbox layer.
    rows = collections.defaultdict(lambda: [0, 0, set()])
    for (a, b, callee), n in calls.items():
        if a[0] == "xdk" or b[0] == "shared" or (a[0] == "layer" and b[0] == "layer"):
            continue
        r = rows[(b, callee)]
        r[0 if a[0] == "shared" else 1] += n
        r[2].add(a[1])
    for ar in [a for a, _ in AREAS]:
        sel = [(k, v) for k, v in rows.items() if area(k[1]) == ar]
        if not sel:
            continue
        print("## %s: %d functions, %d calls\n" % (ar, len(sel), sum(v[0] + v[1] for _, v in sel)))
        print("| Function | Defined in | From shared | From layer | Callers |")
        print("| --- | --- | ---: | ---: | --- |")
        for (b, callee), v in sorted(sel, key=lambda kv: (-(kv[1][0] + kv[1][1]), kv[0][1])):
            print("| `%s` | %s:%s | %d | %d | %s |" % (callee, b[0], b[1], v[0], v[1], ", ".join(sorted(v[2]))))
        print()


if __name__ == "__main__":
    main()
