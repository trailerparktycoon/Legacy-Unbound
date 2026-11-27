"""Post-compile fixes that make a cl.exe object link like the original.

    python tools/scripts/objfix.py OBJ...                  fix objects in place
    python tools/scripts/objfix.py --obj OUT -- CL ARGS...  compile, then fix OUT
    python tools/scripts/objfix.py --selftest               compile and link a test file

The ninja `cc` rule and fncmp.py run every compiled unit through this.
Two things in a /Gy object differ from what the retail link kept:

1. Unreferenced static functions. cl.exe inlines a static helper and still
   emits it out of line as a COMDAT. The retail link dropped those with
   /OPT:REF; ours links /OPT:NOREF (asm units hold code nothing visibly
   references), so here a COMDAT section that defines no external symbol
   and that no other kept section refers to is removed, with its symbols,
   relocations and associative sections. Repeated until nothing changes,
   so a static called only by a dropped static goes too.
2. Literal constants. A float or double literal the compiler puts in
   memory becomes a `__real@<hex>` COMDAT (`__xmm@<hex>` for 16 bytes,
   `??_C@...` for a /GF string). The original's copy is already in an asm
   .rdata unit, so each one still referenced becomes an undefined external
   that the asm copy satisfies: `__real@<hex>` is renamed `__real_<hex>`
   (the name C reaches as `_real_<hex>`, include/shared/rdata.h, and the
   name pdbmap.py gives the asm copy), `__xmm@<hex>` `__xmm_<hex>`, and a
   string keeps its decorated name. A literal only a dropped static used is
   removed with it.
3. Copies of functions another unit defines. An inline function, or a
   compiler-generated one, comes out of every object that uses it; the
   retail link kept one. With `imports` (cc.py passes the symbols.txt names
   outside the unit), such a COMDAT is removed and its references become
   undefined externals. Vector and scalar deleting destructors (`??_E`,
   `??_G`) that nothing in the object calls are removed too.

Objects with line numbers (/Zi) are left alone. The rewrite keeps the
order of everything that stays, so an object with nothing to fix comes out
byte-identical.
"""

import argparse
import os
import re
import struct
import subprocess
import sys

SCN_LNK_COMDAT = 0x1000
SEL_ASSOCIATIVE = 5
CLASS_EXTERNAL = 2
CLASS_STATIC = 3
CLASS_WEAK_EXTERNAL = 105
LITERAL_RE = re.compile(r"^(__real@|__xmm@|\?\?_C@)")
# Vector and scalar deleting destructors: cl emits them with every class that
# has a virtual destructor; the retail link kept only those something used.
GENERATED_RE = re.compile(r"^\?\?_[EG]")


def literal_import_name(name):
    """The name a literal COMDAT is imported under."""
    if name.startswith("__real@"):
        return "__real_" + name[7:]
    if name.startswith("__xmm@"):
        return "__xmm_" + name[6:]
    return name


class Symbol:
    def __init__(self, raw, aux, name):
        self.raw = raw            # 18 bytes
        self.aux = aux            # list of 18-byte records
        self.name = name
        self.value, self.sec, self.type, self.cls, _ = struct.unpack_from("<IhHBB", raw, 8)

    def is_section_symbol(self):
        return self.cls == CLASS_STATIC and self.value == 0 and len(self.aux) == 1 and self.sec > 0


