"""Recover the relocations the XBE no longer has.

An XBE is linked at a fixed address and carries no relocation table, so
every absolute address and cross-unit branch has to be found again before a
unit can move or be replaced by C. This module finds them:

- Code: recursive descent from every known function start (symbols.txt,
  the entry point, call and jump targets, code pointers found in data).
  Each decoded instruction gives
  - REL32 sites: `call`/`jmp`/`jcc` with a 32-bit displacement;
  - DIR32 sites: 32-bit memory displacements and immediates that point into
    a linked section. Immediates are constants as often as pointers, so an
    immediate counts only if it hits a known code start, or data that is
    not 4 KB aligned (sizes like 0x20000 are common, aligned data isn't).
  - switch tables: `jmp [reg*4 + table]` reads table entries while they
    point into the same section; each entry is a DIR32.
- Data: every 4-aligned word in data sections, and in code-section bytes
  the descent did not decode, that points into a linked section. A word
  that points into code must hit a decoded instruction start; a word that
  points into data must not be 4 KB aligned.

The result is heuristic: a missed pointer only matters once its target
moves, and a false one only once its own bytes are edited. The matching
build resolves every site back to the original bytes, so it checks the
arithmetic, not the coverage. config/xbox/relocs.txt overrides single sites:

    0x00012345 = none          # not a pointer
    0x00012349 = 0x00116400    # DIR32 to this target

    python tools/scripts/relocs.py --xbe X [--symbols S] [--report FILE]
"""

import argparse
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import splits as sp  # noqa: E402
from xbe import Xbe  # noqa: E402

DIR32 = "dir32"
REL32 = "rel32"

# Sections holding x86 code (as in pdbmap.py). The library sections mix
# code and data; bytes the descent never reaches are treated as data.
CODE_SECTIONS = (".text", "D3D", "D3DX", "XGRPH", "DSOUND", "WMVDEC", "XPP")
MAX_TABLE = 1024
PAD = (0xCC, 0x90)
OVERRIDE_RE = re.compile(r"^\s*(0x[0-9A-Fa-f]+)\s*=\s*(none|0x[0-9A-Fa-f]+)")


class Image:
    """Linked sections as one address space, raw bytes plus zero fill."""

    def __init__(self, x):
        self.secs = []
        for s in sp.linked_sections(x):
            self.secs.append((s.vaddr, s.vaddr + s.vsize, s.vaddr + s.raw_size, s))
        self.secs.sort(key=lambda t: t[0])
        self.lo, self.hi = self.secs[0][0], self.secs[-1][1]

    def find(self, va):
        for lo, hi, raw_end, s in self.secs:
            if lo <= va < hi:
                return s
        return None

    def target_ok(self, va):
        """Inside a linked section, including the zero fill, or at its end."""
        for lo, hi, raw_end, s in self.secs:
            if lo <= va <= hi:
                return s
        return None

    def word(self, va):
        s = self.find(va)
        o = va - s.vaddr
        if o + 4 > s.raw_size:
            return None
        return struct.unpack_from("<I", s.data, o)[0]



# Instructions whose 32-bit immediate is a mask, count or multiplier.
NOT_ADDRESS_OPS = {"and", "or", "xor", "test", "imul", "shl", "shr", "sar", "rol", "ror",
                   "rcl", "rcr", "adc", "sbb", "bt", "bts", "btr", "btc"}

def load_overrides(path):
    out = {}
    if path and os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            for line in f:
                m = OVERRIDE_RE.match(line)
                if m:
                    out[int(m.group(1), 16)] = None if m.group(2) == "none" else int(m.group(2), 16)
    return out


