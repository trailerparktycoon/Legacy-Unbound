#!/usr/bin/env python3
"""Static recompiler: the game's x86 functions as portable C (docs/recomp.md).

Reads the player's default.xbe at build time and writes one C function per
kept game function (every function the boot path doesn't cut). The C keeps
the x86 machine state in locals (registers, flags, the x87 stack by its
static depth) and the game's memory at its own 32-bit addresses, so it can
be mixed with the original code one function at a time:

    python tools/scripts/gen_recomp.py --xbe <default.xbe> --out build/w32/recomp
        [--jobs 32]

Writes into --out (game code, so never committed):
    rc_decls.h       a prototype per function
    rc_gen_NN.c      the functions, split for parallel compiles
    rc_table.c       address, function and flags of each, sorted by address
    report.txt       what was lifted, what wasn't and why
    lifted.txt       the lifted functions' addresses and names

A function that uses something the lifter doesn't handle is left out and
counted in report.txt; on the Win32 boot path it stays the original x86.
"""

import argparse
import bisect
import collections
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
import gen_boot as gb  # noqa: E402

import capstone  # noqa: E402
from capstone import x86 as X  # noqa: E402

CF, PF, ZF, SF, OF = 1, 2, 4, 8, 16
ALL = CF | PF | ZF | SF | OF
FLAG_NAMES = ((CF, "cf"), (PF, "pf"), (ZF, "zf"), (SF, "sf"), (OF, "of"))

# Condition codes: flags used, then the test on the flag locals.
CC = {
    "o": (OF, "of"), "no": (OF, "!of"),
    "b": (CF, "cf"), "ae": (CF, "!cf"),
    "e": (ZF, "zf"), "ne": (ZF, "!zf"),
    "be": (CF | ZF, "(cf | zf)"), "a": (CF | ZF, "!(cf | zf)"),
    "s": (SF, "sf"), "ns": (SF, "!sf"),
    "p": (PF, "pf"), "np": (PF, "!pf"),
    "l": (SF | OF, "(sf != of)"), "ge": (SF | OF, "(sf == of)"),
    "le": (ZF | SF | OF, "(zf | (sf != of))"), "g": (ZF | SF | OF, "(!zf & (sf == of))"),
}
CC_ALIAS = {"c": "b", "nc": "ae", "nae": "b", "nb": "ae", "z": "e", "nz": "ne", "na": "be",
            "nbe": "a", "pe": "p", "po": "np", "nge": "l", "nl": "ge", "ng": "le", "nle": "g"}

JCC = {"j" + k for k in list(CC) + list(CC_ALIAS)}
ARITH = {"add", "sub", "cmp", "and", "or", "xor", "test", "adc", "sbb"}
FUSABLE = {"add", "sub", "cmp", "and", "or", "xor", "test", "inc", "dec"}

# C runtime helpers that take their arguments on the x87 stack: (C macro,
# x87 depth needed, depth change). The C calls rc.h's version instead.
INTRINSICS = {
    "__ftol2": ("RC_FTOL", 1, -1),
    "__ftol": ("RC_FTOL", 1, -1),
    "__CIsin": ("RC_CI_SIN", 1, 0),
    "__CIcos": ("RC_CI_COS", 1, 0),
    "__CIacos": ("RC_CI_ACOS", 1, 0),
    "__CIfmod": ("RC_CI_FMOD", 2, -1),
}

# Imports (cut functions) that return a float on the x87 stack.
FLOAT_IMPORTS = {"_sin", "_cos", "_tan", "_sqrt", "_pow", "_atan", "_atan2", "_acos", "_asin",
                 "_exp", "_log", "_log10", "_floor", "_ceil", "_fmod", "_atof", "_strtod",
                 "_ldexp", "_frexp", "_modf", "_fabs", "_sinh", "_cosh", "_tanh"}

R32 = {X.X86_REG_EAX: "eax", X.X86_REG_ECX: "ecx", X.X86_REG_EDX: "edx", X.X86_REG_EBX: "ebx",
       X.X86_REG_ESP: "esp", X.X86_REG_EBP: "ebp", X.X86_REG_ESI: "esi", X.X86_REG_EDI: "edi"}
R16 = {X.X86_REG_AX: "eax", X.X86_REG_CX: "ecx", X.X86_REG_DX: "edx", X.X86_REG_BX: "ebx",
       X.X86_REG_SP: "esp", X.X86_REG_BP: "ebp", X.X86_REG_SI: "esi", X.X86_REG_DI: "edi"}
R8L = {X.X86_REG_AL: "eax", X.X86_REG_CL: "ecx", X.X86_REG_DL: "edx", X.X86_REG_BL: "ebx"}
R8H = {X.X86_REG_AH: "eax", X.X86_REG_CH: "ecx", X.X86_REG_DH: "edx", X.X86_REG_BH: "ebx"}

PREFIXES = {0x26, 0x2E, 0x36, 0x3E, 0x64, 0x65, 0x66, 0x67, 0xF0, 0xF2, 0xF3, 0x9B}


class Unsupported(Exception):
    pass


def mask(w):
    return (1 << (8 * w)) - 1


def hx(v):
    return f"0x{v & 0xFFFFFFFF:X}u"


def sx(e, w):
    """e (a uint32 expression holding a w-byte value) as int32_t."""
    if w == 4:
        return f"(int32_t)({e})"
    if w == 2:
        return f"(int32_t)(int16_t)({e})"
    return f"(int32_t)(int8_t)({e})"


def msk(e, w):
    return e if w == 4 else f"(({e}) & {hx(mask(w))})"


def sign(e, w):
    return f"((({e}) >> {8 * w - 1}) & 1u)"


class Ins:
    __slots__ = ("a", "size", "mn", "ops", "cs", "succ", "jt", "kind", "target", "uses", "defs",
                 "cond_def", "fused", "fused_with", "fpu_in", "label", "rep", "op0", "modrm", "intr",
                 "out_tail")

    def __init__(self, cs):
        self.cs = cs
        self.a = cs.address
        self.size = cs.size
        self.mn = cs.mnemonic
        self.ops = list(cs.operands)
        self.succ = []
        self.jt = None
        self.kind = None
        self.target = None
        self.uses = 0
        self.defs = 0
        self.cond_def = False
        self.fused = None
        self.fused_with = None
        self.out_tail = False
        self.fpu_in = None
        self.label = False
        b = cs.bytes
        i = 0
        self.rep = None
        while i < len(b) and b[i] in PREFIXES:
            if b[i] in (0xF2, 0xF3):
                self.rep = b[i]
            i += 1
        self.op0 = b[i] if i < len(b) else None
        self.modrm = b[i + 1] if i + 1 < len(b) else None


class Ctx:
    """Everything the lifter knows about the image."""

    def __init__(self, p):
        self.p = p
        self.x = p.x
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.md.detail = True
        cut = set()
        for u in p.units:
            for _, va in u.members:
                cut.add(va)
        self.cut = cut
        self.names = p.names
        self.funcs = {}
        for s in p.syms:
            if s.kind != "function" or not s.size or s.va in cut:
                continue
            sec = p.x.section_at(s.va)
            if sec is None or not sec.flags & 4:
                continue
            body = bytes(sec.data[s.va - sec.vaddr: s.va - sec.vaddr + s.size])
            if not body.strip(b"\x90\xcc"):
                continue          # alignment padding the PDB names as a function
            if s.va not in self.funcs or self.funcs[s.va].size < s.size:
                self.funcs[s.va] = s
        self.starts = sorted(self.funcs)
        self.cut_starts = {}
        for s in p.syms:
            if s.kind == "function" and s.va in cut:
                self.cut_starts[s.va] = s.name
        # Redirected data (D3D state shadows): site -> index.
        self.redirects = p.redirects
        self.redirect_at = {}
        for site, k in p.redirect_sites:
            self.redirect_at[site] = k
        self.found = p.found
        self.ret_depth = {}
        self.native_calls = {}     # kept x86 the C still calls: target -> sites
        self.imports = []          # (va, import name) in index order
        self.import_at = {}
        self.sites = []            # direct calls to kept code: (site, target)
        self.site_at = {}
        spans = sorted((r.start, r.end) for u in p.units for r in u.ranges)
        self.cut_lo = [s[0] for s in spans]
        self.cut_hi = [s[1] for s in spans]

    def site_index(self, site, target):
        if site not in self.site_at:
            self.site_at[site] = len(self.sites)
            self.sites.append((site, target))
        return self.site_at[site]

    def import_index(self, va):
        name = self.cut_starts.get(va)
        if name is None:
            k = bisect.bisect_right(self.cut_lo, va) - 1
            if k < 0 or va >= self.cut_hi[k]:
                return None
            name = f"_lbl_{va:08X}"
        if va not in self.import_at:
            self.import_at[va] = len(self.imports)
            self.imports.append((va, self.names.get(va, name)))
        return self.import_at[va]

    def code(self, va, n):
        s = self.x.section_at(va)
        off = va - s.vaddr
        return bytes(s.data[off: off + n])

    def u32(self, va):
        return struct.unpack("<I", self.code(va, 4))[0]


# ---------------------------------------------------------------- decoding

