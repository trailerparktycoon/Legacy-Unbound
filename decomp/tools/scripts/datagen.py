#!/usr/bin/env python3
"""Initialised-data units (src/data) from a recipe and the player's XBE.

A recipe (config/xbox/data_recipes/<path under src/data>.in) is the unit's C
text with every value the game supplies cut out: each number, character and
string an initialiser holds, and each piece of game text a comment quotes, is
a placeholder that says where in the XBE the value is and how it is written.
Types, names, struct shapes, sizes, pointers (symbol expressions) and
comments stay as they are. docs/data.md, "Recipes", has the format.

    python tools/scripts/datagen.py --gen OUT [--xbe X] [UNIT ...]
        write OUT/src/data/... from the recipes (all, or the units named)
    python tools/scripts/datagen.py --check [--xbe X] [UNIT ...]
        regenerate each recipe's unit and compare it with the committed one
    python tools/scripts/datagen.py --bootstrap [--xbe X] [UNIT ...]
        write recipes from the committed units (needs cl.exe)

The generator reads only the XBE and the recipe. The bootstrap finds where
each value lives by compiling the committed unit with every value replaced
by one of two marker values, a different mix per compile, so the bytes that
change name the value that owns them (about log2(values) + 2 compiles); it
then writes the recipe only if the generator turns it back into the
committed text byte for byte.
"""

import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
sys.path.insert(0, ROOT)
import splits as sp  # noqa: E402
from xbe import Xbe  # noqa: E402

DATA_DIR = "src/data/"
RECIPES = os.path.join(ROOT, "config", "xbox", "data_recipes")
PLACEHOLDER = re.compile(r"\$\{([a-z]+[0-9]*)@0x([0-9A-F]{8})(?::([^}]*))?\}")
INT_KINDS = {"i8": "<b", "u8": "<B", "i16": "<h", "u16": "<H", "i32": "<i", "u32": "<I",
             "i64": "<q", "u64": "<Q"}
FLOAT_KINDS = {"f32": "<f", "f64": "<d"}


# ---------------------------------------------------------------- generator

class Image:
    """The XBE's bytes by virtual address."""

    def __init__(self, path):
        self.x = Xbe.load(path)

    def read(self, va, n):
        s = self.x.section_at(va)
        if s is None or va + n > s.vaddr + s.raw_size:
            raise ValueError(f"{va:#x}+{n} is not in the XBE's raw data")
        o = va - s.vaddr
        return bytes(s.data[o:o + n])

    def cstr(self, va):
        s = self.x.section_at(va)
        o = va - s.vaddr
        return bytes(s.data[o:s.data.index(b"\0", o)])


def c_float(x, fmt):
    """The shortest %g literal that reads back as these bits (dataunit.py's rule)."""
    want = struct.pack("<" + fmt, x)
    for prec in range(6, 18):
        s = f"{x:.{prec}g}"
        if struct.pack("<" + fmt, float(s)) == want:
            if "e" not in s and "." not in s and "n" not in s:
                s += ".0"
            return s
    raise ValueError(f"no literal for {x!r}")


ESCAPES = {0x22: '\\"', 0x5C: "\\\\", 0x0A: "\\n", 0x09: "\\t", 0x0D: "\\r", 0x00: "\\0"}


def c_string(b):
    """A C string literal's contents for these bytes."""
    out = []
    for i, c in enumerate(b):
        if c in ESCAPES:
            e = ESCAPES[c]
            if c == 0 and i + 1 < len(b) and 0x30 <= b[i + 1] <= 0x37:
                e = "\\000"
            out.append(e)
        elif 0x20 <= c < 0x7F:
            out.append(chr(c))
        else:
            out.append(f"\\{c:03o}")
    return "".join(out)


def c_char(v):
    c = v & 0xFF
    if c == 0x27:
        return "'\\''"
    if c == 0x22:
        return "'\"'"
    return "'" + c_string(bytes([c])) + "'"