def recover(x, symbols, overrides=None):
    """Return ({site VA: (kind, target VA)}, stats dict)."""
    try:
        import capstone
        from capstone import x86_const as X
    except ImportError:
        sys.exit("relocs: needs capstone (pip install capstone), "
                 "or configure with --no-relocs for raw asm units")

    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    img = Image(x)
    code = {s.name: s for s in sp.linked_sections(x) if s.name in CODE_SECTIONS}

    def code_sec(va):
        for s in code.values():
            if s.vaddr <= va < s.vaddr + s.raw_size:
                return s
        return None

    starts = set()      # decoded instruction starts
    covered = set()     # every decoded byte
    insn_sites = {}     # site -> (kind, target, is_imm)
    tables = {}         # table start -> entry count
    known = set(a for a in symbols if code_sec(a))
    known.add(x.entry())

    def insns(s, a):
        """Decode lazily in small chunks; capstone decodes a whole buffer per call."""
        end = s.vaddr + s.raw_size
        while a < end:
            o = a - s.vaddr
            n = 0
            for i in md.disasm(s.data[o:o + 128], a, 16):
                n += 1
                a = i.address + i.size
                yield i
            if n == 0:
                return

    def descend(seeds):
        work = [a for a in seeds if code_sec(a) and a not in starts]
        while work:
            a = work.pop()
            if a in starts or a in covered:
                continue
            s = code_sec(a)
            end = s.vaddr + s.raw_size
            prev = None
            for i in insns(s, a):
                last, prev = prev, i
                if i.address in starts or (i.address in covered and i.address != a):
                    break
                if any(b in covered for b in range(i.address, i.address + i.size)):
                    break
                starts.add(i.address)
                covered.update(range(i.address, i.address + i.size))
                op0 = s.data[i.address - s.vaddr]
                op1 = s.data[i.address - s.vaddr + 1] if i.size > 1 else 0
                rel = (op0 in (0xE8, 0xE9) and i.size == 5) or (op0 == 0x0F and 0x80 <= op1 <= 0x8F and i.size == 6)
                if rel:
                    t = i.operands[0].imm & 0xFFFFFFFF
                    insn_sites[i.address + i.size - 4] = (REL32, t, False)
                    if code_sec(t):
                        known.add(t) if op0 == 0xE8 else None
                        work.append(t)
                    if op0 == 0xE9:
                        break
                    continue
                if op0 in (0xEB,) or (0x70 <= op0 <= 0x7F) or op0 in (0xE0, 0xE1, 0xE2, 0xE3):
                    t = i.operands[0].imm & 0xFFFFFFFF
                    work.append(t)
                    if op0 == 0xEB:
                        break
                    continue
                for op in i.operands:
                    if op.type == X.X86_OP_MEM and i.disp_size == 4:
                        t = op.mem.disp & 0xFFFFFFFF
                        if img.target_ok(t):
                            insn_sites[i.address + i.disp_offset] = (DIR32, t, False)
                        if (i.mnemonic == "jmp" and op.mem.base == 0 and op.mem.index != 0
                                and op.mem.scale == 4 and code_sec(t)):
                            n = 0
                            while n < MAX_TABLE and t + 4 * n + 4 <= end:
                                e = struct.unpack_from("<I", s.data, t + 4 * n - s.vaddr)[0]
                                if code_sec(e) is not s or (t + 4 * n) in starts:
                                    break
                                n += 1
                                work.append(e)
                            tables[t] = max(n, tables.get(t, 0))
                    elif op.type == X.X86_OP_IMM and i.imm_size == 4:
                        t = op.imm & 0xFFFFFFFF
                        # A mask or multiplier is not an address, even when it
                        # equals one (`and esi, 0xF0000` hit a WMVDEC function).
                        # Except MSVC's branch-free `c ? 0 : &f`, which builds an
                        # all-ones or zero mask (sbb r, r / setcc then dec r / neg r)
                        # and ands it with the address.
                        sel = (i.mnemonic == "and" and last is not None
                               and last.mnemonic in ("sbb", "dec", "neg")
                               and last.op_str.split(",")[0] == i.op_str.split(",")[0])
                        if (sel or i.mnemonic not in NOT_ADDRESS_OPS) and img.target_ok(t):
                            insn_sites[i.address + i.imm_offset] = (DIR32, t, True)
                if i.mnemonic in ("ret", "retf", "int3", "hlt", "ud2", "iret", "iretd") or \
                        (i.mnemonic == "jmp"):
                    break

    descend(known)
    # Code pointers stored in data sections seed more code. Only aligned or
    # already-known targets, so stray integers don't start a bogus decode.
    seeds = set()
    for s in sp.linked_sections(x):
        if s.name in code:
            continue
        for o in range(0, s.raw_size - 3, 4):
            t = struct.unpack_from("<I", s.data, o)[0]
            if code_sec(t) and (t % 16 == 0 or t in known):
                seeds.add(t)
    descend(seeds)
    known |= seeds
    # Functions nothing visible calls (reached through vtables built at run
    # time, or dead code): in .text, a 16-aligned address after padding
    # that the descent missed starts one.
    s = code.get(".text")
    while s is not None:
        pads = [a for a in range(s.vaddr + 16, s.vaddr + s.raw_size, 16)
                if a not in covered and s.data[a - s.vaddr] not in PAD
                and s.data[a - s.vaddr - 1] in PAD and a not in tables]
        if not pads:
            break
        descend(pads)
        known.update(pads)

    table_bytes = set()
    for t, n in tables.items():
        table_bytes.update(range(t, t + 4 * n))

    def data_target_ok(t):
        s = img.target_ok(t)
        if s is None:
            return False
        if code_sec(t) and t in covered:
            return t in starts  # into code: must be an instruction start
        return t % 0x1000 != 0 or t in symbols

    sites = {}
    for site, (kind, t, is_imm) in insn_sites.items():
        if kind == REL32:
            if img.target_ok(t):
                sites[site] = (REL32, t)
        elif is_imm and t % 10000 == 0 and t not in known and t not in symbols:
            continue  # a round decimal (10,000,000) that happens to fall in the image
        elif not is_imm or t in known or (not (code_sec(t) and t in covered) and data_target_ok(t)):
            if code_sec(t) and t in covered and t not in starts:
                continue  # into the middle of an instruction
            sites[site] = (DIR32, t)
    for t, n in tables.items():
        for k in range(n):
            a = t + 4 * k
            sites[a] = (DIR32, img.word(a))

    for s in sp.linked_sections(x):
        is_code = s.name in code
        for o in range(0, s.raw_size - 3, 4):
            a = s.vaddr + o
            if is_code and (a in covered or a + 3 in covered or a in table_bytes):
                continue
            if any(b in sites for b in range(a - 3, a + 4)):
                continue
            t = struct.unpack_from("<I", s.data, o)[0]
            if data_target_ok(t):
                sites[a] = (DIR32, t)

    for site, t in (overrides or {}).items():
        if t is None:
            sites.pop(site, None)
        else:
            sites[site] = (DIR32, t)

    stats = {"decoded": {}, "tables": len(tables)}
    for s in code.values():
        n = sum(1 for b in range(s.vaddr, s.vaddr + s.raw_size) if b in covered)
        stats["decoded"][s.name] = (n, s.raw_size)
    stats[DIR32] = sum(1 for k, _ in sites.values() if k == DIR32)
    stats[REL32] = sum(1 for k, _ in sites.values() if k == REL32)
    return sites, stats


def report(stats):
    lines = [f"{stats[DIR32]} dir32 sites, {stats[REL32]} rel32 sites, {stats['tables']} switch tables"]
    for name, (n, total) in stats["decoded"].items():
        lines.append(f"  {name:8} decoded {n:#9x} of {total:#9x} bytes ({100 * n / max(total, 1):.1f}%)")
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--xbe", required=True)
    ap.add_argument("--symbols")
    ap.add_argument("--overrides")
    ap.add_argument("--report")
    a = ap.parse_args()
    x = Xbe.load(a.xbe)
    sites, stats = recover(x, sp.load_symbols(a.symbols), load_overrides(a.overrides))
    text = report(stats)
    print(text)
    if a.report:
        with open(a.report, "w") as f:
            f.write(text + "\n")
            for site in sorted(sites):
                k, t = sites[site]
                f.write(f"{site:#010x} {k} {t:#010x}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