def table_bound(recent, index):
    """Entries in a jump table from the bounds check before its jmp:
    cmp index, n then ja (n + 1 entries) or jae (n), with only moves
    between them. 1024 when there's none."""
    if len(recent) < 2 or recent[-2].mn not in ("ja", "jae"):
        return 1024
    for k in range(len(recent) - 3, max(-1, len(recent) - 7), -1):
        c = recent[k]
        if c.mn == "cmp":
            if (c.ops[0].type == X.X86_OP_REG and c.ops[0].reg == index
                    and c.ops[1].type == X.X86_OP_IMM):
                return (c.ops[1].imm & 0xFFFFFFFF) + (recent[-2].mn == "ja")
            return 1024
        if c.mn not in ("mov", "lea"):
            return 1024
    return 1024


def decode(ctx, f):
    lo, hi = f.va, f.va + f.size
    ins = {}
    work = [lo]
    tables = []
    while work:
        a = work.pop()
        recent = []   # this straight run, for a jump table's bounds check
        while lo <= a < hi and a not in ins:
            raw = ctx.code(a, min(16, hi - a))
            cs = next(ctx.md.disasm(raw, a, 1), None)
            if cs is None:
                raise Unsupported("undecodable bytes")
            i = Ins(cs)
            ins[a] = i
            recent.append(i)
            nxt = a + i.size
            mn = i.mn
            if mn in JCC or mn in ("jecxz", "loop", "loope", "loopne"):
                t = i.ops[0].imm
                i.kind, i.target = "jcc", t
                i.succ = [nxt, t] if lo <= t < hi else [nxt]
                if not lo <= t < hi:
                    # A conditional tail jump into another function: the
                    # emitter adds a tail call stub for it (out_tail).
                    if mn not in JCC:
                        raise Unsupported("conditional branch out of the function")
                    i.out_tail = True
                else:
                    work.append(t)
                a = nxt
                continue
            if mn == "jmp":
                op = i.ops[0]
                if op.type == X.X86_OP_IMM:
                    t = op.imm
                    if lo <= t < hi:
                        i.kind, i.target, i.succ = "jmp", t, [t]
                        a = t
                        continue
                    i.kind, i.target = "tail", t
                    if ctx.names.get(t) in INTRINSICS:
                        i.kind, i.intr = "intr_tail", ctx.names[t]
                    break
                if (op.type == X.X86_OP_MEM and op.mem.base == 0 and op.mem.index != 0
                        and op.mem.scale == 4 and op.mem.segment == 0):
                    tab = op.mem.disp & 0xFFFFFFFF
                    targets = []
                    k = tab
                    # cmp index, n; ja default just before bounds the table,
                    # which may run straight into the next one.
                    limit = table_bound(recent, op.mem.index)
                    while len(targets) < limit:
                        r = ctx.found.get(k)
                        if not r or r[0] != "dir32" or not lo <= r[1] < hi:
                            break
                        targets.append(r[1])
                        k += 4
                    if not targets:
                        raise Unsupported("jump table not found")
                    i.kind, i.jt, i.succ = "table", targets, sorted(set(targets))
                    tables.append(tab)
                    work.extend(targets)
                    break
                i.kind = "ijmp"
                break
            if mn in ("ret", "retf", "iretd"):
                if mn != "ret":
                    raise Unsupported(mn)
                i.kind = "ret"
                break
            if mn == "int3":
                i.kind = "trap"
                break
            if mn == "call":
                op = i.ops[0]
                if op.type == X.X86_OP_IMM:
                    i.kind, i.target = "call", op.imm
                    if ctx.names.get(op.imm) in INTRINSICS:
                        i.kind, i.intr = "intr", ctx.names[op.imm]
                else:
                    i.kind = "icall"
                i.succ = [nxt]
                a = nxt
                continue
            i.succ = [nxt]
            a = nxt
        else:
            if not lo <= a < hi:
                raise Unsupported("runs off the end of the function")
    order = sorted(ins)
    for k in range(len(order) - 1):
        if order[k] + ins[order[k]].size > order[k + 1]:
            raise Unsupported("overlapping instructions")
    for i in ins.values():
        for s in i.succ:
            if s not in ins:
                raise Unsupported("branch into an instruction")
    for i in ins.values():
        if i.kind in ("jcc", "jmp", "table"):
            for s in i.succ:
                if s != i.a + i.size or i.kind != "jcc":
                    ins[s].label = True
            if i.kind == "jcc" and not i.out_tail:
                ins[i.target].label = True
    return ins, order


# ---------------------------------------------------------------- flags

def flag_effect(i):
    """(uses, defs, conditional) for one instruction."""
    mn = i.mn
    if i.kind in ("call", "icall", "intr"):
        return 0, ALL, False
    if i.kind in ("ret", "tail", "ijmp", "trap", "intr_tail"):
        return 0, 0, False
    if mn in JCC:
        return CC[cc_name(mn[1:])][0], 0, False
    if mn.startswith("set") and mn[3:] in CC or mn[3:] in CC_ALIAS and mn.startswith("set"):
        return CC[cc_name(mn[3:])][0], 0, False
    if mn.startswith("cmov"):
        return CC[cc_name(mn[4:])][0], 0, False
    if mn in ("loope", "loopne"):
        return ZF, 0, False
    if mn in ("adc", "sbb"):
        return CF, ALL, False
    if mn in ARITH or mn == "neg":
        return 0, ALL, False
    if mn in ("inc", "dec"):
        return 0, PF | ZF | SF | OF, False
    if mn in ("rcl", "rcr"):
        cnt = i.ops[-1]
        if cnt.type != X.X86_OP_IMM or cnt.imm != 1:
            raise Unsupported(mn + " by more than 1")
        return CF, CF | OF, False
    if mn in ("shl", "sal", "shr", "sar", "rol", "ror", "shld", "shrd"):
        defs = ALL if mn not in ("rol", "ror") else CF | OF
        cnt = i.ops[-1]
        if cnt.type == X.X86_OP_IMM:
            return (0, defs, False) if cnt.imm & 31 else (0, 0, False)
        return defs, defs, True
    if mn in ("mul", "imul", "div", "idiv"):
        return 0, ALL, False
    if mn in ("clc", "stc"):
        return 0, CF, False
    if mn == "cmc":
        return CF, CF, False
    if mn == "sahf":
        return 0, CF | PF | ZF | SF, False
    if mn == "lahf":
        return CF | PF | ZF | SF, 0, False
    if mn in ("fcomi", "fcomip", "fucomi", "fucomip"):
        return 0, ALL, False
    if i.op0 in (0xA6, 0xA7, 0xAE, 0xAF):    # cmps, scas
        if i.rep:
            return ALL, ALL, True
        return 0, ALL, False
    if mn in ("bt", "bts", "btr", "btc", "bsf", "bsr"):
        raise Unsupported(mn)
    return 0, 0, False


def cc_name(c):
    c = CC_ALIAS.get(c, c)
    if c not in CC:
        raise Unsupported("condition " + c)
    return c


def analyse_flags(ins, order):
    for a in order:
        i = ins[a]
        i.uses, i.defs, i.cond_def = flag_effect(i)
    # Fuse a flag-setter with the consumer right after it.
    for k in range(len(order) - 1):
        s, c = ins[order[k]], ins[order[k + 1]]
        if s.mn not in FUSABLE or c.label or s.a + s.size != c.a:
            continue
        if not (c.mn in JCC or c.mn.startswith("set") or c.mn.startswith("cmov")):
            continue
        need = c.uses
        if need & ~s.defs:
            continue      # inc/dec leave CF alone
        s.fused, c.fused_with = c, s
        c.uses = 0
    # Backward liveness.
    live_in = {a: 0 for a in order}
    live_out = {a: 0 for a in order}
    changed = True
    while changed:
        changed = False
        for a in reversed(order):
            i = ins[a]
            out = 0
            for s in i.succ:
                out |= live_in[s]
            if i.fused is not None:
                # The consumer's own needs were folded into the pair.
                pass
            inn = i.uses | (out & ~(0 if i.cond_def else i.defs))
            if out != live_out[a] or inn != live_in[a]:
                live_out[a], live_in[a] = out, inn
                changed = True
    return live_out


# ---------------------------------------------------------------- x87 depth

FPU_TRANSCEND = {}


