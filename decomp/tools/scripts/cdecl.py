"""C declarations for data units from shell3D.pdb's types (DIA2Dump t.txt).

bssunit.py and dataunit.py use this to write a variable in its real type
rather than as 32-bit words, so the port's 64-bit builds get pointers where
the game had them: pointer types, arrays of them, and structs, with the
struct definitions the PDB records. The Xbox layout is unchanged; both
tools still compile each unit and compare it with the XBE.

A struct is only written as one when its members tile it the way C would
lay them out (no unions, bitfields or unexplained holes); otherwise the
variable stays an array of words, as before.
"""

import re
import struct

BASE = {"char": 1, "signed char": 1, "unsigned char": 1, "bool": 1, "short": 2,
        "unsigned short": 2, "wchar_t": 2, "int": 4, "unsigned int": 4, "long": 4,
        "unsigned long": 4, "float": 4, "double": 8, "__int64": 8, "unsigned __int64": 8}
FMT = {"char": "b", "signed char": "b", "unsigned char": "B", "bool": "B", "short": "h",
       "unsigned short": "H", "wchar_t": "H", "int": "i", "unsigned int": "I", "long": "i",
       "unsigned long": "I", "__int64": "q", "unsigned __int64": "Q", "float": "f", "double": "d"}
C_KEYWORDS = {"auto", "break", "case", "char", "const", "continue", "default", "do", "double",
              "else", "enum", "extern", "float", "for", "goto", "if", "int", "long", "register",
              "return", "short", "signed", "sizeof", "static", "struct", "switch", "typedef",
              "union", "unsigned", "void", "volatile", "while", "new", "delete", "this", "class"}
ARRAY = re.compile(r"(.*)\[0x([0-9A-F]+)\]$")


def strip_cv(t):
    return re.sub(r"\b(const|volatile)\s+", "", t).strip()