def fill(kind, va, fmt, img):
    """The C text for one placeholder."""
    if kind == "cstr":
        return img.cstr(va).decode("latin-1")
    if kind.startswith("str"):
        return '"' + c_string(img.read(va, int(kind[3:]))) + '"'
    fmt, _, suffix = (fmt or "").partition("+")
    if kind in FLOAT_KINDS:
        x, = struct.unpack(FLOAT_KINDS[kind], img.read(va, struct.calcsize(FLOAT_KINDS[kind])))
        if fmt == "g":
            return c_float(x, FLOAT_KINDS[kind][1]) + suffix
        if fmt.startswith("d"):  # an integer literal in a float field
            if x != int(x):
                raise ValueError(f"{va:#x}: {x!r} is not an integer")
            return fmt_int(int(x), fmt, 0) + suffix
        raise ValueError(f"bad float format {fmt!r}")
    if kind in INT_KINDS:
        f = INT_KINDS[kind]
        v, = struct.unpack(f, img.read(va, struct.calcsize(f)))
        if fmt == "c":
            return c_char(v)
        return fmt_int(v, fmt, struct.calcsize(f)) + suffix
    raise ValueError(f"bad placeholder kind {kind!r}")


def fmt_int(v, fmt, size):
    if fmt == "d":
        return str(v)
    m = re.fullmatch(r"([xX])([0-9]*)", fmt)
    if not m:
        raise ValueError(f"bad integer format {fmt!r}")
    sign = "-" if v < 0 else ""
    digits = f"{abs(v):0{m.group(2) or 0}{m.group(1)}}"
    return f"{sign}0x{digits}"


HEADER = "#@ "


def body(recipe_text):
    """The recipe without its header lines (unit range and variables)."""
    i = 0
    while recipe_text.startswith(HEADER, i):
        i = recipe_text.index("\n", i) + 1
    return recipe_text[i:]


def generate(recipe_text, img):
    recipe_text = body(recipe_text)
    return PLACEHOLDER.sub(lambda m: fill(m.group(1), int(m.group(2), 16), m.group(3), img),
                           recipe_text)


def recipe_path(unit):
    return os.path.join(RECIPES, unit[len(DATA_DIR):] + ".in")


def recipe_units():
    out = []
    for d, _, files in os.walk(RECIPES):
        for f in files:
            if f.endswith(".c.in"):
                rel = os.path.relpath(os.path.join(d, f[:-3]), RECIPES).replace(os.sep, "/")
                out.append(DATA_DIR + rel)
    return sorted(out)


def read_text(path):
    with open(path, encoding="latin-1", newline="") as f:
        return f.read()


def write_text(path, text):
    """Writes the file unless it already holds this text (so ninja's restat
    leaves the units' objects alone)."""
    if os.path.exists(path) and read_text(path) == text:
        return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + ".tmp", "w", encoding="latin-1", newline="") as f:
        f.write(text)
    os.replace(path + ".tmp", path)


# ---------------------------------------------------------------- bootstrap

TOKEN = re.compile(r"""
    (?P<ws>\s+)
  | (?P<comment>/\*.*?\*/|//[^\n]*)
  | (?P<pp>\#[^\n]*)
  | (?P<str>"(?:[^"\\\n]|\\.)*")
  | (?P<chr>'(?:[^'\\\n]|\\.)+')
  | (?P<num>\.?[0-9](?:[eEpP][-+]|[0-9A-Za-z_.])*)
  | (?P<id>[A-Za-z_][A-Za-z0-9_]*)
  | (?P<punct>.)
""", re.S | re.X)


def tokens(text):
    out, i = [], 0
    while i < len(text):
        m = TOKEN.match(text, i)
        kind = m.lastgroup
        if kind == "pp" and text[:i].rstrip(" \t")[-1:] not in ("", "\n"):
            kind = "punct"  # a '#' not at the start of a line
            m = re.compile(r".").match(text, i)
        out.append((kind, i, m.end()))
        i = m.end()
    return out


