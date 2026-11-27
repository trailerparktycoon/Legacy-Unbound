#!/usr/bin/env python3
"""Field tables for the disc structs the Switch expands on load
(src/game/model_expand.c).

The game reads some structs straight from its files, with 4-byte pointer
fields holding offsets. On a 64-bit host the C structs have 8-byte pointers,
so every field after the first pointer sits elsewhere. This reads each
struct's definition from the generated decomp headers, which mark every
field with its Xbox offset (/* 0x1C */), and writes a C table per struct:
the field's Xbox offset and size, its host offset (offsetof, so the host
compiler decides) and whether it's a pointer. Nothing from the game's files
is read; only the decomp's headers.

    python tools/scripts/gen_layouts.py --include build/gen/include --out layouts.c \\
        shared/mb_model.h:MODELHEADER shared/mb_model.h:ROMTEX mb/mb_objects.h:ROMOBJECT
"""
import argparse
import os
import re
import sys

SIZES = {"char": 1, "short": 2, "int": 4, "long": 4, "float": 4, "double": 8,
         "__int64": 8, "BYTE": 1, "WORD": 2, "DWORD": 4, "uint32_t": 4}


def file_ptrs(decl):
    """GDL_FILEPTR(T) x (shared/gdl_int.h, gdl-decomp #143): a pointer on
    32-bit builds, the file's 4-byte offset (uint32_t) on the others. The
    layouts here are for the 64-bit host, so it reads as uint32_t: the same
    four bytes on both sides, which the game's code rebases itself."""
    return re.sub(r"\bGDL_FILEPTR\s*\([^)]*\)", "uint32_t", decl)


def fail(msg):
    sys.exit("gen_layouts: " + msg)


def struct_body(text, name):
    m = re.search(r"typedef\s+struct\s+" + re.escape(name) + r"\s*\{(.*?)\}\s*" + re.escape(name) + r"\s*;",
                  text, re.S)
    if not m:
        fail(f"no typedef struct {name}")
    return m.group(1)


def base_size(typ):
    words = [w for w in re.sub(r"\b(unsigned|signed|const|volatile|struct)\b", " ", typ).split() if w]
    return SIZES.get(words[-1]) if words else None


def fields(body, name):
    out = []
    for line in body.splitlines():
        m = re.match(r"\s*(.+?)\s*;\s*/\*\s*0x([0-9A-Fa-f]+)\b[^*]*\*/", line)
        if not m:
            if line.strip() and not line.strip().startswith("/*"):
                fail(f"{name}: a field without an offset comment: {line.strip()}")
            continue
        decl, off = file_ptrs(m.group(1)), int(m.group(2), 16)
        fm = re.match(r"(.*?)(\**)\s*(\w+)\s*((?:\[\s*\w+\s*\])*)$", decl)
        if not fm:
            fail(f"{name}: can't read {decl}")
        typ, stars, fname, dims = fm.groups()
        count = 1
        for d in re.findall(r"\[\s*(\w+)\s*\]", dims):
            count *= int(d, 0)
        ptr = bool(stars)
        size = 4 if ptr else base_size(typ)
        out.append({"name": fname, "xoff": off, "ptr": ptr, "count": count, "esize": size})
    return out


# ---- flattened layouts, for data stubs (switch_stubs.py, datafill.c) ----
#
# A data stub the decomp declares as a struct (extern PSYSINFO psi) is
# filled from the XBE in the Xbox layout, but the code reads it in the host
# one: hardware run 16 read psi.ddebug from the colour table after psi. A
# flattened layout lists every leaf field of the struct (nested structs and
# arrays of them unrolled) with its Xbox offset and size and whether it is
# a pointer; the host offset is offsetof in the generated C, so the compiler
# decides it. Structs with unions, bit fields, or a field without an offset
# comment can't be flattened and stay raw.

class LayoutError(Exception):
    pass


SCALARS = dict(SIZES, **{"u8": 1, "u16": 2, "u32": 4, "s8": 1, "s16": 2, "s32": 4,
                         "uint8_t": 1, "uint16_t": 2, "uint32_t": 4, "int8_t": 1, "int16_t": 2,
                         "int32_t": 4, "BOOL": 4, "UINT": 4, "bool": 1, "uint64_t": 8, "int64_t": 8})