class Obj:
    def __init__(self, blob):
        self.machine, nsec, self.stamp, symoff, nsym, self.opt_size, self.flags = \
            struct.unpack_from("<HHIIIHH", blob, 0)
        self.opt = blob[20:20 + self.opt_size]
        strtab = symoff + 18 * nsym
        self.strtab = blob[strtab:] if symoff else b""
        self.sections = []
        for i in range(nsec):
            o = 20 + self.opt_size + 40 * i
            name = blob[o:o + 8]
            vsize, vaddr, size, raw, relptr, lnptr, nrel, nln, flags = \
                struct.unpack_from("<IIIIIIHHI", blob, o + 8)
            if flags & 0x01000000:
                raise ValueError("relocation count overflow not supported")
            relocs = [list(struct.unpack_from("<IIH", blob, relptr + 10 * k)) for k in range(nrel)]
            data = blob[raw:raw + size] if raw else None
            self.sections.append(dict(name=self.long_name(name), vsize=vsize, vaddr=vaddr,
                                      size=size, data=data, relocs=relocs, nln=nln, flags=flags))
        self.symbols = []         # Symbol, or None for an aux slot
        i = 0
        while i < nsym:
            o = symoff + 18 * i
            raw = blob[o:o + 18]
            naux = raw[17]
            aux = [blob[o + 18 * (k + 1): o + 18 * (k + 2)] for k in range(naux)]
            s = Symbol(raw, aux, self.symbol_name(raw))
            self.symbols.append(s)
            self.symbols.extend([None] * naux)
            i += 1 + naux

    def string(self, off):
        return self.strtab[off:self.strtab.index(b"\0", off)].decode("latin1")

    def long_name(self, name):
        if name[:1] == b"/" and name[1:].rstrip(b"\0").isdigit():
            return self.string(int(name[1:].rstrip(b"\0")))
        return name.rstrip(b"\0").decode("latin1")

    def symbol_name(self, raw):
        if raw[:4] == b"\0\0\0\0":
            return self.string(struct.unpack_from("<I", raw, 4)[0])
        return raw[:8].rstrip(b"\0").decode("latin1")

    def write(self):
        strtab = bytearray(b"\0\0\0\0")
        strs = {}

        def intern(name):
            if name not in strs:
                strs[name] = len(strtab)
                strtab.extend(name.encode("latin1") + b"\0")
            return strs[name]

        def sec_name(name):
            b = name.encode("latin1")
            return b.ljust(8, b"\0") if len(b) <= 8 else f"/{intern(name)}".encode().ljust(8, b"\0")

        def sym_name(name):
            b = name.encode("latin1")
            return b.ljust(8, b"\0") if len(b) <= 8 else struct.pack("<II", 0, intern(name))

        hdr = 20 + self.opt_size + 40 * len(self.sections)
        body = bytearray()
        heads = bytearray()
        for s in self.sections:
            raw = relptr = 0
            if s["data"] is not None:
                raw = hdr + len(body)
                body += s["data"]
            if s["relocs"]:
                relptr = hdr + len(body)
                for r in s["relocs"]:
                    body += struct.pack("<IIH", *r)
            heads += sec_name(s["name"]) + struct.pack(
                "<IIIIIIHHI", s["vsize"], s["vaddr"], s["size"], raw, relptr, 0,
                len(s["relocs"]), 0, s["flags"])
        syms = bytearray()
        for s in self.symbols:
            if s is None:
                continue
            syms += sym_name(s.name) + s.raw[8:] + b"".join(s.aux)
        nsym = len(syms) // 18
        struct.pack_into("<I", strtab, 0, len(strtab))
        out = struct.pack("<HHIIIHH", self.machine, len(self.sections), self.stamp,
                          hdr + len(body), nsym, self.opt_size, self.flags)
        return out + self.opt + heads + body + syms + strtab