def fpu_info(i):
    """(pops before, min depth needed, delta) for an x87 instruction, or
    None for non-x87. Delta is the net change of depth."""
    if i.kind in ("intr", "intr_tail"):
        return INTRINSICS[i.intr][1:]
    op = i.op0
    if op is None or not 0xD8 <= op <= 0xDF:
        return None
    m = i.modrm
    reg = (m >> 3) & 7
    rm = m & 7
    if (m >> 6) != 3:
        if op in (0xD8, 0xDC, 0xDA, 0xDE):
            return (1, -1 if reg == 3 else 0)
        if op == 0xD9:
            return {0: (0, 1), 2: (1, 0), 3: (1, -1), 5: (0, 0), 7: (0, 0)}.get(reg, None) or bad(i)
        if op == 0xDB:
            return {0: (0, 1), 2: (1, 0), 3: (1, -1), 5: (0, 1), 7: (1, -1)}.get(reg, None) or bad(i)
        if op == 0xDD:
            return {0: (0, 1), 2: (1, 0), 3: (1, -1), 7: (0, 0)}.get(reg, None) or bad(i)
        if op == 0xDF:
            return {0: (0, 1), 2: (1, 0), 3: (1, -1), 5: (0, 1), 7: (1, -1)}.get(reg, None) or bad(i)
    b = m
    if op == 0xD8:
        return (max(1, rm + 1), -1 if reg == 3 else 0)
    if op == 0xD9:
        if reg == 0:
            return (rm + 1, 1)
        if reg == 1:
            return (max(1, rm + 1), 0)
        if b == 0xD0:
            return (0, 0)
        if b in (0xE0, 0xE1, 0xFA, 0xFC, 0xFE, 0xFF, 0xF0, 0xE4):
            return (1, 0)
        if 0xE8 <= b <= 0xEE:
            return (0, 1)
        if b in (0xF1, 0xF3):
            return (2, -1)
        if b == 0xF2:
            return (1, 1)
        if b in (0xF5, 0xF8, 0xFD):
            return (2, 0)
        bad(i)
    if op == 0xDA and b == 0xE9:
        return (2, -2)
    if op == 0xDB:
        if b in (0xE2,):
            return (0, 0)
        if 0xE8 <= b <= 0xF7:
            return (max(1, rm + 1), 0)
        bad(i)
    if op == 0xDC:
        return (max(1, rm + 1), 0)
    if op == 0xDD:
        if reg == 0:
            return (0, 0)                      # ffree
        if reg == 2:
            return (max(1, rm + 1), 0)
        if reg == 3:
            return (max(1, rm + 1), -1)
        if reg == 4:
            return (max(1, rm + 1), 0)
        if reg == 5:
            return (max(1, rm + 1), -1)
        bad(i)
    if op == 0xDE:
        if b == 0xD9:
            return (2, -2)
        if reg in (0, 1, 4, 5, 6, 7):
            return (max(2, rm + 1), -1)
        bad(i)
    if op == 0xDF:
        if b == 0xE0:
            return (0, 0)
        if 0xE8 <= b <= 0xF7:
            return (max(1, rm + 1), -1)
        bad(i)
    bad(i)


def bad(i):
    raise Unsupported(f"x87 {i.mn}")


def call_ret_depth(ctx, i):
    if i.kind == "call":
        t = i.target
        if t in ctx.ret_depth:
            return ctx.ret_depth[t], False
        n = ctx.cut_starts.get(t) or ctx.names.get(t, "")
        if n in FLOAT_IMPORTS:
            return 1, False
    return 0, True


def analyse_fpu(ctx, ins, order, entry):
    """Depth of the x87 stack before each instruction. Calls whose result
    depth isn't known start at 0; an underflow after one makes it 1."""
    guess = {}
    for _ in range(64):
        depth = {entry: (0, None)}
        work = [entry]
        retry = None
        while work and retry is None:
            a = work.pop()
            d, origin = depth[a]
            i = ins[a]
            info = fpu_info(i)
            nd, norigin = d, origin
            if info is not None:
                need, delta = info
                if d < need:
                    if origin is not None and origin not in guess:
                        retry = origin
                        break
                    raise Unsupported("x87 stack underflow")
                nd = d + delta
                if nd > 8:
                    raise Unsupported("x87 stack overflow")
            if i.kind in ("call", "icall"):
                rd, unknown = call_ret_depth(ctx, i) if i.kind == "call" else (0, True)
                if d != 0 and (unknown or rd > 1):
                    # The caller's x87 values are C locals, which a callee
                    # can't touch, so they can stay live across a call
                    # whose result depth is known.
                    t = ctx.names.get(i.target, f"{i.target:#x}") if i.kind == "call" else "indirect"
                    raise Unsupported(f"x87 values live across a call to {t}")
                if unknown:
                    rd = guess.get(i.a, 0)
                    norigin = i.a if i.a not in guess else None
                else:
                    norigin = None
                nd = d + rd
            if i.kind == "ret" and d > 1:
                raise Unsupported("x87 values left at return")
            if (i.kind in ("tail", "ijmp") or i.out_tail) and d != 0:
                raise Unsupported("x87 values live at a tail call")
            for s in i.succ:
                if s in depth:
                    if depth[s][0] != nd:
                        e = Unsupported("x87 depth differs at a join")
                        e.at = (a, s, depth[s][0], nd)
                        raise e
                else:
                    depth[s] = (nd, norigin)
                    work.append(s)
        if retry is None:
            for a in order:
                if a in depth:
                    ins[a].fpu_in = depth[a][0]
            rets = {depth[a][0] for a in order if a in depth and ins[a].kind == "ret"}
            return max(rets) if rets else 0
        guess[retry] = 1
    raise Unsupported("x87 depth guesses don't settle")


# ---------------------------------------------------------------- emitting