MAX_LEAVES = 4096


class Headers:
    """The struct definitions and scalar typedefs in an include tree, by
    name: the header defining each, its tag and its body."""

    def __init__(self, include):
        self.structs, self.scalars, self.cache = {}, {}, {}
        for dp, dirs, files in os.walk(include):
            dirs.sort()
            for f in sorted(files):
                if not f.endswith(".h"):
                    continue
                path = os.path.join(dp, f)
                rel = os.path.relpath(path, include).replace(os.sep, "/")
                with open(path, encoding="utf-8", errors="replace") as fh:
                    text = fh.read()
                for m in re.finditer(r"typedef\s+struct\s+(\w+)\s*\{(.*?)\}\s*(\w+)\s*;", text, re.S):
                    for n in (m.group(1), m.group(3)):
                        self.structs.setdefault(n, (rel, m.group(1), m.group(2)))
                for m in re.finditer(r"(?ms)^struct\s+(\w+)\s*\{(.*?)^\}\s*;", text):
                    self.structs.setdefault(m.group(1), (rel, m.group(1), m.group(2)))
                for m in re.finditer(r"(?m)^typedef\s+((?:unsigned\s+|signed\s+)?\w+)\s+(\w+)\s*;", text):
                    w = m.group(1).split()[-1]
                    if w in SCALARS:
                        self.scalars.setdefault(m.group(2), SCALARS[w])

    def scalar(self, typ):
        """The size of a scalar type, or None when it isn't one."""
        if re.search(r"\bunion\b", typ):
            raise LayoutError(f"a union ({typ.strip()})")
        if re.match(r"\s*enum\b", typ):
            return 4
        words = re.sub(r"\b(unsigned|signed|const|volatile|struct)\b", " ", typ).split()
        if not words:
            return 4 if re.search(r"\b(unsigned|signed)\b", typ) else None
        return SCALARS.get(words[-1]) or self.scalars.get(words[-1])

    def layout(self, name, depth=0):
        """(header, tag, leaves, Xbox size, Xbox alignment) for struct name;
        each leaf is (member designator, Xbox offset, Xbox size, pointer)."""
        if name in self.cache:
            return self.cache[name]
        if depth > 8:
            raise LayoutError(f"{name}: nested too deep")
        if name not in self.structs:
            raise LayoutError(f"no struct {name} in the headers")
        header, tag, body = self.structs[name]
        out, size, align = [], 0, 1
        for line in body.splitlines():
            line = re.sub(r"//.*", "", line)
            m = re.match(r"\s*(.+?)\s*;\s*/\*\s*0x([0-9A-Fa-f]+)\b[^*]*\*/", line)
            if not m:
                if line.strip() and not line.strip().startswith(("/*", "*")):
                    raise LayoutError(f"{name}: a field without an offset comment: {line.strip()}")
                continue
            decl, off = file_ptrs(m.group(1)), int(m.group(2), 16)
            if ":" in decl:
                raise LayoutError(f"{name}: a bit field")
            fp = re.match(r".*?\(\s*\*\s*(\w+)\s*\)\s*[\[(].*$", decl)
            if fp:                       # T (*x)[3] or T (*x)(args): one pointer
                out.append((fp.group(1), off, 4, True))
                size, align = max(size, off + 4), max(align, 4)
                continue
            fm = re.match(r"(.*?)(\**)\s*(\w+)\s*((?:\[\s*\w+\s*\])*)$", decl)
            if not fm:
                raise LayoutError(f"{name}: can't read {decl}")
            typ, stars, fname, dims = fm.groups()
            count = 1
            for d in re.findall(r"\[\s*(\w+)\s*\]", dims):
                try:
                    count *= int(d, 0)
                except ValueError:
                    raise LayoutError(f"{name}.{fname}: array size {d}")
            if stars:
                out.append((fname, off, 4 * count, True))
                size, align = max(size, off + 4 * count), max(align, 4)
                continue
            es = self.scalar(typ)
            if es:
                out.append((fname, off, es * count, False))
                size, align = max(size, off + es * count), max(align, min(es, 8))
                continue
            sub = re.sub(r"\b(const|volatile|struct)\b", " ", typ).split()[-1]
            _, _, sleaves, ssize, salign = self.layout(sub, depth + 1)
            if not any(p for _, _, _, p in sleaves):
                out.append((fname, off, ssize * count, False))     # no pointers: the same bytes
            else:
                for i in range(count):
                    pre = f"{fname}[{i}]" if dims else fname
                    out += [(f"{pre}.{p}", off + i * ssize + so, sx, sp) for p, so, sx, sp in sleaves]
            size, align = max(size, off + ssize * count), max(align, salign)
            if len(out) > MAX_LEAVES:
                raise LayoutError(f"{name}: over {MAX_LEAVES} fields")
        if not out:
            raise LayoutError(f"{name}: no fields")
        size = (size + align - 1) // align * align
        self.cache[name] = (header, tag, out, size, align)
        return self.cache[name]


