#!/usr/bin/env python3
"""The symbol table for canonical game images (src/game/canon.c, docs/livecopy.md).

A canonical image lists the game's globals by name, not by address, so two
builds (MSVC, gcc, clang) that hold the same game state write the same
bytes. This reads the linked program's own symbols after the link and
writes a table beside it (gdl.canon), one line a symbol:

    canon 2
    anchor <hex>                 gdl_canon_anchor's link-time address
    build <hex>                  the program's build id
    <class> <hex addr> <size> <key>

The table that ships (gdl.canon) holds no names: each key is the 64-bit
FNV-1a hash of the name below (UTF-8, offset 0xcbf29ce484222325, prime
0x100000001b3), as 16 lowercase hex digits, so a release carries no debug
symbols. The same table with the names (gdl.canon.names, -n) stays in the
build folder for canon_diff.py and debugging; the game hashes a name it
reads, so either table gives the same images.

The build id is the one the program carries, which the game reads from
itself at start and must find here, so a table left from another build is
never used (canon.c, load_table): a PE's CodeView PDB GUID (16 bytes, as
stored) and age (4 bytes, little-endian); an ELF's GNU build-id note, which
on the Switch elf2nro copies into gdl.nro's header.

class: D the game's .data (gdld, gdl_data), B its .bss (gdlb, gdl_bss) and
the sound queue (SOUND_QUEUE), F a function, R any other named data
(read-only tables, the platform's globals), each with its link-time address
(an RVA on PE). Keys are the symbol's name; a file-local symbol is
"unit:name" (the unit is the object's base name without extension) and a
function's static "unit:name@n", n counting that name's function statics in
the unit in address order... as far as two compilers agree; the table's users
report what they can't map. Lines are sorted by class, then key.

  canon_syms.py pe <exe> <pdb> -o <table> [-n <names>]   MSVC (a /Zi build's PDB)
  canon_syms.py elf <elf> -o <table> [-n <names>]         gcc or clang, ELF
  canon_syms.py macho <binary> -o <table> [-n <names>]    clang, Mach-O (its debug map)

A Mach-O symbol has no size and no unit, so the macho reader takes each
symbol's unit from the debug map (the N_SO before its N_FUN or N_STSYM) and
each variable's size from its DWARF, through lldb's Python (`xcrun lldb
-P`), which follows the debug map into the objects. The build tree's
objects must still be there. Its build id is the LC_UUID (16 bytes).
"""
import argparse
import os
import re
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import binid  # noqa: E402  (tools/binid.py)

ANCHOR = "gdl_canon_anchor"