class Emitter:
    def __init__(self, ctx, f, ins, order, live_out):
        self.ctx, self.f, self.ins, self.order, self.live_out = ctx, f, ins, order, live_out
        self.out = []
        self.i = None

    def w(self, s):
        self.out.append("    " + s)

    # operands
    def redirect(self, v, offset):
        k = self.ctx.redirect_at.get(self.i.a + offset) if offset else None
        if k is None:
            return None
        _, va, size = self.ctx.redirects[k]
        v &= 0xFFFFFFFF
        if not va <= v < va + size:
            return None
        return f"RC_REDIR({k}, {hx(v - va)})"

    def addr(self, op):
        m = op.mem
        parts = []
        if m.segment == X.X86_REG_FS:
            # The thread block: only fs:[0], the SEH chain head, which the
            # C runtime's __SEH_prolog and __SEH_epilog keep (rc_fs).
            parts.append("rc_fs")
        elif m.segment not in (0, X.X86_REG_DS, X.X86_REG_SS, X.X86_REG_ES):
            raise Unsupported("segment override")
        if m.base:
            parts.append(self.r32(m.base))
        if m.index:
            parts.append(self.r32(m.index) + (f" * {m.scale}" if m.scale != 1 else ""))
        disp = m.disp & 0xFFFFFFFF
        red = self.redirect(disp, self.i.cs.disp_offset)
        if red:
            parts.append(red)
        elif disp or not parts:
            parts.append(hx(disp))
        return "(uint32_t)(" + " + ".join(parts) + ")" if len(parts) > 1 else parts[0]

    def r32(self, r):
        if r not in R32:
            raise Unsupported("register " + self.i.cs.reg_name(r))
        return R32[r]

    def rd(self, op, w=None):
        w = w or op.size
        if op.type == X.X86_OP_REG:
            r = op.reg
            if r in R32:
                return R32[r]
            if r in R16:
                return f"({R16[r]} & 0xFFFFu)"
            if r in R8L:
                return f"({R8L[r]} & 0xFFu)"
            if r in R8H:
                return f"(({R8H[r]} >> 8) & 0xFFu)"
            raise Unsupported("register " + self.i.cs.reg_name(r))
        if op.type == X.X86_OP_IMM:
            v = op.imm & mask(w)
            red = self.redirect(op.imm, self.i.cs.imm_offset)
            return red or hx(v)
        if op.type == X.X86_OP_MEM:
            return f"RD{8 * w}({self.addr(op)})"
        raise Unsupported("operand")

    def wr(self, op, v, w=None):
        w = w or op.size
        if op.type == X.X86_OP_REG:
            r = op.reg
            if r in R32:
                return f"{R32[r]} = {v};"
            if r in R16:
                n = R16[r]
                return f"{n} = ({n} & 0xFFFF0000u) | (({v}) & 0xFFFFu);"
            if r in R8L:
                n = R8L[r]
                return f"{n} = ({n} & 0xFFFFFF00u) | (({v}) & 0xFFu);"
            if r in R8H:
                n = R8H[r]
                return f"{n} = ({n} & 0xFFFF00FFu) | ((({v}) & 0xFFu) << 8);"
            raise Unsupported("register " + self.i.cs.reg_name(r))
        if op.type == X.X86_OP_MEM:
            return f"WR{8 * w}({self.addr(op)}, {v});"
        raise Unsupported("destination")

    # flags
    def live(self):
        return self.live_out[self.i.a]

    def set_flags(self, fx, defs):
        """Assign the live flags from fx (flag -> expression)."""
        live = self.live() & defs
        for bit, n in FLAG_NAMES:
            if live & bit:
                self.w(f"    {n} = {fx[bit]};")

    def arith_fx(self, kind, w, a="a", b="b", r="r", cin="cin"):
        fx = {ZF: f"({r} == 0)", SF: sign(r, w), PF: f"RC_PAR({r})"}
        if kind in ("sub", "cmp", "neg", "dec"):
            fx[CF] = f"({a} < {b})"
            fx[OF] = f"(((({a}) ^ ({b})) & (({a}) ^ ({r}))) >> {8 * w - 1} & 1u)"
        elif kind in ("add", "inc"):
            fx[CF] = f"({r} < {a})"
            fx[OF] = f"((~(({a}) ^ ({b})) & (({a}) ^ ({r}))) >> {8 * w - 1} & 1u)"
        elif kind == "adc":
            fx[CF] = f"(((uint64_t){a} + {b} + {cin}) >> {8 * w} & 1u)"
            fx[OF] = f"((~(({a}) ^ ({b})) & (({a}) ^ ({r}))) >> {8 * w - 1} & 1u)"
        elif kind == "sbb":
            fx[CF] = f"((uint64_t){a} < (uint64_t){b} + {cin})"
            fx[OF] = f"(((({a}) ^ ({b})) & (({a}) ^ ({r}))) >> {8 * w - 1} & 1u)"
        else:
            fx[CF] = "0u"
            fx[OF] = "0u"
        return fx

    def fused_cond(self, kind, w, c):
        cc = cc_name(c)
        if kind in ("cmp", "sub"):
            direct = {"e": "a == b", "ne": "a != b", "b": "a < b", "ae": "a >= b", "be": "a <= b",
                      "a": "a > b", "l": f"{sx('a', w)} < {sx('b', w)}",
                      "ge": f"{sx('a', w)} >= {sx('b', w)}", "le": f"{sx('a', w)} <= {sx('b', w)}",
                      "g": f"{sx('a', w)} > {sx('b', w)}"}
            if cc in direct:
                return "(" + direct[cc] + ")"
        if kind in ("test", "and", "or", "xor"):
            direct = {"e": "r == 0", "ne": "r != 0", "s": sign("r", w), "ns": "!" + sign("r", w),
                      "l": sign("r", w), "ge": "!" + sign("r", w),
                      "le": f"(r == 0 || {sign('r', w)})", "g": f"(r != 0 && !{sign('r', w)})",
                      "be": "r == 0", "a": "r != 0", "b": "0", "ae": "1"}
            if cc in direct:
                return "(" + direct[cc] + ")"
        fx = self.arith_fx(kind, w)
        expr = CC[cc][1]
        for bit, n in FLAG_NAMES:
            expr = expr.replace(n, fx[bit])
        return expr

    def cond(self, c):
        return CC[cc_name(c)][1]

    def consumer(self, c_ins, cond):
        """Emit a jcc/setcc/cmovcc on cond (a C expression)."""
        mn = c_ins.mn
        saved = self.i
        self.i = c_ins
        try:
            if mn in JCC:
                self.w(f"    if ({cond}) goto L_{c_ins.target:08X};")
            elif mn.startswith("set"):
                self.w("    " + self.wr(c_ins.ops[0], f"(uint32_t)({cond} ? 1u : 0u)", 1))
            else:
                self.w(f"    if ({cond}) {self.wr(c_ins.ops[0], self.rd(c_ins.ops[1]))}")
        finally:
            self.i = saved

    # whole function
    def emit(self):
        f = self.f
        self.out.append(f"void rc_{f.va:08X}(void)  /* {f.name} */")
        self.out.append("{")
        self.out.append("    RC_LOCALS;")
        self.out.append(f"    RC_COUNT({self.ctx.index[f.va]}); RC_FN({self.ctx.index[f.va]});")
        order = self.order
        for k, a in enumerate(order):
            i = self.ins[a]
            self.i = i
            if i.label:
                self.out.append(f"L_{a:08X}:;")
            if i.fused_with is not None:
                pass             # emitted with its setter
            else:
                self.one(i)
            nxt = order[k + 1] if k + 1 < len(order) else None
            falls = [s for s in i.succ if s == a + i.size]
            if i.kind in ("jmp", "table"):
                falls = []
            if falls and nxt != falls[0]:
                self.w(f"goto L_{falls[0]:08X};")
                self.ins[falls[0]].label = True
        # Conditional tail jumps out of the function land here.
        for t in sorted({i.target for i in self.ins.values() if i.out_tail}):
            self.out.append(f"L_{t:08X}:;")
            k = self.ctx.import_index(t)
            if k is not None:
                self.w(f"RC_SPILL; RC_IMPORT_TAIL({k}); return;")
            else:
                self.w(f"RC_SPILL; rc_tail({self.native(t)}); return;")
        self.out.append("}")
        # labels may have been added after their line was written
        text = []
        labels = {a for a, i in self.ins.items() if i.label}
        for line in self.out:
            text.append(line)
        body = "\n".join(text)
        missing = [a for a in labels if f"L_{a:08X}:;" not in body]
        if missing:
            raise Unsupported("internal: missing labels")
        return body + "\n"

    def one(self, i):
        mn = i.mn
        ops = i.ops
        w = self.w
        if i.kind in ("intr", "intr_tail"):
            d = i.fpu_in
            macro, need, _ = INTRINSICS[i.intr]
            if need == 1:
                w(f"{macro}({hx(i.target)}, f{d - 1});")
            else:
                w(f"{macro}({hx(i.target)}, f{d - 2}, f{d - 1});")
            if i.kind == "intr_tail":
                w("R.fdepth = 0; R.ret_eip = RD32(esp); esp += 4; RC_SPILL; return;")
            return
        if mn in ("rcl", "rcr"):
            wd = ops[0].size
            a = self.rd(ops[0])
            if mn == "rcr":
                w(f"{{ uint32_t a = {a}, r = (a >> 1) | (cf << {8 * wd - 1}); cf = a & 1u; "
                  f"of = {sign('r', wd)} ^ ((r >> {8 * wd - 2}) & 1u); {self.wr(ops[0], 'r')} }}")
            else:
                w(f"{{ uint32_t a = {a}, r = {msk('(a << 1) | cf', wd)}; cf = {sign('a', wd)}; "
                  f"of = {sign('r', wd)} ^ cf; {self.wr(ops[0], 'r')} }}")
            return
        if fpu_info(i) is not None or mn in ("wait", "fwait"):
            if mn not in ("wait", "fwait"):
                self.x87(i)
            return
        if mn == "nop" or mn.startswith("nop"):
            return
        if mn == "mov":
            if ops[0].type == X.X86_OP_REG and ops[0].reg not in R32 and ops[0].reg not in R16 \
                    and ops[0].reg not in R8L and ops[0].reg not in R8H:
                raise Unsupported("mov to " + i.cs.reg_name(ops[0].reg))
            w(self.wr(ops[0], self.rd(ops[1])))
            return
        if mn in ("movzx", "movsx"):
            v = self.rd(ops[1])
            if mn == "movsx":
                v = f"(uint32_t){sx(v, ops[1].size)}"
            w(self.wr(ops[0], v))
            return
        if mn == "lea":
            w(self.wr(ops[0], self.addr(ops[1])))
            return
        if mn == "push":
            v = self.rd(ops[0], 4) if ops[0].type != X.X86_OP_IMM else hx(ops[0].imm)
            if ops[0].type == X.X86_OP_IMM:
                red = self.redirect(ops[0].imm, i.cs.imm_offset)
                v = red or v
            if ops[0].size == 2:
                raise Unsupported("16-bit push")
            w(f"{{ uint32_t t = {v}; esp -= 4; WR32(esp, t); }}")
            return
        if mn == "pop":
            if ops[0].size != 4:
                raise Unsupported("16-bit pop")
            w(f"{{ uint32_t t = RD32(esp); esp += 4; {self.wr(ops[0], 't')} }}")
            return
        if mn in ARITH:
            self.arith(i, mn)
            return
        if mn in ("inc", "dec", "neg", "not"):
            wd = ops[0].size
            a = self.rd(ops[0])
            if mn == "not":
                w(self.wr(ops[0], msk(f"~{a}", wd)))
                return
            if mn == "neg":
                w(f"{{ uint32_t a = 0, b = {a}, r = {msk('0u - b', wd)};")
                fx = self.arith_fx("neg", wd)
                fx[CF] = "(b != 0)"
                self.set_flags(fx, ALL)
            else:
                op = "+" if mn == "inc" else "-"
                w(f"{{ uint32_t a = {a}, b = 1u, r = {msk(f'a {op} 1u', wd)};")
                fx = self.arith_fx("add" if mn == "inc" else "sub", wd)
                self.set_flags(fx, PF | ZF | SF | OF)
            w("    " + self.wr(ops[0], "r"))
            if i.fused is not None:
                self.consumer(i.fused, self.fused_cond(mn, wd, cc_of(i.fused)))
            w("}")
            return
        if mn in ("shl", "sal", "shr", "sar", "rol", "ror"):
            self.shift(i, mn)
            return
        if mn in ("shld", "shrd"):
            if ops[0].size != 4:
                raise Unsupported("16-bit " + mn)
            cnt = hx(ops[2].imm & 31) if ops[2].type == X.X86_OP_IMM else "(ecx & 31u)"
            d, s = self.rd(ops[0]), self.rd(ops[1])
            w(f"{{ uint32_t c = {cnt}; if (c) {{ uint32_t a = {d}, s = {s}, r;")
            if mn == "shld":
                w("    r = (a << c) | (s >> (32 - c)); cf = (a >> (32 - c)) & 1u;")
            else:
                w("    r = (a >> c) | (s << (32 - c)); cf = (a >> (c - 1)) & 1u;")
            w("    zf = (r == 0); sf = r >> 31; pf = RC_PAR(r); of = 0;")
            w("    " + self.wr(ops[0], "r") + " } }")
            return
        if mn == "imul":
            self.imul(i)
            return
        if mn == "mul":
            wd = ops[0].size
            s = self.rd(ops[0])
            if wd == 4:
                w(f"{{ uint64_t p = (uint64_t)eax * {s}; eax = (uint32_t)p; edx = (uint32_t)(p >> 32);")
                self.set_flags({CF: "(edx != 0)", OF: "(edx != 0)", ZF: "0u", SF: "0u", PF: "0u"}, ALL)
                w("}")
            elif wd == 1:
                w(f"{{ uint32_t p = (eax & 0xFFu) * {s}; eax = (eax & 0xFFFF0000u) | (p & 0xFFFFu);")
                self.set_flags({CF: "((p >> 8) != 0)", OF: "((p >> 8) != 0)", ZF: "0u", SF: "0u", PF: "0u"}, ALL)
                w("}")
            else:
                raise Unsupported("16-bit mul")
            return
        if mn in ("div", "idiv"):
            wd = ops[0].size
            s = self.rd(ops[0])
            if wd == 4:
                if mn == "div":
                    w(f"{{ uint64_t n = ((uint64_t)edx << 32) | eax; uint32_t d = {s}; "
                      f"eax = (uint32_t)(n / d); edx = (uint32_t)(n % d); }}")
                else:
                    w(f"{{ int64_t n = (int64_t)(((uint64_t)edx << 32) | eax); int32_t d = (int32_t){s}; "
                      f"eax = (uint32_t)(int32_t)(n / d); edx = (uint32_t)(int32_t)(n % d); }}")
            elif wd == 1:
                if mn == "div":
                    w(f"{{ uint32_t n = eax & 0xFFFFu, d = {s}; "
                      f"eax = (eax & 0xFFFF0000u) | ((n / d) & 0xFFu) | (((n % d) & 0xFFu) << 8); }}")
                else:
                    w(f"{{ int32_t n = (int16_t)(eax & 0xFFFFu), d = (int8_t){s}; "
                      f"eax = (eax & 0xFFFF0000u) | ((uint32_t)(n / d) & 0xFFu) | (((uint32_t)(n % d) & 0xFFu) << 8); }}")
            else:
                if mn == "div":
                    w(f"{{ uint32_t n = ((edx & 0xFFFFu) << 16) | (eax & 0xFFFFu), d = {s}; "
                      f"eax = (eax & 0xFFFF0000u) | ((n / d) & 0xFFFFu); edx = (edx & 0xFFFF0000u) | ((n % d) & 0xFFFFu); }}")
                else:
                    w(f"{{ int32_t n = (int32_t)(((edx & 0xFFFFu) << 16) | (eax & 0xFFFFu)), d = (int16_t){s}; "
                      f"eax = (eax & 0xFFFF0000u) | ((uint32_t)(n / d) & 0xFFFFu); edx = (edx & 0xFFFF0000u) | ((uint32_t)(n % d) & 0xFFFFu); }}")
            return
        if mn == "cdq":
            w("edx = (uint32_t)((int32_t)eax >> 31);")
            return
        if mn == "cwde":
            w("eax = (uint32_t)(int32_t)(int16_t)eax;")
            return
        if mn == "cbw":
            w("eax = (eax & 0xFFFF0000u) | ((uint32_t)(int16_t)(int8_t)eax & 0xFFFFu);")
            return
        if mn == "cwd":
            w("edx = (edx & 0xFFFF0000u) | ((eax & 0x8000u) ? 0xFFFFu : 0u);")
            return
        if mn == "xchg":
            a, b = self.rd(ops[0]), self.rd(ops[1])
            w(f"{{ uint32_t t = {a}; {self.wr(ops[0], b)} {self.wr(ops[1], 't')} }}")
            return
        if mn == "leave":
            w("esp = ebp; ebp = RD32(esp); esp += 4;")
            return
        if mn == "bswap":
            r = self.rd(ops[0])
            w(self.wr(ops[0], f"RC_BSWAP({r})"))
            return
        if mn.startswith("set"):
            if i.fused_with is None:
                w(self.wr(ops[0], f"(uint32_t)({self.cond(mn[3:])} ? 1u : 0u)", 1))
            return
        if mn.startswith("cmov"):
            if i.fused_with is None:
                w(f"if ({self.cond(mn[4:])}) {self.wr(ops[0], self.rd(ops[1]))}")
            return
        if mn in ("cld", "std"):
            w(f"df = {1 if mn == 'std' else 0};")
            return
        if mn in ("clc", "stc", "cmc"):
            w({"clc": "cf = 0;", "stc": "cf = 1;", "cmc": "cf ^= 1u;"}[mn])
            return
        if mn == "sahf":
            w("{ uint32_t h = eax >> 8; cf = h & 1u; pf = (h >> 2) & 1u; zf = (h >> 6) & 1u; sf = (h >> 7) & 1u; }")
            return
        if mn == "lahf":
            w("eax = (eax & 0xFFFF00FFu) | ((cf | (pf << 2) | (zf << 6) | (sf << 7) | 2u) << 8);")
            return
        if i.op0 in (0xA4, 0xA5, 0xAA, 0xAB, 0xAC, 0xAD, 0xA6, 0xA7, 0xAE, 0xAF):
            self.string(i)
            return
        if i.kind in ("jcc",):
            if mn == "jecxz":
                w(f"if (ecx == 0) goto L_{i.target:08X};")
            elif mn == "loop":
                w(f"if (--ecx != 0) goto L_{i.target:08X};")
            elif mn == "loope":
                w(f"if (--ecx != 0 && zf) goto L_{i.target:08X};")
            elif mn == "loopne":
                w(f"if (--ecx != 0 && !zf) goto L_{i.target:08X};")
            elif i.fused_with is None:
                w(f"if ({self.cond(mn[1:])}) goto L_{i.target:08X};")
            return
        if i.kind == "jmp":
            w(f"goto L_{i.target:08X};")
            return
        if i.kind == "table":
            idx = self.r32(ops[0].mem.index)
            w(f"switch ({idx}) {{")
            for k, t in enumerate(i.jt):
                w(f"case {k}: goto L_{t:08X};")
            w(f"default: rc_bad_switch({hx(i.a)}, {idx}); return; }}")
            return
        if i.kind == "call":
            self.call(i)
            return
        if i.kind == "icall":
            t = self.rd(ops[0], 4)
            w(f"{{ uint32_t t = {t}; RC_SPILL; rc_icall(t, {hx(i.a + i.size)}); RC_RELOAD; }}")
            self.after_call(i)
            return
        if i.kind == "tail":
            self.ret_fpu(i)
            k = self.ctx.import_index(i.target)
            if k is not None:
                w(f"RC_SPILL; RC_IMPORT_TAIL({k}); return;")
            else:
                w(f"RC_SPILL; rc_tail({self.native(i.target)}); return;")
            return
        if i.kind == "ijmp":
            t = self.rd(ops[0], 4)
            self.ret_fpu(i)
            w(f"{{ uint32_t t = {t}; RC_SPILL; rc_tail(t); return; }}")
            return
        if i.kind == "ret":
            n = ops[0].imm if ops else 0
            self.ret_fpu(i)
            w(f"R.ret_eip = RD32(esp); esp += {4 + n}; RC_SPILL; return;")
            return
        if i.kind == "trap":
            w(f"rc_trap({hx(i.a)}); return;")
            return
        raise Unsupported(mn)

    def ret_fpu(self, i):
        d = i.fpu_in or 0
        if d == 1:
            self.w("R.st0 = f0; R.fdepth = 1;")
        elif i.kind == "ret":
            self.w("R.fdepth = 0;")

    def call(self, i):
        t = i.target
        ret = hx(i.a + i.size)
        ctx = self.ctx
        # The host may point a call site elsewhere at start-up (wide.c);
        # rc_site_to[k] is then the new target.
        if t in ctx.lifted:
            k = ctx.site_index(i.a, t)
            self.w(f"RC_SPILL; if (rc_site_to[{k}]) rc_native(rc_site_to[{k}]); "
                   f"else RC_CALL({ctx.index[t]}, {hx(t)}, rc_{t:08X}, {ret}); RC_RELOAD;")
        elif ctx.import_index(t) is None:
            k = ctx.site_index(i.a, t)
            self.w(f"RC_SPILL; rc_native(rc_site_to[{k}] ? rc_site_to[{k}] : {self.native(t)}); RC_RELOAD;")
        else:
            self.w(f"RC_SPILL; RC_IMPORT({ctx.import_index(t)}); RC_RELOAD;")
        self.after_call(i)

    def native(self, t):
        """A call target outside the C. A cut function's own address may
        hold no jmp (the boot filler folds close ones), so it goes through
        its import (rc_imp_addr, filled at start-up)."""
        k = self.ctx.import_index(t)
        if k is None:
            if t not in self.ctx.lifted:
                self.ctx.native_calls.setdefault(t, set()).add(self.i.a)
            return hx(t)
        return f"rc_imp_addr[{k}]"

    def after_call(self, i):
        self.w(f"RC_FN({self.ctx.index[self.f.va]});")
        nxt = self.ins.get(i.a + i.size)
        if nxt is not None and nxt.fpu_in == i.fpu_in + 1:
            self.w(f"f{i.fpu_in} = R.st0;")

    def arith(self, i, mn):
        ops = i.ops
        wd = ops[0].size
        a = self.rd(ops[0])
        b = self.rd(ops[1], wd)
        if ops[1].type == X.X86_OP_IMM:
            b = self.redirect(ops[1].imm, i.cs.imm_offset) or hx(ops[1].imm & mask(wd))
        opc = {"add": "a + b", "sub": "a - b", "cmp": "a - b", "and": "a & b", "or": "a | b",
               "xor": "a ^ b", "test": "a & b", "adc": "a + b + cin", "sbb": "a - b - cin"}[mn]
        same = (ops[0].type == X.X86_OP_REG and ops[1].type == X.X86_OP_REG and ops[0].reg == ops[1].reg)
        if mn == "xor" and same:
            self.w(f"{{ uint32_t a = 0, b = 0, r = 0;")
        else:
            cin = "uint32_t cin = cf; " if mn in ("adc", "sbb") else ""
            self.w(f"{{ {cin}uint32_t a = {a}, b = {b}, r = {msk(opc, wd)};")
        kind = {"cmp": "sub", "test": "and"}.get(mn, mn)
        kind = "and" if kind in ("and", "or", "xor") else kind
        self.set_flags(self.arith_fx(kind, wd), ALL)
        if mn not in ("cmp", "test"):
            self.w("    " + self.wr(ops[0], "r"))
        if i.fused is not None:
            fk = {"cmp": "sub", "test": "and", "or": "and", "xor": "and"}.get(mn, mn)
            self.consumer(i.fused, self.fused_cond(fk, wd, cc_of(i.fused)))
        self.w("}")

    def shift(self, i, mn):
        ops = i.ops
        wd = ops[0].size
        bits = 8 * wd
        a = self.rd(ops[0])
        if len(ops) == 1:
            cnt, static = "1u", 1
        elif ops[1].type == X.X86_OP_IMM:
            static = ops[1].imm & 31
            if static == 0:
                return
            cnt = hx(static)
        else:
            cnt, static = "(ecx & 31u)", None
        w = self.w
        live = self.live() & (CF | OF if mn in ("rol", "ror") else ALL)
        w(f"{{ uint32_t c = {cnt}; if (c) {{ uint32_t a = {a}, r;")
        if mn in ("shl", "sal"):
            w(f"    r = {msk('a << c', wd)};")
            fx = {CF: f"((c <= {bits}) ? ((a >> ({bits} - c)) & 1u) : 0u)", OF: f"({sign('r', wd)} ^ ((a >> ({bits} - c)) & 1u))"}
        elif mn == "shr":
            w("    r = a >> c;")
            fx = {CF: "((a >> (c - 1)) & 1u)", OF: sign("a", wd)}
        elif mn == "sar":
            w(f"    r = {msk(f'(uint32_t)({sx('a', wd)} >> (c > {bits - 1} ? {bits - 1} : c))', wd)};")
            fx = {CF: f"(((uint32_t)({sx('a', wd)} >> (c - 1 > {bits - 1} ? {bits - 1} : c - 1))) & 1u)", OF: "0u"}
        elif mn == "rol":
            w(f"    {{ uint32_t k = c % {bits}; r = k ? {msk(f'(a << k) | (a >> ({bits} - k))', wd)} : a; }}")
            fx = {CF: "(r & 1u)", OF: f"({sign('r', wd)} ^ (r & 1u))"}
        else:
            w(f"    {{ uint32_t k = c % {bits}; r = k ? {msk(f'(a >> k) | (a << ({bits} - k))', wd)} : a; }}")
            fx = {CF: sign("r", wd), OF: f"({sign('r', wd)} ^ ((r >> {bits - 2}) & 1u))"}
        fx.update({ZF: "(r == 0)", SF: sign("r", wd), PF: "RC_PAR(r)"})
        for bit, n in FLAG_NAMES:
            if live & bit and bit in fx:
                w(f"    {n} = {fx[bit]};")
        w("    " + self.wr(ops[0], "r") + " } }")

    def imul(self, i):
        ops = i.ops
        w = self.w
        if len(ops) == 1:
            wd = ops[0].size
            s = self.rd(ops[0])
            if wd == 4:
                w(f"{{ int64_t p = (int64_t)(int32_t)eax * (int32_t){s}; eax = (uint32_t)p; edx = (uint32_t)((uint64_t)p >> 32);")
                self.set_flags({CF: "(p != (int32_t)p)", OF: "(p != (int32_t)p)", ZF: "0u", SF: "0u", PF: "0u"}, ALL)
                w("}")
                return
            if wd == 1:
                w(f"{{ int32_t p = (int32_t)(int8_t)eax * (int8_t){s}; eax = (eax & 0xFFFF0000u) | ((uint32_t)p & 0xFFFFu);")
                self.set_flags({CF: "(p != (int8_t)p)", OF: "(p != (int8_t)p)", ZF: "0u", SF: "0u", PF: "0u"}, ALL)
                w("}")
                return
            raise Unsupported("16-bit imul")
        wd = ops[0].size
        if len(ops) == 2:
            a, b = self.rd(ops[0]), self.rd(ops[1])
        else:
            a, b = self.rd(ops[1]), hx(ops[2].imm & mask(wd))
        w(f"{{ int64_t p = (int64_t){sx(a, wd)} * {sx(b, wd)}; uint32_t r = {msk('(uint32_t)p', wd)};")
        ov = f"(p != {sx('r', wd)})"
        self.set_flags({CF: ov, OF: ov, ZF: "(r == 0)", SF: sign("r", wd), PF: "RC_PAR(r)"}, ALL)
        w("    " + self.wr(ops[0], "r") + " }")

    def string(self, i):
        op = i.op0
        w = self.w
        wd = 1 if op in (0xA4, 0xAA, 0xAC, 0xA6, 0xAE) else (2 if 0x66 in i.cs.bytes[:4] else 4)
        bits = 8 * wd
        st = f"(df ? (uint32_t)-{wd} : {wd}u)"
        if op in (0xA4, 0xA5):
            body = f"WR{bits}(edi, RD{bits}(esi)); esi += {st}; edi += {st};"
        elif op in (0xAA, 0xAB):
            v = {1: "eax & 0xFFu", 2: "eax & 0xFFFFu", 4: "eax"}[wd]
            body = f"WR{bits}(edi, {v}); edi += {st};"
        elif op in (0xAC, 0xAD):
            dst = {1: "eax = (eax & 0xFFFFFF00u) | RD8(esi);", 2: "eax = (eax & 0xFFFF0000u) | RD16(esi);",
                   4: "eax = RD32(esi);"}[wd]
            body = f"{dst} esi += {st};"
        else:
            if op in (0xA6, 0xA7):
                load = f"uint32_t a = RD{bits}(esi), b = RD{bits}(edi); esi += {st}; edi += {st};"
            else:
                av = {1: "eax & 0xFFu", 2: "eax & 0xFFFFu", 4: "eax"}[wd]
                load = f"uint32_t a = {av}, b = RD{bits}(edi); edi += {st};"
            fx = self.arith_fx("sub", wd)
            flags = " ".join(f"{n} = {fx[bit]};" for bit, n in FLAG_NAMES)
            body = f"{{ {load} uint32_t r = {msk('a - b', wd)}; {flags} }}"
            if i.rep:
                stop = "!zf" if i.rep == 0xF3 else "zf"
                w(f"while (ecx) {{ {body} ecx--; if ({stop}) break; }}")
            else:
                w(body)
            return
        if i.rep:
            w(f"while (ecx) {{ {body} ecx--; }}")
        else:
            w(body)

    # x87
    def st(self, d, k):
        n = d - 1 - k
        if n < 0:
            raise Unsupported("x87 stack underflow")
        return f"f{n}"

    def x87(self, i):
        d = i.fpu_in
        if d is None:
            raise Unsupported("x87 depth unknown")
        op, m = i.op0, i.modrm
        reg, rm = (m >> 3) & 7, m & 7
        w = self.w
        st = lambda k: self.st(d, k)  # noqa: E731
        push = lambda v: w(f"f{d} = {v};")  # noqa: E731
        arith = {0: "{a} + {b}", 1: "{a} * {b}", 4: "{a} - {b}", 5: "{b} - {a}", 6: "{a} / {b}", 7: "{b} / {a}"}
        if (m >> 6) != 3:
            memop = next(o for o in i.ops if o.type == X.X86_OP_MEM)
            ad = self.addr(memop)
            if op in (0xD8, 0xDC, 0xDA, 0xDE):
                src = {0xD8: f"(double)RDF32({ad})", 0xDC: f"RDF64({ad})",
                       0xDA: f"(double)(int32_t)RD32({ad})", 0xDE: f"(double)(int16_t)RD16({ad})"}[op]
                if reg in (2, 3):
                    w(f"fcc = RC_FCMP({st(0)}, {src});")
                    return
                w(f"{st(0)} = " + arith[reg].format(a=st(0), b=src) + ";")
                return
            if op == 0xD9:
                if reg == 0:
                    return push(f"(double)RDF32({ad})")
                if reg in (2, 3):
                    return w(f"WRF32({ad}, (float){st(0)});")
                if reg == 5:
                    return w(f"R.fcw = RD16({ad}); rc_set_fcw(R.fcw);")
                if reg == 7:
                    return w(f"WR16({ad}, R.fcw);")
            if op == 0xDD:
                if reg == 0:
                    return push(f"RDF64({ad})")
                if reg in (2, 3):
                    return w(f"WRF64({ad}, {st(0)});")
                if reg == 7:
                    return w(f"WR16({ad}, fcc | {((8 - d) & 7) << 11:#x}u);")
            if op == 0xDB:
                if reg == 0:
                    return push(f"(double)(int32_t)RD32({ad})")
                if reg in (2, 3):
                    return w(f"WR32({ad}, rc_fist32({st(0)}, R.fcw));")
                if reg == 5:
                    return push(f"rc_ld80({ad})")
                if reg == 7:
                    return w(f"rc_st80({ad}, {st(0)});")
            if op == 0xDF:
                if reg == 0:
                    return push(f"(double)(int16_t)RD16({ad})")
                if reg in (2, 3):
                    return w(f"WR16({ad}, rc_fist16({st(0)}, R.fcw));")
                if reg == 5:
                    return push(f"(double)(int64_t)RD64({ad})")
                if reg == 7:
                    return w(f"WR64({ad}, rc_fist64({st(0)}, R.fcw));")
            bad(i)
        if op == 0xD8:
            if reg in (2, 3):
                return w(f"fcc = RC_FCMP({st(0)}, {st(rm)});")
            return w(f"{st(0)} = " + arith[reg].format(a=st(0), b=st(rm)) + ";")
        if op == 0xDC:
            # st(i) = st(i) op st(0), as in the SDM: DC E0+i (fsubr) is
            # st(0) - st(i), DC E8+i (fsub) st(i) - st(0); fdivr/fdiv alike
            sw = {0: "{a} + {b}", 1: "{a} * {b}", 4: "{a} - {b}", 5: "{b} - {a}", 6: "{a} / {b}", 7: "{b} / {a}"}
            if reg in (2, 3):
                bad(i)
            return w(f"{st(rm)} = " + sw[reg].format(a=st(0), b=st(rm)) + ";")
        if op == 0xDE:
            if m == 0xD9:
                return w(f"fcc = RC_FCMP({st(0)}, {st(1)});")
            sw = {0: "{a} + {b}", 1: "{a} * {b}", 4: "{a} - {b}", 5: "{b} - {a}", 6: "{a} / {b}", 7: "{b} / {a}"}
            # DE E0+i fsubrp: st(i) = st0 - st(i); DE E8+i fsubp: st(i) = st(i) - st0
            # DE F0+i fdivrp: st(i) = st0 / st(i); DE F8+i fdivp: st(i) = st(i) / st0
            return w(f"{st(rm)} = " + sw[reg].format(a=st(0), b=st(rm)) + ";")
        if op == 0xD9:
            if reg == 0:
                return push(st(rm))
            if reg == 1:
                return w(f"{{ double t = {st(0)}; {st(0)} = {st(rm)}; {st(rm)} = t; }}")
            simple = {0xE0: "-{a}", 0xE1: "fabs({a})", 0xFA: "sqrt({a})", 0xFE: "rc_fsin({a})",
                      0xFF: "rc_fcos({a})", 0xFC: "rc_frndint({a}, R.fcw)", 0xF0: "rc_f2xm1({a})"}
            if m in simple:
                return w(f"{st(0)} = " + simple[m].format(a=st(0)) + ";")
            if m == 0xD0:
                return
            if m == 0xE4:
                return w(f"fcc = RC_FCMP({st(0)}, 0.0);")
            consts = {0xE8: "1.0", 0xE9: "RC_L2T", 0xEA: "RC_L2E", 0xEB: "RC_PI", 0xEC: "RC_LG2",
                      0xED: "RC_LN2", 0xEE: "0.0"}
            if m in consts:
                return push(consts[m])
            if m == 0xF1:
                return w(f"{st(1)} = rc_fyl2x({st(1)}, {st(0)});")
            if m == 0xF3:
                return w(f"{st(1)} = rc_fpatan({st(1)}, {st(0)});")
            if m == 0xF2:
                return w(f"{st(0)} = rc_fptan({st(0)}); f{d} = 1.0;")
            if m == 0xFD:
                return w(f"{st(0)} = rc_fscale({st(0)}, {st(1)});")
            if m in (0xF5, 0xF8):
                fn = "rc_fprem1" if m == 0xF5 else "rc_fprem"
                return w(f"{st(0)} = {fn}({st(0)}, {st(1)}, &fcc);")
            bad(i)
        if op == 0xDA and m == 0xE9:
            return w(f"fcc = RC_FCMP({st(0)}, {st(1)});")
        if op == 0xDB:
            if m == 0xE2:
                return
            if 0xE8 <= m <= 0xF7:
                self.fcomi(st(0), st(rm))
                return
            bad(i)
        if op == 0xDD:
            if reg == 0:
                return
            if reg in (2, 3):
                return w(f"{st(rm)} = {st(0)};")
            if reg in (4, 5):
                return w(f"fcc = RC_FCMP({st(0)}, {st(rm)});")
            bad(i)
        if op == 0xDF:
            if m == 0xE0:
                top = ((8 - d) & 7) << 11
                return w(f"eax = (eax & 0xFFFF0000u) | fcc | {top:#x}u;")
            if 0xE8 <= m <= 0xF7:
                self.fcomi(st(0), st(rm))
                return
        bad(i)

    def fcomi(self, a, b):
        live = self.live()
        self.w(f"{{ uint32_t c = RC_FCMP({a}, {b});")
        fx = {ZF: "((c >> 14) & 1u)", PF: "((c >> 10) & 1u)", CF: "((c >> 8) & 1u)", OF: "0u", SF: "0u"}
        for bit, n in FLAG_NAMES:
            if live & bit:
                self.w(f"    {n} = {fx[bit]};")
        self.w("}")