def value_tokens(text):
    """(start, end, kind) of each value an initialiser holds: numbers (with a
    unary minus), characters and strings. Addends after a symbol, subscripts
    and anything outside an initialiser are not values."""
    toks = tokens(text)
    sig = [t for t in toks if t[0] not in ("ws", "comment", "pp")]
    out, depth, init = [], 0, False
    for k, (kind, s, e) in enumerate(sig):
        tx = text[s:e]
        if kind == "punct":
            if tx in "({[":
                depth += 1
            elif tx in ")}]":
                depth -= 1
            elif tx == "=" and depth == 0:
                init = True
            elif tx == ";" and depth == 0:
                init = False
            continue
        if not init or kind not in ("num", "str", "chr") or tx == '""':
            continue  # an empty string holds no game text
        prev = text[sig[k - 1][1]:sig[k - 1][2]] if k else ""
        if kind == "num":
            if prev == "-":
                before = text[sig[k - 2][1]:sig[k - 2][2]]
                if before in ("{", ",", "=", "("):
                    out.append((sig[k - 1][1], e, "num"))
                continue  # binary minus: an addend
            if prev in ("+", "[", "*"):
                continue
        out.append((s, e, kind))
    return out


INT_LIT = re.compile(r"(-)?(0[xX])?([0-9A-Fa-f]+)([uUlL]*)")
FLOAT_LIT = re.compile(r"-?(?:[0-9]+\.[0-9]*|\.[0-9]+|[0-9]+)(?:[eE][-+]?[0-9]+)?([fFlL]?)")


def c_escape_len(lit):
    """The number of bytes a string literal's contents stand for."""
    body = lit[1:-1]
    n, i = 0, 0
    while i < len(body):
        if body[i] == "\\":
            m = re.match(r"\\(x[0-9A-Fa-f]+|[0-7]{1,3}|.)", body[i:])
            i += len(m.group(0))
        else:
            i += 1
        n += 1
    return n


def markers(kind, tx):
    """Two marker texts for a value: every byte of the field they fill differs,
    and neither is zero, so no variable becomes all zeros (cl would move it to
    .bss)."""
    if kind == "str":
        n = c_escape_len(tx)
        return '"' + "A" * n + '"', '"' + "B" * n + '"'
    if kind == "num" and re.search(r"[.eE]", tx) and not tx.lower().startswith(("0x", "-0x")):
        suf = FLOAT_LIT.fullmatch(tx).group(1)
        return "-1.0e30" + suf, "3.3e-29" + suf
    return "-1", "0x5A5A5A5A"


def cl_path():
    import configure
    for base in (ROOT, configure.main_checkout()):
        p = configure.find_tool(None, "GDL_CL", os.path.join(base, "tools", "msvc7.0", "Bin",
                                                              "CL.EXE"))
        if p:
            return p
    sys.exit("datagen: no cl.exe (tools/msvc7.0 here or in the main checkout, or GDL_CL)")