def fix(blob, imports=frozenset(), rename=None):
    """The fixed object, and a summary: (bytes, dropped names, imported names).

    `imports` names functions another unit already defines (cc.py passes the
    symbols.txt names outside this unit's ranges): a COMDAT defining one of
    them is removed, and still-referenced ones become undefined externals,
    as literals do.

    `rename` maps a name to the one to reference instead: an undefined
    external called by a second name of an ICF-folded function becomes a
    reference to the address's first name, which whichever unit holds it
    (asm or C) defines."""
    obj = Obj(blob)
    if any(s["nln"] for s in obj.sections):
        return blob, [], []
    renamed = False
    for s in obj.symbols:
        if s is not None and s.sec == 0 and s.cls == CLASS_EXTERNAL and rename and s.name in rename:
            s.name = rename[s.name]
            renamed = True
    nsec = len(obj.sections)
    syms = obj.symbols
    defined = {k: [] for k in range(1, nsec + 1)}     # section -> [symbol index]
    assoc = {}                                        # associative section -> parent
    for i, s in enumerate(syms):
        if s is None or s.sec <= 0:
            continue
        defined[s.sec].append(i)
        if s.is_section_symbol():
            num, sel = struct.unpack_from("<HB", s.aux[0], 12)
            if obj.sections[s.sec - 1]["flags"] & SCN_LNK_COMDAT and sel == SEL_ASSOCIATIVE:
                assoc[s.sec] = num

    def comdat_symbol(k):
        for i in defined[k]:
            if not syms[i].is_section_symbol():
                return i
        return None

    literal = {}                                      # section -> its COMDAT symbol index
    candidates = set()
    for k in range(1, nsec + 1):
        if not obj.sections[k - 1]["flags"] & SCN_LNK_COMDAT or k in assoc:
            continue
        c = comdat_symbol(k)
        if c is not None and (LITERAL_RE.match(syms[c].name) or syms[c].name in imports):
            literal[k] = c
            candidates.add(k)
        elif all(syms[i].cls != CLASS_EXTERNAL for i in defined[k]):
            candidates.add(k)
        elif c is not None and GENERATED_RE.match(syms[c].name):
            candidates.add(k)  # a compiler-generated function nothing here calls
    # Keep the roots, whatever kept sections refer to, and the associative
    # sections of kept sections (whose own references count from then on).
    keep = set()
    work = [k for k in range(1, nsec + 1) if k not in candidates and k not in assoc]
    while work:
        k = work.pop()
        if k in keep:
            continue
        keep.add(k)
        work += [syms[si].sec for _, si, _ in obj.sections[k - 1]["relocs"] if syms[si].sec > 0]
        work += [a for a, p in assoc.items() if p == k]
    imported = sorted(k for k in literal if k in keep)
    dropped = [k for k in range(1, nsec + 1) if k not in keep]
    if not imported and not dropped and not renamed:
        return blob, [], []
    gone = set(dropped) | set(imported)
    # An imported function's associative sections (.debug$F) go with it.
    gone |= {a for a, p in assoc.items() if p in gone}
    secmap, n = {}, 0
    for k in range(1, nsec + 1):
        if k not in gone:
            n += 1
            secmap[k] = n

    # New symbol table: old index -> new index.
    undefined = {}
    new_syms, index = [], {}
    dropped_names = [syms[i].name for k in dropped for i in defined[k]
                     if not syms[i].is_section_symbol()]
    imported_names = []
    for i, s in enumerate(syms):
        if s is None:
            continue
        if s.sec > 0 and s.sec in gone:
            if s.sec in literal and literal[s.sec] == i and s.sec in keep:
                name = literal_import_name(s.name)
                # An imported copy of a second name (a static the unit defined,
                # dropped because another unit holds the address) is a reference
                # like any other, so it goes to the first name too.
                if rename and name in rename:
                    name = rename[name]
                imported_names.append(name)
                if name in undefined:
                    index[i] = undefined[name]
                    continue
                s = Symbol(s.raw[:8] + struct.pack("<IhHBB", 0, 0, 0, CLASS_EXTERNAL, 0), [], name)
            else:
                continue
        elif s.sec > 0:
            raw = bytearray(s.raw)
            struct.pack_into("<h", raw, 12, secmap[s.sec])
            aux = list(s.aux)
            if s.is_section_symbol():
                a = bytearray(aux[0])
                num, = struct.unpack_from("<H", a, 12)
                if s.sec in assoc:
                    struct.pack_into("<H", a, 12, secmap[num])
                aux[0] = bytes(a)
            s = Symbol(bytes(raw), aux, s.name)
        if s.sec == 0 and s.cls == CLASS_EXTERNAL:
            if s.name in undefined:
                index[i] = undefined[s.name]
                continue
            undefined[s.name] = len(new_syms)
        index[i] = len(new_syms)
        new_syms.append(s)
        new_syms.extend([None] * len(s.aux))
    # Aux records that name a symbol: weak externals' and function definitions' tag index.
    for s in new_syms:
        if s is None or not s.aux:
            continue
        if s.cls == CLASS_WEAK_EXTERNAL or (s.cls == CLASS_EXTERNAL and s.type == 0x20):
            a = bytearray(s.aux[0])
            tag, = struct.unpack_from("<I", a, 0)
            if tag:
                if tag not in index:
                    raise ValueError(f"{s.name}: aux refers to a dropped symbol")
                struct.pack_into("<I", a, 0, index[tag])
            s.aux[0] = bytes(a)
    sections = []
    for k in range(1, nsec + 1):
        if k in gone:
            continue
        s = dict(obj.sections[k - 1])
        rel = []
        for off, si, typ in s["relocs"]:
            if si not in index:
                raise ValueError(f"section {k} refers to dropped symbol {syms[si].name}")
            rel.append([off, index[si], typ])
        s["relocs"] = rel
        sections.append(s)
    obj.sections = sections
    obj.symbols = new_syms
    return obj.write(), dropped_names, imported_names


