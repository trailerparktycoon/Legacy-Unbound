#!/usr/bin/env python3
"""Map shell3D.pdb functions to their addresses in the retail default.xbe.

The PDB comes from a sibling link made about two hours after the retail
image (see docs/recon/pdb.md), so its addresses do not apply to the XBE.
The code is laid out in the same order, though, and most functions kept
their exact size. This tool finds each PDB function in the XBE:

1. Anchors. Every PDB function is tried at every XBE function start whose
   next boundary leaves exactly the function's length. A candidate must
   decode, have every line-record offset on an instruction boundary and
   fit its FPO frame (locals size, saved registers). The heaviest chain
   that keeps PDB order and XBE order is kept (weighted LIS), and a lone
   fit with too little evidence of its own is dropped.
2. Propagation. A PDB neighbour of a matched function is tried at the
   address the PDB layout predicts, which finds functions whose start the
   boundary scan missed.
3. Hole fill. Exact fits in any order inside the XBE ranges still left,
   for COMDATs the retail link placed out of order.

Confidence: high for a fit inside a run of neighbours at the same
relative place, or a lone fit with strong evidence; medium otherwise.
--control scrambles the line and frame records among the functions first
and shows how much would map by chance.

Anything else stays unmatched and is listed, never guessed. The output is
names and addresses only; no bytes from the game are written.

Inputs are DIA2Dump text dumps of the PDB (Windows; --pdb writes any that
are missing):
    dia2dump -s   shell3D.pdb > s.txt      functions, thunks, modules
    dia2dump -l   shell3D.pdb > l.txt      line records
    dia2dump -dbg shell3D.pdb > dbg.txt    FPO and section header streams
    dia2dump -p   shell3D.pdb > p.txt      publics (decorated names)
    dia2dump -f   shell3D.pdb > f.txt      source files per module (areas)
"""

import argparse
import bisect
import collections
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import areas  # noqa: E402

try:
    import capstone
except ImportError:
    sys.exit('pdbmap: needs capstone (pip install capstone)')

PAD = (0xCC, 0x90)
# Sections that hold code in both images, matched by name.
CODE_SECTIONS = ('.text', 'D3D', 'D3DX', 'XGRPH', 'DSOUND', 'WMVDEC', 'XPP')


# ---------------------------------------------------------------- PDB side

class Func:
    __slots__ = ('name', 'sig', 'sec', 'off', 'size', 'module', 'lines',
                 'fpo', 'static', 'thunk', 'idx', 'xbe', 'xsize', 'conf', 'how')

    def __init__(self, name, sig, sec, off, size, module, static, thunk):
        self.name, self.sig, self.sec, self.off = name, sig, sec, off
        self.size, self.module, self.static, self.thunk = size, module, static, thunk
        self.lines = []
        self.fpo = None
        self.xbe = None
        self.xsize = None   # XBE size when it differs from the PDB's
        self.conf = None
        self.how = None


DUMPS = {'s.txt': '-s', 'l.txt': '-l', 'dbg.txt': '-dbg', 'p.txt': '-p', 'f.txt': '-f'}


def make_dumps(exe, pdb, dia):
    import subprocess
    os.makedirs(dia, exist_ok=True)
    for name, flag in DUMPS.items():
        out = os.path.join(dia, name)
        if not os.path.exists(out):
            with open(out, 'wb') as fh:
                subprocess.run([exe, flag, pdb], stdout=fh, check=True)