def compile_data(cl, text, d, tag):
    """The .data bytes and relocation offsets of a compiled unit."""
    import configure
    src, obj = os.path.join(d, f"u{tag}.c"), os.path.join(d, f"u{tag}.obj")
    with open(src, "w", encoding="latin-1", newline="") as f:
        f.write(text)
    inc = [f"/I{os.path.join(ROOT, 'include')}",
           f"/I{os.path.join(os.path.dirname(os.path.dirname(cl)), 'Include')}"]
    p = subprocess.run([cl] + configure.CFLAGS.split() + inc + [f"/Fo{obj}", src],
                       capture_output=True, text=True)
    if p.returncode:
        raise RuntimeError("cl failed: " + " | ".join(l for l in p.stdout.splitlines()
                                                      if "error" in l)[:400])
    with open(obj, "rb") as f:
        b = f.read()
    nsec, = struct.unpack_from("<H", b, 2)
    opt, = struct.unpack_from("<H", b, 16)
    found = []
    for k in range(nsec):
        o = 20 + opt + 40 * k
        name = b[o:o + 8].rstrip(bytes(1))
        sz, ptr, rptr = struct.unpack_from("<III", b, o + 16)
        nrel, = struct.unpack_from("<H", b, o + 32)
        if name == b".data":
            rel = sorted(struct.unpack_from("<I", b, rptr + 10 * i)[0] for i in range(nrel))
            found.append((bytes(b[ptr:ptr + sz]), rel, k + 1))
        elif name in (b".bss", b".rdata") and sz:
            raise RuntimeError(f"the unit has a {name.decode()} section")
    if len(found) != 1:
        raise RuntimeError(f"{len(found)} .data sections")
    data, rel, secno = found[0]
    # The variables: symbols defined in .data (external or static), by offset.
    symptr, nsym = struct.unpack_from("<II", b, 8)
    strtab = symptr + 18 * nsym
    vars_, i = [], 0
    while i < nsym:
        e = symptr + 18 * i
        raw = b[e:e + 8]
        value, sec, _, cls, naux = struct.unpack_from("<IhHBB", b, e + 8)
        if raw[:4] == bytes(4):
            off, = struct.unpack_from("<I", raw, 4)
            nm = b[strtab + off:b.index(b"\0", strtab + off)]
        else:
            nm = raw.rstrip(bytes(1))
        nm = nm.decode("latin-1")
        if sec == secno and cls in (2, 3) and not nm.startswith("."):
            vars_.append((value, nm[1:] if nm.startswith("_") else nm, cls == 3))
        i += 1 + naux
    return data, rel, sorted(vars_)


def field(owned, v1, v2, kind, tx):
    """(kind, offset) of the field a value fills, from its bytes under the two
    markers; owned is the sorted list of byte offsets that changed."""
    lo, hi = owned[0], owned[-1] + 1
    t1, t2 = markers(kind, tx)
    if kind == "str":
        return (f"str{hi - lo}", lo) if hi - lo == len(owned) else None
    cands = []
    if kind == "chr" or "." not in t1:  # integer markers
        for w, k in ((1, "8"), (2, "16"), (4, "32"), (8, "64")):
            cands.append((f"i{k}", lo, struct.pack("<q", -1)[:w],
                          struct.pack("<Q", 0x5A5A5A5A)[:w]))
        cands.append(("f32i", lo, struct.pack("<f", -1.0), struct.pack("<f", 0x5A5A5A5A)))
        cands.append(("f64i", hi - 8, struct.pack("<d", -1.0), struct.pack("<d", 0x5A5A5A5A)))
    else:
        f1, f2 = float(t1.rstrip("fFlL")), float(t2.rstrip("fFlL"))
        if t1[-1:] in "fF":
            f1, f2 = (struct.unpack("<f", struct.pack("<f", x))[0] for x in (f1, f2))
        cands.append(("f32", lo, struct.pack("<f", f1), struct.pack("<f", f2)))
        cands.append(("f64", hi - 8, struct.pack("<d", f1), struct.pack("<d", f2)))
    for k, o, b1, b2 in cands:
        if o < 0 or o > lo or o + len(b1) < hi:
            continue
        if v1[o:o + len(b1)] == b1 and v2[o:o + len(b2)] == b2:
            return k, o
    return None


def int_format(tx):
    """(signed, format) that print an integer literal as written."""
    m = INT_LIT.fullmatch(tx)
    if not m:
        return None
    neg, hexp, digits, suffix = m.groups()
    if hexp:
        if hexp != "0x":
            return None
        case = "X" if re.search("[A-F]", digits) else "x"
        if re.search("[a-f]", digits) and case == "X":
            return None
        pad = str(len(digits)) if len(digits) > 1 and digits[0] == "0" else ""
        f = case + pad
    else:
        if len(digits) > 1 and digits[0] == "0" or re.search("[A-Fa-f]", digits):
            return None
        f = "d"
    return bool(neg), f + ("+" + suffix if suffix else "")