def cc_of(c_ins):
    mn = c_ins.mn
    if mn in JCC:
        return mn[1:]
    if mn.startswith("set"):
        return mn[3:]
    return mn[4:]


# ---------------------------------------------------------------- driver

def lift_all(ctx):
    decoded, failed = {}, {}
    for va in ctx.starts:
        f = ctx.funcs[va]
        try:
            ins, order = decode(ctx, f)
            decoded[va] = (ins, order)
        except Unsupported as e:
            failed[va] = str(e)
    # x87 depth: two passes so callee return depths are known.
    ctx.ret_depth = {}
    for _ in range(2):
        for va, (ins, order) in decoded.items():
            if va in failed:
                continue
            try:
                ctx.ret_depth[va] = analyse_fpu(ctx, ins, order, va)
            except Unsupported:
                pass
    good = {}
    for va, (ins, order) in decoded.items():
        try:
            analyse_fpu(ctx, ins, order, va)
            live = analyse_flags(ins, order)
            good[va] = (ins, order, live)
        except Unsupported as e:
            failed[va] = str(e)
    ctx.lifted = set(good)
    ctx.order = sorted(good)
    ctx.index = {va: k for k, va in enumerate(ctx.order)}
    bodies = {}
    for va in ctx.order:
        ins, order, live = good[va]
        try:
            bodies[va] = Emitter(ctx, ctx.funcs[va], ins, order, live).emit()
        except Unsupported as e:
            failed[va] = str(e)
    if set(bodies) != ctx.lifted:
        # an emit failure changes the index; lift again without them
        for va in ctx.lifted - set(bodies):
            ctx.funcs.pop(va, None)
        ctx.starts = [s for s in ctx.starts if s in ctx.funcs]
        keep = dict(failed)
        b2, f2, g2 = lift_all(ctx)
        f2.update(keep)
        return b2, f2, g2
    return bodies, failed, good