def read_dumps(dia):
    def path(n):
        p = os.path.join(dia, n)
        if not os.path.exists(p):
            sys.exit('pdbmap: missing %s (see the docstring for the dumps)' % p)
        return p

    # Section headers: index (1-based) -> (name, rva, vsize).
    secs = {}
    fpo = {}
    with open(path('dbg.txt'), encoding='latin1') as fh:
        stream = None
        for ln in fh:
            m = re.match(r'Stream: (\w+)\(', ln)
            if m:
                stream = m.group(1)
                continue
            if stream not in ('SECTIONHEADERS', 'FPO') or ' - ' not in ln:
                continue
            raw = bytes(int(b, 16) for b in ln.split('|')[0].replace('-', ' ').split())
            if stream == 'SECTIONHEADERS' and len(raw) == 40:
                name = raw[:8].rstrip(b'\0').decode('latin1')
                vsize, rva = struct.unpack_from('<II', raw, 8)
                secs[len(secs) + 1] = (name, rva, vsize)
            elif stream == 'FPO' and len(raw) == 16:
                start, size, locs, params, bits = struct.unpack('<IIIHH', raw)
                fpo[start] = dict(size=size, locals=locs * 4, params=params * 4,
                                  prolog=bits & 0xFF, regs=(bits >> 8) & 7,
                                  bp=bool(bits & 0x400), frame=bits >> 14)

    publics = {}
    with open(path('p.txt'), encoding='latin1') as fh:
        for ln in fh:
            # 'PublicSymbol: [rva][sec:off] decorated(undecorated)'
            m = re.match(r'PublicSymbol: \[([0-9A-F]+)\]\[[0-9A-F]+:[0-9A-F]+\] ([^(\s]+)', ln)
            if m:
                publics.setdefault(int(m.group(1), 16), m.group(2))

    funcs = []
    module = None
    rx_fn = re.compile(r'Function\s+: (\w+), \[([0-9A-F]+)\]\[([0-9A-F]+):([0-9A-F]+)\], '
                       r'len = ([0-9A-F]+), (.*)')
    rx_th = re.compile(r'Thunk\s+: \[([0-9A-F]+)\]\[([0-9A-F]+):([0-9A-F]+)\], target (\S+)')
    seen = set()
    with open(path('s.txt'), encoding='latin1') as fh:
        for ln in fh:
            if ln.startswith('** Module: '):
                module = ln[11:].strip()
                continue
            m = rx_fn.match(ln)
            if m:
                rva = int(m.group(2), 16)
                if rva in seen:
                    continue
                seen.add(rva)
                sig = m.group(6).strip()
                name = publics.get(rva) or short_name(sig)
                f = Func(name, sig, int(m.group(3), 16), int(m.group(4), 16),
                         int(m.group(5), 16), module, rva not in publics, False)
                f.fpo = fpo.get(rva)
                funcs.append((rva, f))
                continue
            m = rx_th.match(ln)
            if m:
                rva = int(m.group(1), 16)
                if rva in seen:
                    continue
                seen.add(rva)
                name = publics.get(rva) or m.group(4)
                funcs.append((rva, Func(name, 'thunk to ' + m.group(4), int(m.group(2), 16),
                                        int(m.group(3), 16), 6, module, False, True)))

    # Line records: attach each line start to the function that holds it.
    funcs.sort(key=lambda t: t[0])
    starts = [r for r, _ in funcs]
    with open(path('l.txt'), encoding='latin1') as fh:
        for ln in fh:
            m = re.match(r'\s*line \d+ at \[([0-9A-F]+)\]', ln)
            if not m:
                continue
            rva = int(m.group(1), 16)
            i = bisect.bisect_right(starts, rva) - 1
            if i >= 0:
                r, f = funcs[i]
                if rva < r + f.size:
                    f.lines.append(rva - r)
    for _, f in funcs:
        f.lines = sorted(set(f.lines))
    return secs, [f for _, f in funcs]


def short_name(sig):
    """The bare name of an undecorated signature such as
    'static void Foo(struct bar *)' -> 'Foo'."""
    s = re.sub(r'\(.*$', '', sig) if '(' in sig and 'operator' not in sig else sig
    s = s.split()[-1] if s.split() else sig
    return s.lstrip('*&')


# ---------------------------------------------------------------- XBE side

class Xbe:
    def __init__(self, path):
        d = open(path, 'rb').read()
        if d[:4] != b'XBEH':
            sys.exit('pdbmap: %s is not an XBE' % path)
        self.data = d
        self.base, = struct.unpack_from('<I', d, 0x104)
        nsec, sech = struct.unpack_from('<II', d, 0x11C)
        self.secs = {}
        for i in range(nsec):
            o = sech - self.base + i * 56
            fl, va, vsz, raw, rsz, nameaddr = struct.unpack_from('<6I', d, o)
            n = nameaddr - self.base
            name = d[n:d.index(b'\0', n)].decode('latin1')
            self.secs[name] = (va, vsz, raw, rsz)

    def code(self, name):
        va, vsz, raw, rsz = self.secs[name]
        return va, self.data[raw:raw + min(vsz, rsz)]