def flat_table(headers, name):
    """(the header it needs, C for gdl_dlayout_<name>, the Xbox size):
    one flattened layout. LayoutError when the struct can't be flattened."""
    header, tag, leaves, xsize, _ = headers.layout(name)
    t = f"struct {tag}"
    rows = [f"    {{\"{path}\", 0x{xoff:X}, 0x{xs:X}, offsetof({t}, {path}), "
            f"{xs // 4 if ptr else 1}, {'GDL_FIELD_PTR' if ptr else 'GDL_FIELD_RAW'}}},"
            for path, xoff, xs, ptr in leaves]
    text = "\n".join([f"static const GdlField dfields_{name}[] = {{"] + rows + ["};",
                     f"const GdlLayout gdl_dlayout_{name} = {{\"{name}\", 0x{xsize:X}, sizeof({t}), "
                     f"{len(leaves)}, dfields_{name}}};", ""])
    return header, text, xsize


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--include", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("structs", nargs="+", help="header:STRUCT")
    a = ap.parse_args()
    lines = ["/* Generated by tools/scripts/gen_layouts.py from the decomp's headers. */",
             "#include <stddef.h>", '#include "layouts.h"']
    heads = []
    for spec in a.structs:
        h = spec.split(":")[0]
        if h not in heads:
            heads.append(h)
    lines += [f'#include "{h}"' for h in heads] + [""]
    for spec in a.structs:
        header, name = spec.split(":")
        with open(os.path.join(a.include, header), encoding="utf-8", errors="replace") as f:
            fl = fields(struct_body(f.read(), name), name)
        # Each field's Xbox size: up to the next offset, or from its type (the last).
        for i, x in enumerate(fl):
            if i + 1 < len(fl):
                x["xsize"] = fl[i + 1]["xoff"] - x["xoff"]
            elif x["esize"]:
                x["xsize"] = x["esize"] * x["count"]
            else:
                fail(f"{name}.{x['name']}: unknown size")
        xtotal = fl[-1]["xoff"] + fl[-1]["xsize"]
        lines.append(f"static const GdlField {name}_fields[] = {{")
        for x in fl:
            kind = "GDL_FIELD_PTR" if x["ptr"] else "GDL_FIELD_RAW"
            lines.append(f"    {{\"{x['name']}\", 0x{x['xoff']:X}, 0x{x['xsize']:X}, offsetof({name}, {x['name']}), "
                         f"{x['count'] if x['ptr'] else 1}, {kind}}},")
        lines.append("};")
        lines.append(f"const GdlLayout gdl_layout_{name} = {{\"{name}\", 0x{xtotal:X}, sizeof({name}), "
                     f"{len(fl)}, {name}_fields}};")
        lines.append("")
    text = "\n".join(lines) + "\n"
    old = open(a.out).read() if os.path.exists(a.out) else None
    if old != text:
        with open(a.out, "w", newline="\n") as f:
            f.write(text)


if __name__ == "__main__":
    main()