def fix_file(path, verbose=False, imports=frozenset(), rename=None):
    with open(path, "rb") as f:
        blob = f.read()
    out, dropped, imported = fix(blob, imports, rename)
    if out != blob:
        with open(path, "wb") as f:
            f.write(out)
    if verbose:
        for n in dropped:
            print(f"objfix: {path}: dropped unreferenced {n}")
        for n in imported:
            print(f"objfix: {path}: {n} now comes from "
                  + ("the asm .rdata" if LITERAL_RE.match(n) or n.startswith(("__real_", "__xmm_"))
                     else "the unit that defines it"))
    return dropped, imported


SELFTEST_C = r"""
static int helper(int a) { return a * 3 + 1; }       /* inlined, then dropped */
static int kept(int a) { return a ? kept(a - 1) + 2 : 0; }
extern const double _real_3fd3333333333333;
float g; double gd, ge;
const char *msg(void) { return "hello"; }
void f(int x) { g = helper(x) / 64.0f; gd = 0.3 * x; ge = _real_3fd3333333333333 * x; }
int h(int x) { return kept(x); }
"""


def selftest():
    """Compile SELFTEST_C with the build's flags, fix it, check it, link it."""
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    sys.path.insert(0, root)
    import configure  # noqa: E402
    import coff  # noqa: E402
    cl = configure.find_tool(None, "GDL_CL", "tools/msvc7.0/Bin/CL.EXE")
    link = configure.find_tool(None, "GDL_LINK", "tools/msvc7.0/Bin/LINK.EXE", "link.exe")
    if not cl or not link:
        return ["no cl.exe or link.exe; run python tools/scripts/fetch_toolchain.py"]
    d = os.path.join(root, "build", "objfix-test")
    os.makedirs(d, exist_ok=True)
    src, obj = os.path.join(d, "t.c"), os.path.join(d, "t.obj")
    with open(src, "w") as f:
        f.write(SELFTEST_C)
    r = subprocess.run([cl] + configure.CFLAGS.split() + [f"/Fo{obj}", src],
                       capture_output=True, text=True)
    if r.returncode:
        return ["compile failed: " + (r.stdout + r.stderr).strip()[-200:]]
    dropped, imported = fix_file(obj)
    problems = []
    want_imp = {"__real_3fd3333333333333", "__real_3c800000", "??_C@_05CJBACGMB@hello?$AA@"}
    if dropped != ["_helper"]:
        problems.append(f"dropped {dropped}, want _helper only (_kept is called)")
    if set(imported) != want_imp:
        problems.append(f"imported {imported}, want {sorted(want_imp)}")
    o = Obj(open(obj, "rb").read())
    names = [s.name for s in o.symbols if s]
    if len([n for n in names if n == "__real_3fd3333333333333"]) != 1:
        problems.append("the literal and the extern of one constant are not one symbol")
    # Link against a stand-in for the asm units: the literals and globals defined.
    w = coff.ObjectWriter()
    k = w.add_section(".rdata", coff.characteristics(False, False), bytes(32))
    for i, n in enumerate(sorted(want_imp)):
        w.add_symbol(n, k, 8 * i)
    k = w.add_section(".data", coff.characteristics(False, True), bytes(32))
    for i, n in enumerate(("_g", "_gd", "_ge", "__fltused")):
        w.add_symbol(n, k, 8 * i)
    k = w.add_section(".text", coff.characteristics(True, False), b"\xc3")
    w.add_symbol("_start", k, 0, function=True)
    stub = os.path.join(d, "stub.obj")
    w.write(stub)
    r = subprocess.run([link, "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:WINDOWS", "/NODEFAULTLIB",
                        "/OPT:NOREF", "/ENTRY:start", f"/OUT:{os.path.join(d, 't.exe')}", obj, stub],
                       capture_output=True, text=True)
    if r.returncode:
        problems.append("link failed: " + " ".join(r.stdout.split())[-300:])
    return problems


def main():
    argv = sys.argv[1:]
    cmd = []
    if "--" in argv:
        i = argv.index("--")
        argv, cmd = argv[:i], argv[i + 1:]
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--obj", action="append", default=[], help="object the command writes")
    ap.add_argument("-v", action="store_true", help="list what was dropped and imported")
    ap.add_argument("--selftest", action="store_true", help=selftest.__doc__)
    ap.add_argument("objs", nargs="*")
    a = ap.parse_args(argv)
    if a.selftest:
        problems = selftest()
        print("\n".join(problems) or "objfix: selftest ok")
        return 1 if problems else 0
    if cmd:
        r = subprocess.run(cmd)
        if r.returncode:
            return r.returncode
    for p in a.objs + a.obj:
        fix_file(p, a.v)
    return 0


if __name__ == "__main__":
    sys.exit(main())