class Code:
    """One XBE code section: bytes, decoded instructions and start evidence."""

    def __init__(self, name, va, buf, md):
        self.name, self.va, self.buf, self.md = name, va, buf, md
        self.end = va + len(buf)
        self.cache = {}

    def b(self, a):
        return self.buf[a - self.va]

    def decode(self, x, length):
        """Decode length bytes from x. Returns (offsets, flow, full):
        instruction offsets, the offset just past the last ret or jmp, and
        whether the decode ended exactly at length. A switch table after
        the code stops a clean decode, so callers may accept a decode that
        ends early after a ret or jmp. Cached per (x, length)."""
        key = (x, length)
        r = self.cache.get(key)
        if r is not None:
            return r
        o = x - self.va
        chunk = self.buf[o:o + length]
        offs = []
        pos = flow = 0
        for (addr, size, mnem, ops) in self.md.disasm_lite(chunk, 0):
            offs.append(addr)
            pos = addr + size
            if mnem in ('ret', 'jmp'):
                flow = pos
        r = (offs, flow, pos == length)
        self.cache[key] = r
        return r

    def pad_end(self, y):
        """Strip padding bytes that sit before boundary y."""
        e = y
        while e > self.va and self.b(e - 1) in PAD and (y - e) < 16:
            e -= 1
        return e


def scan_starts(codes, xbe):
    """Function-start evidence across all code sections: call targets,
    code pointers in data sections, 16-aligned
    addresses after padding or a return (weak) and, for packed library
    sections, every address after a ret or jmp (after)."""
    calls = {}   # call target -> call sites
    weak = set()
    after = set()
    def in_code(t):
        for c in codes.values():
            if c.va <= t < c.end:
                return c
        return None
    for c in codes.values():
        md = c.md
        pos = 0
        n = len(c.buf)
        while pos < n:
            last = pos
            for (addr, size, mnem, ops) in md.disasm_lite(c.buf[pos:], c.va + pos):
                if mnem == 'call' and size == 5 and c.buf[addr - c.va] == 0xE8:
                    t = (addr + 5 + struct.unpack_from('<i', c.buf, addr - c.va + 1)[0]) & 0xFFFFFFFF
                    if in_code(t):
                        calls.setdefault(t, []).append(addr)
                elif mnem in ('ret', 'jmp'):
                    after.add(addr + size)
                last = addr + size - c.va
            pos = max(last, pos) + 1 if last <= pos else last
        for a in range(c.va + 16 - (c.va % 16 or 16), c.end, 16):
            if a <= c.va:
                continue
            p = c.b(a - 1)
            if c.b(a) in PAD:
                continue
            if p in PAD or p == 0xC3:
                weak.add(a)
            elif a - 3 >= c.va and c.b(a - 3) == 0xC2:
                weak.add(a)
            elif a - 5 >= c.va and c.b(a - 5) == 0xE9:
                weak.add(a)
        weak.add(c.va)
    pointers = set()
    for name, (va, vsz, raw, rsz) in xbe.secs.items():
        if name in codes:
            continue
        blob = xbe.data[raw:raw + min(vsz, rsz)]
        for o in range(0, len(blob) - 3, 4):
            t, = struct.unpack_from('<I', blob, o)
            if in_code(t):
                pointers.add(t)
    return calls, pointers, weak, after


# ---------------------------------------------------------------- matching

def fpo_ok(code, f, x, offs):
    """Check the XBE prolog against the PDB's FPO record. The recorded
    prolog holds the stack allocation and the first pushes; the compiler
    moves later pushes into the body (shrink-wrapping), so the saved
    registers can only be bounded, not counted. EBP is often a general
    register here, so the frame flag is not checked. An SEH frame's three
    pushes count as locals."""
    fp = f.fpo
    if fp is None or fp['frame'] != 0:
        return True
    pro = fp['prolog']
    if pro and pro not in offs and pro != f.size:
        return False
    pushed = 0
    sub = None
    seh = 0
    o = x - code.va
    for (addr, size, mnem, ops) in code.md.disasm_lite(code.buf[o:o + pro], 0):
        if mnem == 'push' and ops in ('ebx', 'esi', 'edi', 'ebp'):
            pushed += 1
        elif 'fs:[0]' in ops:
            seh = 12   # push -1; push handler; push old fs:[0]
        elif mnem == 'push' and ops == 'ecx' and sub is None:
            sub = 4   # a 4-byte frame is allocated with push ecx
        elif mnem == 'sub' and ops.startswith('esp, ') and sub is None:
            try:
                sub = int(ops[5:], 0)
            except ValueError:
                return False
    if pushed > fp['regs']:
        return False
    if sub is not None:
        sub += seh
    if fp['locals'] and sub != fp['locals']:
        # Large frames call __chkstk (mov eax, n) instead of sub esp.
        return sub is None and fp['locals'] >= 0x1000
    if not fp['locals'] and sub:
        return False
    return True