class PdbTypes:
    """Struct layouts from t.txt, with member names."""

    def __init__(self, path):
        self.udt = {}
        cur = None
        member = re.compile(r"Data\s*:\s+this\+0x([0-9A-F]+), Member, Type: (.*), (\S+)$")
        for line in open(path, encoding="latin-1"):
            line = line.rstrip("\n")
            if line.startswith("UserDefinedType: ") and not line.startswith("UserDefinedType:  "):
                name = line[len("UserDefinedType: "):].strip()
                cur = [] if name not in self.udt else None
                if cur is not None:
                    self.udt[name] = cur
                continue
            if cur is not None and not line.startswith(" "):
                m = member.match(line.strip())
                if m:
                    cur.append((int(m.group(1), 16), strip_cv(m.group(2)), m.group(3)))
        self.cache = {}

    @staticmethod
    def tag(t):
        m = re.match(r"(struct|union|class) (\S+)$", t)
        return m.group(2) if m else None

    def layout(self, t):
        """(size, alignment), or None when the type can't be laid out."""
        t = strip_cv(t)
        if t in self.cache:
            return self.cache[t]
        self.cache[t] = None
        r = None
        m = ARRAY.match(t)
        if m:
            e = self.layout(m.group(1))
            r = (e[0] * int(m.group(2), 16), e[1]) if e else None
        elif t.endswith("*") or t.startswith("enum "):
            r = (4, 4)
        elif t in BASE:
            r = (BASE[t], BASE[t])
        elif self.tag(t) and self.udt.get(self.tag(t)):
            end, al = 0, 1
            for off, mt, _ in self.udt[self.tag(t)]:
                e = self.layout(mt)
                if e is None:
                    break
                end, al = max(end, off + e[0]), max(al, e[1])
            else:
                r = ((end + al - 1) // al * al, al)
        self.cache[t] = r
        return r

    def plain_struct(self, tag):
        """The members, if they tile the struct as C lays them out."""
        ms = self.udt.get(tag)
        if not ms or len({m[2] for m in ms}) != len(ms):
            return None
        pos = 0
        for off, mt, name in ms:
            e = self.layout(mt)
            if e is None or off != (pos + e[1] - 1) // e[1] * e[1]:
                return None  # a union, a bitfield or a hole
            pos = off + e[0]
        return ms

    def c_base(self, t):
        """C spelling of a non-array type, and whether it holds an address."""
        t = strip_cv(t)
        if t.endswith("*"):
            inner = strip_cv(t[:-1])
            if inner.startswith("function") or "(" in inner:
                return "void *", True
            ib, _ = self.c_base(inner)
            if ib is None:
                return "void *", True
            return ib + ("*" if ib.endswith("*") else " *"), True
        if t.startswith("enum "):
            return "int", False
        if t in BASE:
            return t, False
        tag = self.tag(t)
        if tag:
            return f"struct {c_ident(tag)}", None
        return None, False

    def declarator(self, t, name):
        """`base name[a][b]` for a PDB type, or None."""
        dims = []
        while True:
            m = ARRAY.match(strip_cv(t))
            if not m:
                break
            dims.append(int(m.group(2), 16))
            t = m.group(1)
        base, _ = self.c_base(t)
        if base is None:
            return None
        sep = "" if base.endswith("*") else " "
        return f"{base}{sep}{name}" + "".join(f"[{d}]" for d in dims)

    def needed_structs(self, t, out=None, seen=None):
        """Struct definitions a by-value use of t needs, dependencies first,
        or None if one can't be written."""
        out = [] if out is None else out
        seen = set() if seen is None else seen
        t = strip_cv(t)
        m = ARRAY.match(t)
        if m:
            return self.needed_structs(m.group(1), out, seen)
        if t.endswith("*") or t.startswith("enum ") or t in BASE:
            return out
        tag = self.tag(t)
        if not tag:
            return None
        if tag in seen:
            return out
        seen.add(tag)
        ms = self.plain_struct(tag)
        if ms is None:
            return None
        for _, mt, _ in ms:
            if self.needed_structs(mt, out, seen) is None:
                return None
        lines = [f"struct {c_ident(tag)} {{"]
        for off, mt, name in ms:
            d = self.declarator(mt, c_ident(name))
            if d is None:
                return None
            lines.append(f"    {d}; /* {off:#x} */")
        lines.append("};")
        out.append("\n".join(lines))
        return out

    def has_pointer(self, t):
        t = strip_cv(t)
        m = ARRAY.match(t)
        if m:
            return self.has_pointer(m.group(1))
        if t.endswith("*"):
            return True
        tag = self.tag(t)
        return bool(tag and self.udt.get(tag) and any(self.has_pointer(mt) for _, mt, _ in self.udt[tag]))

    def initializer(self, t, data, va, pointer):
        """C initializer for t's bytes at va; pointer(site) gives the C
        expression for a recovered address there, or None. None if a value
        can't be written (a float that doesn't read back, an address in a
        non-pointer member, a misaligned address)."""
        t = strip_cv(t)
        m = ARRAY.match(t)
        if m:
            et, n = m.group(1), int(m.group(2), 16)
            e = self.layout(et)
            if e is None:
                return None
            parts = [self.initializer(et, data[k * e[0]:(k + 1) * e[0]], va + k * e[0], pointer)
                     for k in range(n)]
            return None if None in parts else "{" + ", ".join(parts) + "}"
        if t.endswith("*"):
            p = pointer(va)
            if p is not None:
                base, _ = self.c_base(t)
                return p if base == "char *" else f"({base}){p}"
            v = int.from_bytes(data[:4], "little")
            return "0" if v == 0 else None
        if t.startswith("enum ") or t in FMT:
            fmt = "i" if t.startswith("enum ") else FMT[t]
            w = struct.calcsize(fmt)
            if any(pointer(va + k) is not None for k in range(w)):
                return None
            if fmt in "fd":
                return c_float(data[:w], fmt)
            return str(struct.unpack("<" + fmt, data[:w])[0])
        tag = self.tag(t)
        ms = self.plain_struct(tag) if tag else None
        if ms is None:
            return None
        parts = []
        for off, mt, _ in ms:
            e = self.layout(mt)
            p = self.initializer(mt, data[off:off + e[0]], va + off, pointer)
            if p is None:
                return None
            parts.append(p)
        return "{" + ", ".join(parts) + "}"


def c_ident(name):
    n = re.sub(r"\W", "_", name)
    return n + "_" if n in C_KEYWORDS else n


def c_float(v, fmt):
    """A literal that reads back as exactly these bits, or None."""
    x = struct.unpack("<" + fmt, v)[0]
    if x != x or x in (float("inf"), float("-inf")):
        return None
    for prec in range(6, 18):
        s = f"{x:.{prec}g}"
        if struct.pack("<" + fmt, float(s)) == v:
            if "e" not in s and "." not in s:
                s += ".0"
            return s + ("f" if fmt == "f" else "")
    return None