def start_up_targets(ctx):
    """The C initialisers, C++ constructors and the fp init function."""
    fp, xi_a, xi_z, xc_a, xc_z = gb.cinit_tables(ctx.x, ctx.p.names)
    out = set()
    for a, z in ((xi_a, xi_z), (xc_a, xc_z)):
        for va in range(a, z, 4):
            t = ctx.u32(va)
            if t not in (0, 0xFFFFFFFF):
                out.add(t)
    if fp and ctx.u32(fp):
        out.add(ctx.u32(fp))
    return out


def discover(ctx):
    """Add unnamed functions the lifted C calls, or the C runtime's start-up
    tables name (a host without the x86 runs those as C too); returns how
    many."""
    known = sorted({s.va: s for s in ctx.p.syms if s.kind == "function" and s.size}.values(),
                   key=lambda s: s.va)
    starts = [s.va for s in known] + sorted(ctx.funcs)
    starts = sorted(set(starts))
    spans = sorted((s.va, s.va + s.size) for s in known)
    span_lo = [s[0] for s in spans]
    added = 0
    pointed = start_up_targets(ctx)
    for t in sorted(set(ctx.native_calls) | pointed):
        if t in ctx.funcs or t in ctx.cut:
            continue
        k = bisect.bisect_right(span_lo, t) - 1
        if (k >= 0 and t < max(hi for lo, hi in spans[:k + 1][-8:])
                and t not in ctx.native_calls):
            continue                        # inside a known function
        # A call into the middle of a function is a funclet (the C++
        # unwind helpers' local __finally blocks run on the caller's ebp):
        # it becomes a function of its own, up to the next start.
        sec = ctx.x.section_at(t)
        if sec is None or not sec.flags & 4:
            continue
        n = bisect.bisect_right(starts, t)
        end = starts[n] if n < len(starts) else sec.vaddr + sec.raw_size
        s = gb.Sym(f"fn_{t:08X}", t, "function", end - t, "game")
        ctx.funcs[t] = s
        ctx.names[t] = s.name
        added += 1
    ctx.starts = sorted(ctx.funcs)
    return added