def placeholder(kind, va, fmt=None):
    return "${" + kind + f"@0x{va:08X}" + (f":{fmt}" if fmt else "") + "}"


def symbol_vas():
    out = {}
    with open(os.path.join(ROOT, "config", "xbox", "symbols.txt"), encoding="utf-8") as f:
        for line in f:
            m = re.match(r"_?([A-Za-z_][A-Za-z0-9_]*) = [^:]+:0x([0-9A-Fa-f]+);", line)
            if m:
                out.setdefault(m.group(1), int(m.group(2), 16))
    return out


def comment_text(text, vals, img, syms):
    """Placeholders for game text a comment quotes: a quoted run equal to the
    text at an address on the same line (a symbol the line names, or a value
    the line holds)."""
    repl = []
    line_vas = {}
    for s, e, va in vals:
        line_vas.setdefault(text.count("\n", 0, s), []).append(va)
    for kind, s, e in tokens(text):
        if kind != "comment":
            continue
        ln = text.count("\n", 0, s)
        lstart = text.rfind("\n", 0, s) + 1
        lend = text.find("\n", e)
        line = text[lstart:lend if lend >= 0 else len(text)]
        cands = []
        for name in re.findall(r"[A-Za-z_][A-Za-z0-9_]*", line[:s - lstart]):
            m = re.fullmatch(r"lbl_([0-9A-F]{8})", name)
            if m:
                cands.append(int(m.group(1), 16))
            elif name in syms:
                cands.append(syms[name])
        cands += line_vas.get(ln, [])
        body = text[s:e]
        for m in re.finditer(r"(['\"])([^'\"\n]+)\1", body):
            q = m.group(2).encode("latin-1")
            for va in cands:
                try:
                    if img.cstr(va) == q:
                        repl.append((s + m.start(2), s + m.end(2), placeholder("cstr", va)))
                        break
                except (ValueError, AttributeError):
                    pass
    return repl