def verify(code, f, x, nxt_ok):
    """True if PDB function f fits exactly at XBE address x. nxt_ok(e)
    says whether the end e may be followed by the next function."""
    if x < code.va or x + f.size > code.end:
        return False
    offs, flow, full = code.decode(x, f.size)
    if not full:
        # Data (a switch table) after the code: the code must end in a
        # ret or jmp and every line must start before it.
        if not flow or f.size - flow < 4:
            return False
        if not f.lines and flow < f.size // 2:
            return False
    offs = set(offs)
    for l in f.lines:
        if l not in offs:
            return False
    if not fpo_ok(code, f, x, offs):
        return False
    e = x + f.size
    # Everything from the end to the next 16-byte boundary is padding.
    a = (e + 15) & ~15
    for y in range(e, min(a, code.end)):
        if code.b(y) not in PAD:
            return nxt_ok(e)
    return True


def strength(f):
    """How much an exact fit of f proves, used as the chain weight."""
    w = f.size
    if len(f.lines) >= 2:
        w += 16 * len(f.lines)
    if f.fpo and (f.fpo['regs'] or f.fpo['locals']):
        w += 32
    if f.size < 16 and len(f.lines) < 2:
        w = 1
    return w


def best_chain(cands):
    """Weighted longest chain increasing in PDB index and XBE address with
    no overlap. cands: list of (pdb_index, x, end, weight)."""
    if not cands:
        return []
    coords = sorted(set([c[1] for c in cands] + [c[2] for c in cands]))
    pos = {v: i + 1 for i, v in enumerate(coords)}
    n = len(coords)
    tree = [(0, -1)] * (n + 1)

    def query(i):
        best = (0, -1)
        while i > 0:
            if tree[i][0] > best[0]:
                best = tree[i]
            i -= i & -i
        return best

    def update(i, v):
        while i <= n:
            if v[0] > tree[i][0]:
                tree[i] = v
            i += i & -i

    prev = [-1] * len(cands)
    score = [0] * len(cands)
    order = sorted(range(len(cands)), key=lambda k: (cands[k][0], cands[k][1]))
    k = 0
    while k < len(order):
        j = k
        idx = cands[order[k]][0]
        while j < len(order) and cands[order[j]][0] == idx:
            j += 1
        group = order[k:j]
        for c in group:
            s, p = query(pos[cands[c][1]])
            score[c] = s + cands[c][3]
            prev[c] = p
        for c in group:
            update(pos[cands[c][2]], (score[c], c))
        k = j
    c = max(range(len(cands)), key=lambda i: score[i])
    out = []
    while c >= 0:
        out.append(cands[c])
        c = prev[c]
    return out[::-1]


def map_section(code, fl, starts, strong):
    """Match the PDB functions fl (address order) to XBE section code."""
    st = sorted(s for s in starts if code.va <= s < code.end)
    stset = set(st)
    # Index every (start, length) that ends on a later boundary.
    by_len = collections.defaultdict(list)
    for i, x in enumerate(st):
        for y in st[i + 1:i + 48] + ([code.end] if i + 48 >= len(st) else []):
            e = code.pad_end(y)
            if e > x:
                by_len[e - x].append(x)
    def nxt_ok(e):
        return e in stset or e == code.end

    cands = []
    for i, f in enumerate(fl):
        f.idx = i
        for x in by_len.get(f.size, ()):
            if verify(code, f, x, nxt_ok):
                cands.append((i, x, x + f.size, strength(f)))
    chain = best_chain(cands)
    for (i, x, e, w) in chain:
        f = fl[i]
        f.xbe, f.how = x, 'anchor'
    while prune(fl):
        pass

    # Propagate along PDB neighbours at the PDB-predicted address.
    taken = sorted((f.xbe, f.xbe + f.size) for f in fl if f.xbe is not None)
    def free(x, e):
        k = bisect.bisect_right(taken, (x, 1 << 40)) - 1
        if k >= 0 and taken[k][1] > x:
            return False
        k += 1
        return k >= len(taken) or taken[k][0] >= e
    changed = True
    while changed:
        changed = False
        for i, f in enumerate(fl):
            if f.xbe is not None:
                continue
            for j in (i - 1, i + 1):
                if not 0 <= j < len(fl) or fl[j].xbe is None:
                    continue
                g = fl[j]
                xs = [g.xbe + (f.off - g.off)]
                if j < i:
                    # Padding may differ: also try right after g.
                    e = g.xbe + (g.xsize or g.size)
                    xs += [e, (e + 15) & ~15]
                for x in xs:
                    if (verify(code, f, x, nxt_ok) and free(x, x + f.size)
                            and order_ok(fl, i, x)):
                        f.xbe, f.how = x, 'neighbour'
                        bisect.insort(taken, (x, x + f.size))
                        changed = True
                        break
                if f.xbe is not None:
                    break

    hole_fill(code, fl, st, nxt_ok, strong)
    return fl