def entry_patchable(ctx, va, size):
    """A 5-byte jmp fits over the start, and nothing jumps into those bytes."""
    if size < 5:
        return False
    return not any(va < t < va + 5 for t in ctx.interior_targets)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--xbe")
    ap.add_argument("--out", required=True)
    ap.add_argument("--jobs", type=int, default=32, help="number of rc_gen_NN.c files")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    gb.merge_symbols(a.out)
    p = gb.analyse(gb.find_xbe(a.xbe))
    ctx = Ctx(p)
    ctx.interior_targets = {t for _, (k, t) in p.found.items()}
    total = len(ctx.starts)
    total_bytes = sum(ctx.funcs[v].size for v in ctx.starts)
    bodies, failed, good = lift_all(ctx)
    # Code the PDB mapper didn't name: a call target that no function
    # covers starts one, up to the next known start. Lift again with them.
    for _ in range(4):
        found = discover(ctx)
        if not found:
            break
        ctx.native_calls, ctx.imports, ctx.import_at = {}, [], {}
        ctx.sites, ctx.site_at = [], {}
        bodies, failed, good = lift_all(ctx)
    total = len(ctx.starts)
    total_bytes = sum(ctx.funcs[v].size for v in ctx.starts)

    decls = ["/* Generated by tools/scripts/gen_recomp.py from the player's default.xbe. */",
             "#ifndef RC_DECLS_H", "#define RC_DECLS_H"]
    for va in ctx.order:
        decls.append(f"void rc_{va:08X}(void);")
    decls.append("#endif")
    write(os.path.join(a.out, "rc_decls.h"), "\n".join(decls) + "\n")

    per = max(1, (len(ctx.order) + a.jobs - 1) // a.jobs)
    for n in range(a.jobs):
        part = ctx.order[n * per:(n + 1) * per]
        text = ["/* Generated by tools/scripts/gen_recomp.py from the player's default.xbe. */",
                '#define RC_GENERATED 1', '#include "rc.h"', '#include "rc_decls.h"', ""]
        for va in part:
            text.append(bodies[va])
        write(os.path.join(a.out, f"rc_gen_{n:02d}.c"), "\n".join(text))

    tab = ["/* Generated by tools/scripts/gen_recomp.py from the player's default.xbe. */",
           '#include "rc.h"', '#include "rc_decls.h"', "",
           f"const uint32_t rc_func_count = {len(ctx.order)};",
           "const RcFunc rc_funcs[] = {"]
    patchable = 0
    for va in ctx.order:
        pt = entry_patchable(ctx, va, ctx.funcs[va].size)
        patchable += pt
        tab.append(f"    {{{hx(va)}, {ctx.funcs[va].size}u, rc_{va:08X}, {int(pt)}}},")
    tab.append("};")
    tab.append(f"uint8_t rc_active[{max(1, len(ctx.order))}];")
    tab.append("")
    tab.append(f"const uint32_t rc_import_count = {len(ctx.imports)};")
    tab.append("const RcImport rc_imports[] = {")
    for va, name in ctx.imports:
        tab.append(f'    {{{hx(va)}, "{name}"}},')
    tab.append("    {0, 0}};")
    tab.append(f"uint32_t rc_imp_addr[{max(1, len(ctx.imports))}];")
    tab.append(f"uint32_t rc_imp_calls[{max(1, len(ctx.imports))}];")
    tab.append("")
    tab.append(f"const uint32_t rc_site_count = {len(ctx.sites)};")
    tab.append("const uint32_t rc_sites[] = {")
    for site, t in ctx.sites:
        tab.append(f"    {hx(site)}, {hx(t)},")
    tab.append("    0, 0};")
    tab.append(f"uint32_t rc_site_to[{max(1, len(ctx.sites))}];")
    tab.append(f"const uint32_t rc_image_hi = {hx(max(s.vaddr + s.vsize for s in p.x.sections))};")
    # For hosts that load the image themselves (rc_x64.c): where the C
    # runtime's start-up tables and main are, the bytes each import pops,
    # and the state shadows RC_REDIR names.
    fp, xi_a, xi_z, xc_a, xc_z = gb.cinit_tables(p.x, p.names)
    main_va = next(va for va, n in p.names.items() if n == "_main")
    tab.append(f"const RcBoot rc_boot = {{{hx(p.x.kernel_thunk())}, {hx(fp)}, {hx(xi_a)}, {hx(xi_z)}, "
               f"{hx(xc_a)}, {hx(xc_z)}, {hx(main_va)}, {hx(p.x.h['timedate'])}, "
               f"{hx(p.x.h['image_size'])}}};")
    pops, _ = gb.import_pops(p.x, [n for _, n in ctx.imports], p.names)
    tab.append("const uint16_t rc_imp_pop[] = {")
    tab.append("    " + "".join("0xFFFFu, " if pops[n] is None else f"{pops[n]}u, " for _, n in ctx.imports)
               + "0};")
    # The kept x86 the C still calls (not lifted), by name: a host without
    # the x86 runs its own C for these (rc_hand_x64.c).
    tab.append(f"const uint32_t rc_kept_count = {len(ctx.native_calls)};")
    tab.append("const RcImport rc_kept[] = {")
    for t in sorted(ctx.native_calls):
        tab.append(f'    {{{hx(t)}, "{p.names.get(t, f"fn_{t:08X}")}"}},')
    tab.append("    {0, 0}};")
    tab.append(f"const uint32_t rc_redirect_count = {len(p.redirects)};")
    tab.append("const RcRedirect rc_redirects[] = {")
    for name, va, size in p.redirects:
        tab.append(f'    {{{hx(va)}, {hx(size)}, "{name}"}},')
    tab.append("    {0, 0, 0}};")
    write(os.path.join(a.out, "rc_table.c"), "\n".join(tab) + "\n")

    lifted_bytes = sum(ctx.funcs[v].size for v in ctx.order)
    reasons = collections.Counter(failed.values())
    lines = [f"functions {total} ({total_bytes} bytes)",
             f"lifted    {len(ctx.order)} ({lifted_bytes} bytes, {100.0 * lifted_bytes / max(1, total_bytes):.1f}%)",
             f"patchable {patchable}",
             f"x87 float returns {sum(1 for v in ctx.order if ctx.ret_depth.get(v) == 1)}",
             "", "not lifted, by reason:"]
    for r, n in reasons.most_common():
        lines.append(f"  {n:5d}  {r}")
    lines.append("")
    lines.append(f"imports the C calls directly: {len(ctx.imports)}")
    lines.append(f"kept x86 the C still calls or jumps to directly: {len(ctx.native_calls)} targets")
    for t, sites in sorted(ctx.native_calls.items()):
        lines.append(f"  {t:08X} {p.names.get(t, '(no symbol)')}: {len(sites)} sites")
    icalls = sum(1 for v in ctx.order for i in good[v][0].values() if i.kind == "icall")
    tables = sum(1 for v in ctx.order for i in good[v][0].values() if i.kind == "table")
    ijmps = sum(1 for v in ctx.order for i in good[v][0].values() if i.kind == "ijmp")
    x87 = sum(1 for v in ctx.order if any(fpu_info(i) for i in good[v][0].values()))
    lines.append(f"indirect call sites {icalls}, jump tables {tables}, other indirect jumps {ijmps}")
    lines.append(f"functions using the x87 {x87}")
    lines.append("")
    lines.append("not lifted:")
    for va in sorted(failed):
        f = p.names.get(va, "?")
        lines.append(f"  {va:08X} {f}: {failed[va]}")
    write(os.path.join(a.out, "report.txt"), "\n".join(lines) + "\n")
    # The lifted functions, one per line (switch_stubs.py --lifted).
    write(os.path.join(a.out, "lifted.txt"),
          "".join(f"0x{va:08X} {ctx.funcs[va].name}\n" for va in ctx.order))
    print(f"gen_recomp: lifted {len(ctx.order)} of {total} functions "
          f"({lifted_bytes} of {total_bytes} bytes), {patchable} patchable; report.txt has the rest")


def write(path, text):
    data = text.encode("utf-8")
    if os.path.exists(path):
        with open(path, "rb") as f:
            if f.read() == data:
                return
    with open(path, "wb") as f:
        f.write(data)


if __name__ == "__main__":
    main()