def bootstrap(unit, img, cl, syms, ranges):
    text = read_text(os.path.join(ROOT, unit))
    if "${" in text:
        raise RuntimeError("the unit has '${' in it")
    lo, hi = ranges[unit]
    vals = value_tokens(text)
    with tempfile.TemporaryDirectory() as d:
        d0, rel0, vars0 = compile_data(cl, text, d, "o")
        if len(d0) != hi - lo:
            raise RuntimeError(f".data is {len(d0):#x} bytes, the split {hi - lo:#x}")
        want = bytearray(img.read(lo, hi - lo))
        got = bytearray(d0)
        for r in rel0:
            got[r:r + 4] = want[r:r + 4]
        if got != want:
            i = next(i for i in range(len(got)) if got[i] != want[i])
            raise RuntimeError(f"the committed unit differs from the XBE at {lo + i:#x}")

        def variant(pick):
            out, last = [], 0
            for i, (s, e, kind) in enumerate(vals):
                out.append(text[last:s])
                out.append(markers(kind, text[s:e])[pick(i)])
                last = e
            out.append(text[last:])
            b, rel, _ = compile_data(cl, "".join(out), d, "v")
            if len(b) != len(d0) or rel != rel0:
                raise RuntimeError("a marker moved the layout")
            return b

        v1 = variant(lambda i: 0)
        v2 = variant(lambda i: 1)
        nbits = len(vals).bit_length()
        bits = [variant(lambda i, b=b: 0 if (i + 1) >> b & 1 else 1) for b in range(nbits)]
    owner = {}
    for j in range(len(d0)):
        if v1[j] == v2[j]:
            continue
        idx = sum(1 << b for b in range(nbits) if bits[b][j] == v1[j]) - 1
        if not 0 <= idx < len(vals):
            raise RuntimeError(f"byte {j:#x} has no single owner")
        owner.setdefault(idx, []).append(j)
    repl, located = [], []
    for i, (s, e, kind) in enumerate(vals):
        tx = text[s:e]
        if i not in owner:
            raise RuntimeError(f"value {tx!r} at line {text.count(chr(10), 0, s) + 1} "
                               "fills no byte")
        f = field(owner[i], v1, v2, kind, tx)
        if f is None:
            raise RuntimeError(f"value {tx!r} at line {text.count(chr(10), 0, s) + 1}: "
                               "no field fits its bytes")
        fk, off = f
        va = lo + off
        if fk.startswith("str"):
            p = placeholder(fk, va)
        elif kind == "chr":
            p = placeholder("u" + fk[1:], va, "c") if fk[0] == "i" else None
        elif fk in ("f32", "f64"):
            suf = FLOAT_LIT.fullmatch(tx).group(1)
            p = placeholder(fk, va, "g" + ("+" + suf if suf else ""))
        else:
            sf = int_format(tx)
            if sf is None:
                p = None
            elif fk in ("f32i", "f64i"):
                p = placeholder(fk[:3], va, sf[1]) if sf[1].startswith("d") else None
            else:
                p = placeholder(("i" if sf[0] else "u") + fk[1:], va, sf[1])
        if p is None:
            raise RuntimeError(f"value {tx!r} at line {text.count(chr(10), 0, s) + 1}: "
                               "no format writes it")
        repl.append((s, e, p))
        located.append((s, e, va))
    repl += comment_text(text, located, img, syms)
    out, last = [], 0
    for s, e, p in sorted(repl):
        out.append(text[last:s])
        out.append(p)
        last = e
    out.append(text[last:])
    starts = [v[0] for v in vars0] + [hi - lo]
    head = [f"{HEADER}datagen 1\n", f"{HEADER}unit {unit} .data 0x{lo:08X} 0x{hi:08X}\n"]
    head += [f"{HEADER}var {nm} 0x{lo + off:08X} 0x{starts[k + 1] - off:X}"
             + (" static" if st else "") + "\n" for k, (off, nm, st) in enumerate(vars0)]
    recipe = "".join(head) + "".join(out)
    back = generate(recipe, img)
    if back != text:
        a, b = back.splitlines(), text.splitlines()
        n = next((k for k in range(min(len(a), len(b))) if a[k] != b[k]), min(len(a), len(b)))
        raise RuntimeError(f"regenerates differently at line {n + 1}: "
                           f"{(a[n] if n < len(a) else '')[:120]!r}")
    return recipe, len(vals)


def data_ranges():
    out = {}
    for u in sp.load_splits(os.path.join(ROOT, "config", "xbox", "splits.txt")):
        if u.name.startswith(DATA_DIR):
            r = [(s.start, s.end) for s in u.ranges if s.section == ".data"]
            if len(r) == 1:
                out[u.name] = r[0]
    return out


# ---------------------------------------------------------------- audit

HEAD_LINE = re.compile(r"#@ (?:datagen 1|unit (\S+) \.data 0x([0-9A-F]{8}) 0x([0-9A-F]{8})"
                       r"|var [A-Za-z_][A-Za-z0-9_]* 0x[0-9A-F]{8} 0x[0-9A-F]+(?: static)?)\n")
NUM_ANY = re.compile(r"(?<![A-Za-z0-9_.])-?(?:0[xX][0-9A-Fa-f]+|[0-9]+\.[0-9]*(?:[eE][-+]?[0-9]+)?"
                     r"|[0-9]+)(?![A-Za-z0-9_.])")
RUN = 4  # this many XBE .data words in a row, written as literals, is a copy


def literal_word(tx):
    """A number as the 32-bit word C would store it (floats as float bits), or None."""
    try:
        if re.search(r"[.eE]", tx) and not tx.lower().lstrip("-").startswith("0x"):
            return struct.unpack("<I", struct.pack("<f", float(tx)))[0]
        return int(tx, 0) & 0xFFFFFFFF
    except (ValueError, OverflowError):
        return None