def fnv1a64(name):
    h = 0xcbf29ce484222325
    for b in name.encode("utf-8"):
        h = ((h ^ b) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return h

# Globals in the game's sections that hold no game state: each console's
# own drawing, sound, file and logging state, which two builds (or two
# consoles) never agree on and a copy must not carry. They go in the table
# as R (other data), so pointers to them still resolve by name, but not in
# an image's globals: a restore keeps this console's own.
NOT_GAME = re.compile(r"^(?:"
                      r"double_buf|vinit_static|HILITE_END_INV"  # the renderer's frame buffers and caches
                      r"|pb_window\.2:vinit_static@\d+"
                      r"|fdb"  # pb_frame's debug block (struct PBFRAMEDEBUG)
                      r"|DcsLoadData"  # the sound bank loader's slots
                      r"|player\.16b?:tag_\w+@\d+"  # WriteName's player tags: draw-only, and in two units
                      r"|stubs:seen@\d+|stub_log:\w+(?:@\d+)?"  # the port's stub log and watchdog
                      # GDL_START_WAVE's flags (patches.txt), each console's own start: clang
                      # shrinks them to a byte on Android, so their sizes differ between builds
                      r"|gamemain\.11:(?:gdl_start_wave_skipped|first@\d+)"
                      r"|g_3dhal|view_flag|skiped_nodes|sort_objects|sort_object_count|MboxCounts|pbColorClamp"  # the renderer's: HAL, draw tree culling, draw sort, blit stats, the GS colour clamp (written, never read)
                      r"|AudioArgs|tbuf|lbl_00BED374"  # the sound driver's request words, sounds.c's name buffer, the stream part playing
                      r")$")

# The other way round: the game's queue of sounds to play one after another.
# Its unit is the sound side's (gamedata_sections.py), whose data an image
# leaves out, but a level ends only once the queue has drained, so an image
# carries it (netstate.c's audio_queue_state does the same for a snapshot).
SOUND_QUEUE = ("audioQue", "audQuePos", "audQueEndtime")


def plain_cpp(name):
    """A C++ function's name without its decoration, so MSVC's
    ?f@@YAHPEAUPSYS@@@Z and gcc's _Z1fP4PSYS are both f (no namespaces or
    classes in the game's C++)."""
    m = re.match(r"^\?([A-Za-z_][A-Za-z0-9_]*)@@", name)
    if m:
        return m.group(1)
    m = re.match(r"^_ZL?(\d+)", name)  # L: a static's
    if m:
        n = int(m.group(1))
        return name[m.end():m.end() + n]
    return name


def fstatic(name):
    """A function static's own name: gcc's x.1234, clang's f.x (f.x.1 when
    the function has two), else None."""
    m = re.match(r"^([A-Za-z_]\w*)\.(\d+)$", name)
    if m:
        return m.group(1)
    m = re.match(r"^[A-Za-z_]\w*\.([A-Za-z_]\w*)(?:\.\d+)?$", name)
    return m.group(1) if m else None


def unit_of(path):
    base = re.split(r"[\\/]", path)[-1]
    return re.sub(r"\.(c|o|obj|cpp|cc)$", "", re.sub(r"\.(o|obj)$", "", base))


# ---- PE + PDB ----------------------------------------------------------------

class Msf:
    def __init__(self, data):
        if not data.startswith(b"Microsoft C/C++ MSF 7.00\r\n\x1aDS\0\0\0"):
            raise SystemExit("canon_syms: not an MSF 7 PDB")
        self.d = data
        bs, _fpm, _nb, ndir, _u, bmap = struct.unpack_from("<6I", data, 32)
        self.bs = bs
        nblocks = (ndir + bs - 1) // bs
        dirblocks = struct.unpack_from("<%dI" % nblocks, data, bmap * bs)
        dirdata = b"".join(data[b * bs:(b + 1) * bs] for b in dirblocks)[:ndir]
        n = struct.unpack_from("<I", dirdata, 0)[0]
        sizes = struct.unpack_from("<%dI" % n, dirdata, 4)
        off = 4 + 4 * n
        self.streams = []
        for s in sizes:
            if s == 0xFFFFFFFF:
                self.streams.append((0, ()))
                continue
            k = (s + bs - 1) // bs
            blocks = struct.unpack_from("<%dI" % k, dirdata, off)
            off += 4 * k
            self.streams.append((s, blocks))

    def stream(self, i):
        size, blocks = self.streams[i]
        return b"".join(self.d[b * self.bs:(b + 1) * self.bs] for b in blocks)[:size]


def numeric(b, o):
    v = struct.unpack_from("<H", b, o)[0]
    if v < 0x8000:
        return v, o + 2
    fmt = {0x8000: "<b", 0x8001: "<h", 0x8002: "<H", 0x8003: "<i", 0x8004: "<I", 0x8009: "<q", 0x800A: "<Q"}[v]
    return struct.unpack_from(fmt, b, o + 2)[0], o + 2 + struct.calcsize(fmt)


def cstr(b, o):
    e = b.index(b"\0", o)
    return b[o:e].decode("latin-1"), e + 1


PRIM = {0x03: 0, 0x10: 1, 0x20: 1, 0x68: 1, 0x69: 1, 0x70: 1, 0x71: 2, 0x7A: 2, 0x7B: 4, 0x11: 2, 0x21: 2,
        0x72: 2, 0x73: 2, 0x12: 4, 0x22: 4, 0x74: 4, 0x75: 4, 0x13: 8, 0x23: 8, 0x76: 8, 0x77: 8, 0x40: 4,
        0x41: 8, 0x42: 8, 0x30: 1, 0x31: 2, 0x32: 4, 0x33: 8}


class Types:
    def __init__(self, tpi):
        _ver, hsize, self.lo, self.hi, nbytes = struct.unpack_from("<5I", tpi, 0)
        self.recs = []
        o = hsize
        end = hsize + nbytes
        while o < end:
            ln, kind = struct.unpack_from("<HH", tpi, o)
            self.recs.append((kind, tpi[o + 4:o + 2 + ln]))
            o += 2 + ln
        self.byname = {}
        for i, (kind, b) in enumerate(self.recs):
            if kind in (0x1504, 0x1505, 0x1506):
                size, name = self._sized(kind, b)
                props = struct.unpack_from("<H", b, 2)[0]
                if not props & 0x80:
                    self.byname[name] = size

    @staticmethod
    def _sized(kind, b):
        o = 16 if kind in (0x1504, 0x1505) else 8
        size, o = numeric(b, o)
        name, _ = cstr(b, o)
        return size, name

    def size(self, ti, depth=0):
        if ti < self.lo:
            if ti & 0x0F00:
                return 8
            return PRIM.get(ti & 0xFF)
        if depth > 50 or ti >= self.hi:
            return None
        kind, b = self.recs[ti - self.lo]
        if kind == 0x1001:  # LF_MODIFIER
            return self.size(struct.unpack_from("<I", b, 0)[0], depth + 1)
        if kind == 0x1002:  # LF_POINTER
            return (struct.unpack_from("<I", b, 4)[0] >> 13) & 0x3F
        if kind == 0x1503:  # LF_ARRAY
            return numeric(b, 8)[0]
        if kind in (0x1504, 0x1505, 0x1506):
            size, name = self._sized(kind, b)
            props = struct.unpack_from("<H", b, 2)[0]
            return self.byname.get(name) if props & 0x80 else size
        if kind == 0x1507:  # LF_ENUM
            return self.size(struct.unpack_from("<I", b, 4)[0], depth + 1)
        return None


def pe_sections(exe):
    d = open(exe, "rb").read()
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec, = struct.unpack_from("<H", d, pe + 6)
    optsz, = struct.unpack_from("<H", d, pe + 20)
    o = pe + 24 + optsz
    secs = []
    for i in range(nsec):
        name = d[o:o + 8].rstrip(b"\0").decode("latin-1")
        vsize, va = struct.unpack_from("<II", d, o + 8)
        ch, = struct.unpack_from("<I", d, o + 36)
        secs.append((name, va, vsize, ch))
        o += 40
    return secs


def pe_table(exe, pdb):
    secs = pe_sections(exe)
    msf = Msf(open(pdb, "rb").read())
    types = Types(msf.stream(2))
    dbi = msf.stream(3)
    (_sig, _ver, _age, _gsi, _bn, _psi, _pdv, symrec, _rb, modsz, _scs, _sms, _sis, _tsm, _mfc, _odh, _ec, _fl,
     _mach, _pad) = struct.unpack_from("<iIIHHHHHHiiiiiIiiHHI", dbi, 0)
    out = []  # (class, rva, size, key)
    data = {}  # key -> {rva: [class, sizes]}
    pubs = {}  # public data symbols: the address the linker resolved each name to

    def where(seg, off):
        if seg < 1 or seg > len(secs):
            return None, None
        name, va, vsize, ch = secs[seg - 1]
        return name, va + off

    def add_data(seg, off, ti, key):
        name, rva = where(seg, off)
        if name is None:
            return
        # The sound side's and the texture manager's sections (gdsd, gdsb)
        # are never in an image, but the game points into them: R.
        cls = {"gdld": "D", "gdlb": "B"}.get(name, "R")
        # A global can have several records (a unit that declares it as an
        # array of unknown size, `extern char x[]`): the largest size wins.
        size = types.size(ti) or 0
        if size:
            data.setdefault(key, {}).setdefault(rva, [cls, set()])[1].add(size)

    def add_func(seg, off, key):
        key = plain_cpp(key)
        name, rva = where(seg, off)
        if name is not None and secs[seg - 1][3] & 0x20000000:
            out.append(("F", rva, 0, key))

    # The modules: file statics (S_LDATA32), function statics, procs.
    o = 64
    end = 64 + modsz
    while o < end:
        sym_stream, = struct.unpack_from("<H", dbi, o + 34)
        sym_bytes, = struct.unpack_from("<I", dbi, o + 36)
        modname, q = cstr(dbi, o + 64)
        objname, q = cstr(dbi, q)
        o = (q + 3) & ~3
        if sym_stream == 0xFFFF:
            continue
        unit = unit_of(modname or objname)
        s = msf.stream(sym_stream)
        p = 4
        depth = 0
        proc = None
        fstat = {}
        while p < sym_bytes:
            ln, kind = struct.unpack_from("<HH", s, p)
            b = s[p + 4:p + 2 + ln]
            p += 2 + ln
            if kind in (0x110F, 0x1110, 0x1146, 0x1147):  # S_[LG]PROC32[_ID]
                off, seg = struct.unpack_from("<IH", b, 28)
                name, _ = cstr(b, 35)
                if depth == 0:
                    proc = name
                    add_func(seg, off, name if kind in (0x1110, 0x1147) else unit + ":" + name)
                depth += 1
            elif kind in (0x1103, 0x1102, 0x1104):  # S_BLOCK32, S_THUNK32, S_WITH32
                # (not 0x1105, S_UNAMESPACE: a C++ unit's `using namespace`
                # opens no scope, and counting it hid every static after it)
                depth += 1
            elif kind == 0x0006:  # S_END
                depth -= 1
                if depth == 0:
                    proc = None
            elif kind in (0x110C, 0x110D):  # S_LDATA32, S_GDATA32
                ti, off, seg = struct.unpack_from("<IIH", b, 0)
                name, _ = cstr(b, 10)
                if kind == 0x110D:
                    add_data(seg, off, ti, name)
                elif depth:
                    fstat.setdefault(name, []).append((seg, off, ti))
                else:
                    add_data(seg, off, ti, unit + ":" + name)
        for name, lst in fstat.items():
            for n, (seg, off, ti) in enumerate(sorted(lst, key=lambda t: (t[0], t[1]))):
                add_data(seg, off, ti, "%s:%s@%d" % (unit, name, n))

    # The global symbols: S_GDATA32 not in a module stream.
    s = msf.stream(symrec)
    p = 0
    while p + 4 <= len(s):
        ln, kind = struct.unpack_from("<HH", s, p)
        b = s[p + 4:p + 2 + ln]
        p += 2 + ln
        if kind == 0x110D:
            ti, off, seg = struct.unpack_from("<IIH", b, 0)
            name, _ = cstr(b, 10)
            add_data(seg, off, ti, name)
        elif kind == 0x110E:  # S_PUB32: functions with no proc record
            flags, off, seg = struct.unpack_from("<IIH", b, 0)
            name, _ = cstr(b, 10)
            if flags & 2:  # cvpsfFunction
                add_func(seg, off, name)
            else:
                pubs[name] = where(seg, off)[1]
    # Records of several sizes (a unit that declares a 4-byte global as a
    # bigger array): the largest that ends before the next symbol.
    # A name defined twice (a build linked with /FORCE over a duplicate
    # definition) is the one the linker resolved it to: its public symbol.
    starts = sorted({a for v in data.values() for a in v} | {r[1] for r in out})
    import bisect
    for key, at in data.items():
        rva = pubs.get(key, min(at))
        cls = at[rva][0] if rva in at else next(iter(at.values()))[0]
        sizes = at[rva][1] if rva in at else set()
        if len(at) > 1 or not sizes:
            # Defined twice: the other is a data stub at a placeholder size
            # (switch_stubs.py); the smallest record is the variable's own.
            sizes = {min(set().union(*(v[1] for v in at.values())))}
        i = bisect.bisect_right(starts, rva)
        gap = starts[i] - rva if i < len(starts) else None
        fit = [z for z in sizes if gap is None or z <= gap]
        out.append((cls, rva, max(fit) if fit else min(sizes), key))
    return out


# ---- ELF ---------------------------------------------------------------------

def elf_table(path):
    d = open(path, "rb").read()
    if d[:4] != b"\x7fELF" or d[4] != 2:
        raise SystemExit("canon_syms: not a 64-bit ELF")
    shoff, = struct.unpack_from("<Q", d, 0x28)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", d, 0x3A)
    secs = []
    for i in range(shnum):
        nm, typ, flags, addr, off, size, link = struct.unpack_from("<IIQQQQI", d, shoff + i * shentsize)
        secs.append([nm, typ, flags, addr, off, size, link])
    shstr = secs[shstrndx]
    for s in secs:
        s[0], _ = cstr(d, shstr[4] + s[0])
    symtab = next((s for s in secs if s[1] == 2), None)
    if symtab is None:
        raise SystemExit("canon_syms: no .symtab (stripped?)")
    strtab = secs[symtab[6]]
    out = []
    unit = ""
    fstat = {}
    for k in range(symtab[5] // 24):
        nm, info, _other, shndx, value, size = struct.unpack_from("<IBBHQQ", d, symtab[4] + k * 24)
        name, _ = cstr(d, strtab[4] + nm)
        typ, bind = info & 15, info >> 4
        if typ == 4:  # STT_FILE
            unit = unit_of(name)
            continue
        if shndx == 0 or shndx >= 0xFF00 or not name:
            continue
        sec = secs[shndx][0]
        key = plain_cpp(name) if bind != 0 else unit + ":" + plain_cpp(name)
        if typ == 2:  # STT_FUNC
            out.append(("F", value, 0, key))
        elif typ == 1 and size:  # STT_OBJECT
            cls = {"gdl_data": "D", "gdl_bss": "B"}.get(sec, "R")
            fs = fstatic(name)
            if bind == 0 and fs:
                fstat.setdefault((cls, unit, fs), []).append((value, size))
                continue
            out.append((cls, value, size, key))
    for (cls, u, name), lst in fstat.items():
        for n, (value, size) in enumerate(sorted(lst)):
            out.append((cls, value, size, "%s:%s@%d" % (u, name, n)))
    return out

# ---- Mach-O ------------------------------------------------------------------

# lldb's own Python (Xcode's), run apart: it reads each name's variables
# from the DWARF the debug map points at and prints "<addr> <size>".
LLDB_SIZES = r"""
import sys
sys.path.insert(0, sys.argv[1])
import lldb
dbg = lldb.SBDebugger.Create()
tgt = dbg.CreateTarget(sys.argv[2])
m = tgt.GetModuleAtIndex(0)
for name in sys.stdin.read().split():
    vals = m.FindGlobalVariables(tgt, name, 100000)
    for i in range(vals.GetSize()):
        v = vals.GetValueAtIndex(i)
        print("%x %d" % (v.GetAddress().GetFileAddress(), v.GetByteSize()))
"""


def macho_sizes(path, names):
    """{address: size} from the variables' DWARF, or {} without lldb."""
    import subprocess
    try:
        lib = subprocess.run(["xcrun", "lldb", "-P"], capture_output=True, text=True, check=True).stdout.strip()
        p = subprocess.run(["xcrun", "python3", "-I", "-c", LLDB_SIZES, lib, os.path.abspath(path)],
                           input="\n".join(sorted(names)), capture_output=True, text=True, timeout=900,
                           cwd=os.path.dirname(os.path.abspath(path)))
    except (OSError, subprocess.SubprocessError) as e:
        print("canon_syms: no lldb (%s): sizes from the gaps between symbols" % e)
        return {}
    sizes = {}
    for line in p.stdout.splitlines():
        a, _, z = line.partition(" ")
        if z.isdigit() and int(z):
            sizes.setdefault(int(a, 16), set()).add(int(z))
    if not sizes:
        print("canon_syms: lldb found no variables (%s): sizes from the gaps between symbols" %
              p.stderr.strip()[-200:])
    return sizes


def macho_table(path):
    d = open(path, "rb").read()
    magic, _cpu, _sub, _ft, ncmds, _sz, _fl, _r = struct.unpack_from("<8I", d, 0)
    if magic != 0xFEEDFACF:
        raise SystemExit("canon_syms: not a 64-bit Mach-O (a universal binary? give it one slice)")
    o = 32
    secs = [None]  # n_sect counts from 1
    symtab = None
    for _ in range(ncmds):
        cmd, size = struct.unpack_from("<II", d, o)
        if cmd == 0x19:  # LC_SEGMENT_64
            nsects, = struct.unpack_from("<I", d, o + 64)
            for k in range(nsects):
                q = o + 72 + 80 * k
                sect = d[q:q + 16].rstrip(b"\0").decode("latin-1")
                seg = d[q + 16:q + 32].rstrip(b"\0").decode("latin-1")
                addr, ssize = struct.unpack_from("<QQ", d, q + 32)
                flags, = struct.unpack_from("<I", d, q + 64)
                secs.append((seg, sect, addr, ssize, flags))
        elif cmd == 0x2:  # LC_SYMTAB
            symtab = struct.unpack_from("<4I", d, o + 8)
        o += size
    if symtab is None:
        raise SystemExit("canon_syms: no LC_SYMTAB (stripped?)")
    symoff, nsyms, stroff, _strsize = symtab

    def cut(name):  # C names carry a leading underscore on Mach-O
        return name[1:] if name.startswith("_") else name

    unit = ""
    unit_at = {}  # address -> the unit the debug map puts it in
    syms = []  # (address, n_sect, external, name)
    for k in range(nsyms):
        strx, typ, sect, _desc, value = struct.unpack_from("<IBBHQ", d, symoff + 16 * k)
        name, _ = cstr(d, stroff + strx)
        if typ & 0xE0:  # a stab: the debug map
            if typ == 0x64:  # N_SO: a unit's directory, then its file; empty ends it
                if name and not name.endswith("/"):
                    unit = unit_of(name)
            elif typ in (0x24, 0x26) and name:  # N_FUN, N_STSYM
                unit_at.setdefault(value, unit)
            continue
        if (typ & 0x0E) != 0x0E or not sect or not name:  # N_SECT only
            continue
        syms.append((value, sect, bool(typ & 0x01), name))

    starts = sorted({s[0] for s in syms} | {sec[2] + sec[3] for sec in secs[1:]})
    import bisect

    def gap(a):
        i = bisect.bisect_right(starts, a)
        return starts[i] - a if i < len(starts) else 0

    data = [s for s in syms if not secs[s[1]][4] & 0x80000400]  # not S_ATTR_(PURE|SOME)_INSTRUCTIONS
    names = set()
    for _a, _s, _e, name in data:
        names.add(cut(name))
        fs = fstatic(cut(name))
        if fs:
            names.add(fs)
    sizes = macho_sizes(path, names)

    out = []
    fstat = {}
    for value, sect, ext, name in syms:
        seg, sname = secs[sect][:2]
        plain = plain_cpp(cut(name))
        u = unit_at.get(value, "?")
        key = plain if ext else u + ":" + plain
        if secs[sect][4] & 0x80000400:
            out.append(("F", value, 0, key))
            continue
        cls = {"__gdl_data": "D", "__gdl_bss": "B"}.get(sname, "R") if seg == "__DATA" else "R"
        g = gap(value)
        size = max([z for z in sizes.get(value, ()) if not g or z <= g] or [g])
        if not size:
            continue
        fs = fstatic(cut(name))
        if not ext and fs:
            fstat.setdefault((cls, u, fs), []).append((value, size))
            continue
        out.append((cls, value, size, key))
    for (cls, u, name), lst in fstat.items():
        for n, (value, size) in enumerate(sorted(lst)):
            out.append((cls, value, size, "%s:%s@%d" % (u, name, n)))
    return out



def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("fmt", choices=("pe", "elf", "macho"))
    ap.add_argument("files", nargs="+")
    ap.add_argument("-o", required=True)
    ap.add_argument("-n", dest="names", help="also write the table with names (for canon_diff.py)")
    a = ap.parse_args()
    if a.fmt == "pe" and (len(a.files) < 2 or not os.path.exists(a.files[1])):
        print("canon_syms: no PDB (a build without debug symbols): no table")
        return 0
    rows = (pe_table(*a.files[:2]) if a.fmt == "pe" else elf_table(a.files[0]) if a.fmt == "elf" else
            macho_table(a.files[0]))
    try:
        if a.fmt == "pe":
            info = binid.pe_info(a.files[0])
            build = (info["guid_bytes"] + struct.pack("<I", info["age"])).hex()
        elif a.fmt == "elf":
            build = binid.elf_info(a.files[0])["build_id"]
        else:
            uuids = binid.macho_uuids(open(a.files[0], "rb").read())
            if len(uuids) != 1:
                raise binid.BinError("%d Mach-O slices: give it one" % len(uuids))
            build = next(iter(uuids)).replace("-", "").lower()  # the 16 bytes as stored
    except binid.BinError as e:
        raise SystemExit("canon_syms: %s" % e)
    if not build:
        raise SystemExit("canon_syms: %s has no build id (link with --build-id)" % a.files[0])
    rows = [("R" if r[0] in "DB" and NOT_GAME.match(r[3]) else r[0],) + tuple(r[1:]) for r in rows]
    rows = [("B" if r[0] == "R" and r[3] in SOUND_QUEUE else r[0],) + tuple(r[1:]) for r in rows]
    anchor = [r for r in rows if r[0] == "F" and r[3] == ANCHOR]
    if not anchor:
        raise SystemExit("canon_syms: %s not found" % ANCHOR)
    # One row a key: a key seen twice (two statics the unit names alike, or a
    # PDB's duplicate records) keeps its first address and drops the others.
    rows.sort(key=lambda r: (r[0], r[3], r[1]))
    uniq, dup = [], 0
    for r in rows:
        if uniq and uniq[-1][0] == r[0] and uniq[-1][3] == r[3]:
            dup += uniq[-1][1] != r[1]
            continue
        uniq.append(r)
    seen = {}
    for cls, _addr, _size, key in uniq:
        h = fnv1a64(key)
        if seen.setdefault((cls, h), key) != key:
            raise SystemExit("canon_syms: %s and %s hash alike (%016x)" % (seen[(cls, h)], key, h))

    def write(path, hashed):
        tmp = path + ".tmp"
        lines = sorted("%s %x %d %s\n" % (cls, addr, size, "%016x" % fnv1a64(key) if hashed else key)
                       for cls, addr, size, key in uniq)
        with open(tmp, "w", newline="\n") as f:
            f.write("canon 2\nanchor %x\nbuild %s\n" % (anchor[0][1], build))
            f.writelines(lines)
        os.replace(tmp, path)

    write(a.o, True)
    if a.names:
        write(a.names, False)
    counts = {c: sum(1 for r in uniq if r[0] == c) for c in "DBFR"}
    print("canon_syms: %s: %d data, %d bss, %d functions, %d other; %d keys seen twice at two addresses" %
          (os.path.basename(a.o), counts["D"], counts["B"], counts["F"], counts["R"], dup))


if __name__ == "__main__":
    sys.exit(main())