def holes(code, fl):
    """XBE ranges no mapped function covers, padding stripped, each with
    the PDB indices of the mapped functions on either side."""
    m = sorted((f.xbe, f.xbe + (f.xsize or f.size), f.idx) for f in fl if f.xbe is not None)
    out = []
    pos, left = code.va, -1
    for x, e, i in m + [(code.end, code.end, len(fl))]:
        if x > pos:
            s = pos
            while s < x and code.b(s) in PAD:
                s += 1
            t = code.pad_end(x)
            if t > s:
                out.append((s, t, left, i))
        if e > pos:
            pos, left = e, i
    return out


def hole_fill(code, fl, st, nxt_ok, strong):
    """Fill XBE holes left after the ordered pass with exact fits in any
    order: the linker did not always keep COMDAT order inside an object,
    so unmatched functions from the objects around a hole are tried at
    each start in it. A fit needs at least 8 bits of evidence of its own
    and must be the only fit at that start.

    A function whose code changed between the builds is paired only in
    the plainest case: it is the one PDB function between two mapped
    neighbours, the XBE hole between them is one function of close size
    (no call target or code pointer inside),
    and its prolog fits the FPO frame, which must allocate locals. Looser
    pairing by size and frame placed as many functions in the scrambled
    control as in the real run.
    """
    for _ in range(4):
        added = 0
        for s, t, a, b in holes(code, fl):
            mods = set(fl[k].module for k in (a, b) if 0 <= k < len(fl))
            pool = [f for f in fl if f.xbe is None and (
                max(a, 0) <= f.idx <= b or f.module in mods)]
            busy = s
            for x in [s] + [x for x in st if s < x < t]:
                if x < busy:
                    continue
                fits = [f for f in pool if f.xbe is None and x + f.size <= t
                        and evidence_bits(f) >= 8 and verify(code, f, x, nxt_ok)]
                if len(fits) == 1:
                    f = fits[0]
                    f.xbe, f.how = x, 'hole'
                    busy = x + f.size
                    added += 1
        if not added:
            break

    for s, t, a, b in holes(code, fl):
        if a < 0 or b >= len(fl) or b - a != 2 or fl[a + 1].xbe is not None:
            continue
        f = fl[a + 1]
        if [x for x in strong if s < x < t] or not (f.fpo and f.fpo['frame'] == 0
                                              and f.fpo['locals']):
            continue
        n = t - s
        offs, flow, full = code.decode(s, n)
        if size_close(f.size, n) and flow and fpo_ok(code, f, s, set(offs)):
            f.xbe, f.xsize, f.how = s, n, 'changed'


def size_close(a, b):
    return abs(a - b) <= max(8, 0.25 * max(a, b))


def order_ok(fl, i, x):
    for k in range(i - 1, -1, -1):
        if fl[k].xbe is not None:
            if fl[k].xbe >= x:
                return False
            break
    for k in range(i + 1, len(fl)):
        if fl[k].xbe is not None:
            if fl[k].xbe <= x:
                return False
            break
    return True


def evidence_bits(f):
    """Rough log2 odds that an exact fit of f is not chance: each line
    start that must fall on an instruction boundary is worth about 1.5
    bits, an FPO frame size that must equal the prolog's sub esp about 5."""
    bits = 1.5 * sum(1 for l in f.lines if l)
    if f.fpo and f.fpo['frame'] == 0:
        if f.fpo['locals']:
            bits += 5
        if f.fpo['prolog']:
            bits += 1
    return bits


def in_run(fl, i):
    """True if a PDB neighbour of fl[i] sits at the same relative place in
    the XBE, so the two fits back each other up."""
    f = fl[i]
    for j in (i - 1, i + 1):
        if 0 <= j < len(fl) and fl[j].xbe is not None:
            g = fl[j]
            if abs((g.xbe - f.xbe) - (g.off - f.off)) < 16:
                return True
    return False