class DataWords:
    """The XBE's .data as 32-bit words, for finding literal copies of it."""

    def __init__(self, img):
        sec = img.x.section(".data")
        self.base, data = sec.vaddr, bytes(sec.data)
        self.words = struct.unpack(f"<{len(data) // 4}I", data[:len(data) // 4 * 4])
        self.at = {}
        for i, w in enumerate(self.words):
            self.at.setdefault(w, []).append(i)

    def runs(self, values):
        """(index, VA) of each run of RUN values that are consecutive .data words,
        skipping runs of small numbers only (sizes, counts and offsets)."""
        out = []
        for k in range(len(values) - RUN + 1):
            vs = tuple(values[k:k + RUN])
            if None in vs or all(v <= 0x10 or v == 0xFFFFFFFF for v in vs):
                continue
            for i in self.at.get(vs[0], ()):
                if self.words[i:i + RUN] == vs:
                    out.append((k, self.base + 4 * i))
                    break
        return out


def audit_text(name, text, img, words, recipe):
    """Problems in a recipe, or (recipe=False) in any C meant for export."""
    bad = []
    lo = hi = None
    if recipe:
        i = 0
        while text.startswith(HEADER, i):
            j = text.find("\n", i) + 1
            m = HEAD_LINE.fullmatch(text[i:j])
            if not m:
                bad.append(f"{name}: bad header line {text[i:j].strip()[:60]!r}")
            elif m.group(1):
                lo, hi = int(m.group(2), 16), int(m.group(3), 16)
            i = j
        if lo is None:
            bad.append(f"{name}: no '#@ unit' line")
        text = text[i:]
        for m in re.finditer(r"\$\{[^}\n]*\}?", text):
            p = PLACEHOLDER.fullmatch(m.group(0))
            kind = p.group(1) if p else None
            if not p or not (kind in INT_KINDS or kind in FLOAT_KINDS or kind == "cstr"
                             or re.fullmatch(r"str[1-9][0-9]*", kind)):
                bad.append(f"{name}: bad placeholder {m.group(0)[:40]!r}")
            elif kind != "cstr" and lo is not None and not lo <= int(p.group(2), 16) < hi:
                bad.append(f"{name}: {m.group(0)} is outside the unit's .data")
    plain = PLACEHOLDER.sub("X", text)
    for s, e, kind in value_tokens(plain):
        bad.append(f"{name}: line {plain.count(chr(10), 0, s) + 1}: a literal value "
                   f"{plain[s:e][:20]!r} outside a placeholder")
    toks = tokens(plain)
    for kind, s, e in toks:
        if kind in ("str", "chr") and plain[s:e] != '""':
            bad.append(f"{name}: line {plain.count(chr(10), 0, s) + 1}: literal "
                       f"{plain[s:e][:20]!r}")
    # Numbers in text order, comments included, for runs copied from .data.
    nums = [(m.start(), literal_word(m.group(0))) for m in NUM_ANY.finditer(plain)]
    if words:
        for k, va in words.runs([v for _, v in nums]):
            ln = plain.count("\n", 0, nums[k][0]) + 1
            bad.append(f"{name}: line {ln}: {RUN} literals in a row are the .data words at "
                       f"{va:#x}")
    if img:
        unit_words = set()
        if lo is not None:
            b = img.read(lo, hi - lo)
            unit_words = {w for w, in struct.iter_unpack("<I", b[:len(b) // 4 * 4])}
        for kind, s, e in toks:
            if kind != "comment":
                continue
            body, ln = plain[s:e], plain.count("\n", 0, s) + 1
            for m in re.finditer(r"(['\"])([^'\"\n]{3,})\1", body):
                if m.group(2).encode("latin-1") + b"\0" in img.x.blob:
                    bad.append(f"{name}: line {ln}: a comment quotes XBE text "
                               f"{m.group(0)[:30]!r}")
            for m in NUM_ANY.finditer(body):
                v = literal_word(m.group(0))
                # Sizes and offsets within the unit, and addresses, are layout.
                if v is None or v <= (hi - lo if lo is not None else 0x100) \
                        or img.x.section_at(v) is not None:
                    continue
                if v in unit_words:
                    bad.append(f"{name}: line {ln}: comment number {m.group(0)} is a word "
                               "of the unit's .data")
    return bad


def audit(img, files):
    """Every recipe, then FILES (recipes if they end .c.in, else exported C)."""
    words = DataWords(img) if img else None
    bad = []
    for u in recipe_units():
        bad += audit_text(os.path.relpath(recipe_path(u), ROOT).replace(os.sep, "/"),
                          read_text(recipe_path(u)), img, words, True)
    for f in files:
        bad += audit_text(f, read_text(f), img, words, f.endswith(".c.in"))
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--gen", metavar="OUT", help="write OUT/src/data/... from the recipes")
    g.add_argument("--check", action="store_true", help="compare with the committed units")
    g.add_argument("--bootstrap", action="store_true", help="recipes from the committed units")
    g.add_argument("--audit", action="store_true",
                   help="check the recipes (and FILES given as units) hold no game values; "
                   "with an XBE, also no game text or .data words")
    ap.add_argument("--xbe", help="default.xbe (default: orig/xbox here or in the main checkout)")
    ap.add_argument("--stamp", help="touch this file after --gen")
    ap.add_argument("--if-xbe", action="store_true",
                    help="with --check: succeed, checking nothing, when there is no XBE")
    ap.add_argument("units", nargs="*", help="src/data/... units (default: all)")
    a = ap.parse_args()
    import configure
    if a.audit:
        xbe = a.xbe or next((p for p in (os.path.join(b, "orig", "xbox", "default.xbe")
                                          for b in (ROOT, configure.main_checkout()))
                             if os.path.exists(p)), None)
        bad = audit(Image(xbe) if xbe else None, a.units)
        for b in bad:
            print(f"datagen: {b}")
        print(f"datagen: audit {'failed' if bad else 'clean'} ({len(recipe_units())} recipes"
              + ("" if xbe else "; no XBE, so text and .data words not checked") + ")")
        return 1 if bad else 0
    if a.if_xbe and not a.xbe and not any(
            os.path.exists(os.path.join(b, "orig", "xbox", "default.xbe"))
            for b in (ROOT, configure.main_checkout())):
        print("datagen: no XBE, nothing checked")
        return 0
    img = Image(configure.find_orig(a.xbe))
    if a.bootstrap:
        cl, syms, ranges = cl_path(), symbol_vas(), data_ranges()
        units = a.units or sorted(ranges)
        from concurrent.futures import ThreadPoolExecutor

        def one(u):
            try:
                return bootstrap(u, img, cl, syms, ranges)
            except (RuntimeError, ValueError, KeyError) as e:
                return e

        ok = 0
        with ThreadPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
            results = list(pool.map(one, units))
        for u, r in zip(units, results):
            if isinstance(r, Exception):
                print(f"datagen: {u}: {r}")
                continue
            recipe, n = r
            write_text(recipe_path(u), recipe)
            ok += 1
            print(f"datagen: {u}: {n} values")
        print(f"datagen: {ok} of {len(units)} recipes written")
        return 0 if ok == len(units) else 1
    units = a.units or recipe_units()
    bad = 0
    for u in units:
        text = generate(read_text(recipe_path(u)), img)
        if a.gen:
            write_text(os.path.join(a.gen, u), text)
        else:
            have = os.path.join(ROOT, u)
            if not os.path.exists(have):
                print(f"datagen: {u}: no committed unit to compare")
            elif read_text(have) != text:
                print(f"datagen: {u}: differs from the committed unit")
                bad += 1
    if a.check:
        print(f"datagen: {len(units) - bad} of {len(units)} units regenerate byte for byte")
    if a.stamp:
        with open(a.stamp, "w"):
            pass
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