def prune(fl):
    """Drop lone exact fits with too little evidence to beat chance."""
    lone = [f for i, f in enumerate(fl)
            if f.xbe is not None and not in_run(fl, i) and evidence_bits(f) < 8]
    for f in lone:
        f.xbe = f.how = None
    return len(lone)


def grade(fl):
    """Confidence: high for a fit inside a run with its own evidence, or a
    lone fit with strong evidence; medium for the rest that survived."""
    for i, f in enumerate(fl):
        if f.xbe is None:
            continue
        if f.how == 'changed':
            f.conf = 'medium'
            continue
        bits = evidence_bits(f)
        if in_run(fl, i):
            f.conf = 'high' if bits >= 3 or f.size >= 16 else 'medium'
        else:
            f.conf = 'high' if bits >= 16 else 'medium'


# ---------------------------------------------------------------- output

GAME = re.compile(r'^\.\\Release\\', re.I)


def map_literals(dia, secs, xbe):
    """[(va, name, line)] for the PDB's __real@<hex> constants, found in the XBE by value.

    The PDB layout of .rdata is offset from the XBE's by a delta that drifts
    slowly. A constant whose bytes occur once in the XBE section is an
    anchor; one that two nearby anchors agree with is kept. Every constant
    is then looked for at the delta of the anchors either side of it and
    kept only where its exact bytes are. It is named __real_<hex>, the name
    C reaches as _real_<hex> and the one objfix.py gives a literal's
    reference (docs/build.md)."""
    lits = []
    with open(os.path.join(dia, 'p.txt'), encoding='latin1') as fh:
        for ln in fh:
            m = re.match(r'PublicSymbol: \[[0-9A-F]+\]\[([0-9A-F]+):([0-9A-F]+)\] '
                         r'__real@([0-9a-f]{8}|[0-9a-f]{16})\(', ln)
            if m and int(m.group(1), 16) in secs:
                lits.append((secs[int(m.group(1), 16)][0], int(m.group(2), 16), m.group(3)))
    out = []
    for sec in sorted({l[0] for l in lits}):
        if sec not in xbe.secs:
            continue
        va, buf = xbe.code(sec)
        found = {}

        def where(h):
            if h not in found:
                v = int(h, 16).to_bytes(len(h) // 2, 'little')
                found[h] = {va + i for i in range(0, len(buf) - len(v) + 1, 4)
                            if buf[i:i + len(v)] == v}
            return found[h]
        mine = sorted((off, h) for s, off, h in lits if s == sec)
        anch = [(off, min(where(h)) - off) for off, h in mine if len(where(h)) == 1]
        good = [a for i, a in enumerate(anch)
                if any(abs(a[1] - b[1]) <= 0x80 for b in anch[max(0, i - 2):i] + anch[i + 1:i + 3])]
        keys = [a[0] for a in good]
        for off, h in mine:
            i = bisect.bisect_left(keys, off)
            hits = [off + good[j][1] for j in (i - 1, i)
                    if 0 <= j < len(good) and off + good[j][1] in where(h)]
            if hits:
                name = '__real_' + h
                out.append((hits[0], name, '%s = %s:0x%08X; // type:object size:0x%X scope:global '
                            'data:%s' % (name, sec, hits[0], len(h) // 2,
                                         'float' if len(h) == 8 else 'double')))
    return out


def read_manual(path):
    """symbols_manual.txt -> {address: (name, line)}."""
    out = {}
    if not os.path.exists(path):
        return out
    with open(path, encoding='utf-8') as fh:
        for ln in fh:
            m = re.match(r'\s*([^\s=/]+)\s*=\s*[^\s:;]+:0x([0-9A-Fa-f]+);', ln)
            if m:
                out[int(m.group(2), 16)] = (m.group(1), ln.strip())
    return out


def read_manual_aliases(path):
    """symbols_manual.txt lines that give an address read_manual already
    names a different name (ICF-folded functions): {address: [line]}. They
    are written after it, and the asm unit defines both names."""
    primary = read_manual(path)
    out, seen = {}, set()
    if not os.path.exists(path):
        return out
    with open(path, encoding='utf-8') as fh:
        for ln in fh:
            m = re.match(r'\s*([^\s=/]+)\s*=\s*[^\s:;]+:0x([0-9A-Fa-f]+);', ln)
            if m:
                a, name = int(m.group(2), 16), m.group(1)
                if name != primary[a][0] and name not in seen:
                    out.setdefault(a, []).append(ln.strip())
                    seen.add(name)
    return out


def read_drops(path):
    """symbols_manual.txt `// drop: 0xADDR reason` lines -> {address}: mapper
    entries to leave out (a fit inside another function or on padding)."""
    out = set()
    if not os.path.exists(path):
        return out
    with open(path, encoding='utf-8') as fh:
        for ln in fh:
            m = re.match(r'\s*//\s*drop:\s*0x([0-9A-Fa-f]+)\b', ln)
            if m:
                out.add(int(m.group(1), 16))
    return out


def write_outputs(args, secs, funcs, codes, calls, literals=()):
    os.makedirs(os.path.dirname(args.out) or '.', exist_ok=True)
    # Each module's area (game, fakeps2 or a library) from its source files.
    files = areas.read_files(os.path.join(args.dia, 'f.txt'))
    by_mod = collections.defaultdict(collections.Counter)
    for f in funcs:
        by_mod[f.module][secs[f.sec][0]] += f.size
    area = {m: areas.module_area(m, files, c.most_common(1)[0][0]) for m, c in by_mod.items()}
    mapped = sorted((f for f in funcs if f.xbe is not None), key=lambda f: f.xbe)
    count = collections.Counter(f.name for f in mapped)
    with open(args.out, 'w', newline='\n') as fh:
        fh.write('// Generated by tools/scripts/pdbmap.py from shell3D.pdb and the retail\n'
                 '// default.xbe: names and addresses only. A repeated local name gets\n'
                 '// its address as a suffix. area: is game, fakeps2 or a library\n'
                 '// (tools/scripts/areas.py); libraries are not matched. Unmatched\n'
                 '// functions: %s. Hand-checked entries from %s replace\n'
                 '// the mapper\'s at the same address or with the same name.\n'
                 % (os.path.basename(args.unmatched), os.path.basename(args.manual)))
        manual = read_manual(args.manual)
        names = {n for n, _ in manual.values()}
        lines = dict(manual)
        drops = read_drops(args.manual) - set(manual)
        unused = set(drops)
        for f in mapped:
            name = f.name if count[f.name] == 1 else '%s_%08X' % (f.name, f.xbe)
            if f.xbe in drops:
                unused.discard(f.xbe)
                continue
            if f.xbe in lines or name in names:
                continue
            lines[f.xbe] = (name, '%s = %s:0x%08X; // type:function size:0x%X scope:%s conf:%s area:%s' % (
                name, secs[f.sec][0], f.xbe, f.xsize or f.size,
                'local' if f.static else 'global', f.conf, area[f.module] or 'unknown'))
        for a, name, line in literals:
            if a in drops:
                unused.discard(a)
            elif a not in lines and name not in names:
                lines[a] = (name, line)
        for a in sorted(unused):
            print('pdbmap: drop 0x%08X in %s matches no mapper entry'
                  % (a, os.path.basename(args.manual)), file=sys.stderr)
        aliases = read_manual_aliases(args.manual)
        for a in sorted(lines):
            fh.write(lines[a][1] + '\n')
            for ln in aliases.get(a, ()):
                fh.write(ln + '\n')
    un = [f for f in funcs if f.xbe is None and secs[f.sec][0] in codes]
    with open(args.unmatched, 'w', newline='\n') as fh:
        fh.write('# PDB functions with no address in the retail XBE, in PDB order:\n'
                 '# name, section, PDB size, object. Most were dropped or folded by the\n'
                 '# retail link (/OPT:REF,ICF); the rest changed between the builds.\n')
        for f in un:
            fh.write('%s %s 0x%X %s\n' % (f.name, secs[f.sec][0], f.size, f.module))

    # Coverage by bytes of each XBE code section.
    out = ['| Section | XBE bytes | high | medium | mapped | PDB functions mapped |',
           '| --- | ---: | ---: | ---: | ---: | ---: |']
    tot = collections.Counter()
    for name, c in codes.items():
        cov = collections.Counter()
        for f in mapped:
            if secs[f.sec][0] == name:
                cov[f.conf] += f.xsize or f.size
                cov['n'] += 1
        cov['size'] = len(c.buf)
        cov['pdb'] = sum(1 for f in funcs if secs[f.sec][0] == name)
        cov['all'] = cov['high'] + cov['medium']
        tot.update(cov)
        out.append(row('`%s`' % name, cov))
    out.append(row('all code', tot))

    # Every call target should be the start of a function: a call from
    # outside that lands inside a mapped function points at a wrong fit.
    # (Calls from inside are SEH __finally blocks.)
    spans = [(f.xbe, f.xbe + (f.xsize or f.size)) for f in mapped]
    starts = [a for a, _ in spans]
    mid = 0
    for t, sites in calls.items():
        k = bisect.bisect_right(starts, t) - 1
        if k >= 0 and spans[k][0] < t < spans[k][1]:
            mid += any(not spans[k][0] <= a < spans[k][1] for a in sites)
    game = [f for f in funcs if f.module and GAME.match(f.module)]
    gm = [f for f in game if f.xbe is not None]
    how = collections.Counter(f.how for f in mapped)
    conf = collections.Counter(f.conf for f in mapped)
    out += ['',
            'Game objects (`Release\\`): %d of %d functions mapped, %.1f%% of their PDB bytes.'
            % (len(gm), len(game), 100 * sum(f.size for f in gm) / sum(f.size for f in game)),
            'By method: %s. By confidence: %s.' % (
                ', '.join('%s %d' % kv for kv in sorted(how.items())),
                ', '.join('%s %d' % kv for kv in sorted(conf.items()))),
            'Call targets inside a mapped function rather than at its start: %d of %d.'
            % (mid, len(calls))]
    report = '\n'.join(out) + '\n'
    with open(args.report, 'w', newline='\n') as fh:
        fh.write(report)
    print(report)


def row(label, c):
    size = c['size']
    return '| %s | %d | %.1f%% | %.1f%% | **%.1f%%** | %d of %d |' % (
        label, size, 100 * c['high'] / size, 100 * c['medium'] / size,
        100 * c['all'] / size, c['n'], c['pdb'])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--xbe', required=True, help='retail default.xbe')
    ap.add_argument('--dia', required=True, help='folder with the DIA2Dump text dumps')
    ap.add_argument('--pdb', help='shell3D.pdb: write any missing dumps first (needs --dia2dump)')
    ap.add_argument('--dia2dump', default='tools/dia2dump/dia2dump.exe')
    ap.add_argument('--out', default='config/xbox/symbols.txt')
    ap.add_argument('--manual', default='config/xbox/symbols_manual.txt',
                    help='hand-checked symbols merged into --out')
    ap.add_argument('--unmatched', default='config/xbox/unmatched.txt')
    ap.add_argument('--report', default='build/pdbmap/coverage.md')
    ap.add_argument('--control', action='store_true',
                    help='shuffle line and frame records among PDB functions '
                         'first, to measure how much maps by chance')
    args = ap.parse_args()
    os.makedirs(os.path.dirname(args.report) or '.', exist_ok=True)

    if args.pdb:
        make_dumps(args.dia2dump, args.pdb, args.dia)
    secs, funcs = read_dumps(args.dia)
    if args.control:
        # Give each function another function's line and frame records,
        # keeping its own size: any fit that survives is chance.
        import random
        rng = random.Random(1)
        for si in secs:
            fs = [f for f in funcs if f.sec == si]
            recs = [(f.lines, f.fpo) for f in fs]
            rng.shuffle(recs)
            for f, (lines, fpo) in zip(fs, recs):
                f.lines = [l for l in lines if l < f.size]
                f.fpo = fpo
    xbe = Xbe(args.xbe)
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    codes = {}
    for name in CODE_SECTIONS:
        if name in xbe.secs:
            va, buf = xbe.code(name)
            codes[name] = Code(name, va, buf, md)
    calls, pointers, weak, after = scan_starts(codes, xbe)
    for si, (name, rva, vsz) in secs.items():
        if name not in codes:
            continue
        fl = sorted((f for f in funcs if f.sec == si), key=lambda f: f.off)
        # Library objects built without function alignment are packed:
        # a function starts right after the previous one's last byte.
        packed = sum(1 for f in fl if f.off % 16) > len(fl) // 3
        starts = set(calls) | pointers | weak | (after if packed else set())
        map_section(codes[name], fl, starts, set(calls) | pointers)
        grade(fl)
    write_outputs(args, secs, funcs, codes, calls, map_literals(args.dia, secs, xbe))


if __name__ == '__main__':
    main()
