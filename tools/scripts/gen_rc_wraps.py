#!/usr/bin/env python3
"""Import wrappers for the recompiled game code on 64-bit hosts.

    python3 tools/scripts/gen_rc_wraps.py --out build/x64/recomp/rc_wraps.c \\
        --lanes gdl_xdk_gfx.lib gdl_xdk_audio.lib gdl_xdk_xapi.lib

On a 64-bit host the recompiled C (gen_recomp.py) keeps the game's memory in
a 4 GB window and calls each cut function, an import, with its arguments on
the game's stack, as the original x86 did. This writes one wrapper per XDK
function a lane library defines, from the prototypes in include/xdk/*.h:
it reads the arguments from the game's stack (fastcall: ecx and edx first),
turns game addresses into host pointers (0 stays NULL), calls the lane,
turns a returned host pointer back into a game address, stores the result
where the x86 caller expects it (eax, edx:eax or st0) and pops what the
original popped. A T ** out-parameter goes through a host local.

The table is keyed by the decorated name the game's import has
(_Name@N stdcall, @Name@N fastcall, _Name cdecl), which src/recomp/rc_x64.c
matches against rc_imports at start-up. Functions whose arguments hold
pointers inside structs, callbacks or variable arguments are written by
hand in src/recomp/rc_wrap_x64.c (RC_MANUAL entries there), and this
script leaves them out. No game bytes are read; the output is ours.
"""

import argparse
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HEADERS = [os.path.join(ROOT, "include", "xdk", h) for h in ("d3d8.h", "d3d8_formats.h", "dsound.h", "xapi.h")]
TYPE_HEADERS = [os.path.join(ROOT, "include", "xdk", "xdk_types.h")]
MANUAL = os.path.join(ROOT, "src", "recomp", "rc_wrap_x64.c")

FLOATS = {"float", "FLOAT", "D3DVALUE"}
DOUBLES = {"double"}
INT64 = {"LONGLONG", "ULONGLONG", "REFERENCE_TIME", "int64_t", "uint64_t"}
# By-value types a wrapper can't read as one 32-bit word.
BY_VALUE_STRUCTS = {"LARGE_INTEGER", "ULARGE_INTEGER", "RECT", "D3DVECTOR", "D3DMATRIX"}
# Structs with pointer members that only a lane lays out (the game holds
# them by pointer and reads their leading DWORDs, never the pointers).
LANE_OWNED = {"D3DSurface"}

PROTO = re.compile(
    r"([A-Za-z_][\w\s\*]*?)\s*\b(WINAPI|__stdcall|__fastcall|__cdecl)\s+(\w+)\s*\(([^;{}()]*)\)\s*;")
TYPEDEF = re.compile(r"typedef\s+([^;{}]*?);")
FN_TYPEDEF = re.compile(r"typedef\s+[\w\s\*]+\(\s*(?:__stdcall|__cdecl|WINAPI)?\s*\*\s*(\w+)\s*\)")
DEFINE_GDL = re.compile(r"#define\s+(\w+)\s+(gdl_\w+)\s*$", re.M)


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


STRUCT_HEAD = re.compile(r"typedef\s+(struct|union)\s*(\w*)\s*\{")


def struct_typedefs(text, spans=None):
    """[(tag, body, declarators)] for each typedef struct/union { ... } X;,
    nested braces included."""
    out = []
    for m in STRUCT_HEAD.finditer(text):
        depth, i = 1, m.end()
        while i < len(text) and depth:
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
        end = text.find(";", i)
        if end < 0:
            continue
        out.append((m.group(2), text[m.end():i - 1], text[i:end]))
        if spans is not None:
            spans.append((m.start(), end + 1))
    return out


def strip_struct_typedefs(text):
    spans = []
    struct_typedefs(text, spans)
    for a, b in reversed(spans):
        text = text[:a] + " " + text[b:]
    return text


class Types:
    def __init__(self, texts):
        self.alias = {}       # name -> (base, stars)
        self.fnptr = set()
        self.ptr_structs = set()  # struct types with pointer members
        self.bodies = {}          # struct name -> its members' text
        for t in texts:
            body = re.sub(r"^\s*#.*$", " ", t, flags=re.M)
            for m in FN_TYPEDEF.finditer(body):
                self.fnptr.add(m.group(1))
            for tag, fields, tail in struct_typedefs(body):
                names = [n.strip() for n in tail.split(",")]
                has_ptr = "*" in fields
                for n in names + [tag]:
                    if n and "*" not in n:
                        self.bodies[n.strip()] = fields
                for n in names:
                    stars = n.count("*")
                    n = n.replace("*", "").strip()
                    if not n:
                        continue
                    if stars:
                        self.alias[n] = (tag or names[0].replace("*", "").strip(), stars)
                    if has_ptr:
                        self.ptr_structs.add(n)
                if has_ptr and tag:
                    self.ptr_structs.add(tag)
            flat = strip_struct_typedefs(body)
            for m in TYPEDEF.finditer(flat):
                d = m.group(1)
                if "(" in d:
                    continue
                d = re.sub(r"\b(const|struct|union|enum)\b", " ", d)
                parts = d.split(",")
                first = parts[0].strip()
                mm = re.match(r"(.*?)([\s\*]+)(\w+)$", first)
                if not mm:
                    continue
                base = mm.group(1).strip()
                stars0 = mm.group(2).count("*")
                self.alias[mm.group(3)] = (base, stars0)
                for extra in parts[1:]:
                    e = extra.strip()
                    self.alias[e.replace("*", "").strip()] = (base, e.count("*"))
        # Members of a pointer typedef type (LPWAVEFORMATEX) are pointers
        # too, and so are those of such a struct, nested (XINPUT_FEEDBACK).
        for _ in range(4):
            for n, fields in self.bodies.items():
                for word in re.findall(r"\b\w+\b", fields):
                    if ((word in self.alias and self.resolve(word, 0)[1] > 0 and word not in self.fnptr)
                            or word in self.ptr_structs):
                        self.ptr_structs.add(n)
        # Pointer typedefs to a struct with pointers count as that struct.
        for n, (b, s) in list(self.alias.items()):
            if s == 0 and b in self.ptr_structs:
                self.ptr_structs.add(n)

    def resolve(self, base, stars):
        seen = 0
        while base in self.alias and seen < 16 and base not in self.fnptr:
            b, s = self.alias[base]
            if b == base:
                break
            if base in self.ptr_structs and s == 0:
                break
            if s and base not in self.ptr_structs and (b in self.ptr_structs):
                # LPCDSBUFFERDESC -> DSBUFFERDESC *
                pass
            base, stars = b, stars + s
            seen += 1
        return base, stars


def parse_type(t):
    t = re.sub(r"\b(const|volatile|struct|union|enum)\b", " ", t)
    stars = t.count("*")
    base = t.replace("*", " ").split()
    return (base[-1] if base else "void"), stars


def split_param(p):
    """'const D3DRECT *pRects' -> ('const D3DRECT *', 'pRects')."""
    p = p.strip()
    m = re.match(r"(.*?)(\w+)\s*(\[\s*\d*\s*\])?$", p)
    if not m or not m.group(1).strip():
        return p, None
    ty = m.group(1)
    if m.group(3):
        ty += "*"
    return ty, m.group(2)


class Proto:
    def __init__(self, ret, conv, name, params, types):
        self.name = name
        self.conv = "fastcall" if conv == "__fastcall" else "cdecl" if conv == "__cdecl" else "stdcall"
        self.ret_text = ret.strip()
        self.ret = classify(types, self.ret_text)
        self.params = []
        self.why = None
        ps = [p for p in params.split(",") if p.strip()]
        if len(ps) == 1 and ps[0].strip() == "void":
            ps = []
        for p in ps:
            if p.strip() == "...":
                self.why = "variable arguments"
                break
            ty, nm = split_param(p)
            self.params.append((ty.strip(), classify(types, ty)))
        for ty, k in self.params + [(self.ret_text, self.ret)]:
            if k in ("manual", "fn"):
                self.why = f"argument type {ty}"
        size = sum(8 if k in ("f64", "i64") else 4 for _, k in self.params)
        self.arg_bytes = size
        if self.conv == "stdcall":
            self.decorated = f"_{name}@{size}"
        elif self.conv == "fastcall":
            self.decorated = f"@{name}@{size}"
        else:
            self.decorated = f"_{name}"


def classify(types, text):
    base, stars = parse_type(text)
    if base in types.fnptr and stars == 0:
        return "fn"
    base, stars = types.resolve(base, stars)
    if base in types.fnptr:
        return "fn"
    if stars == 0:
        if base == "void" or base == "VOID":
            return "void"
        if base in FLOATS:
            return "f32"
        if base in DOUBLES:
            return "f64"
        if base in INT64:
            return "i64"
        if base in BY_VALUE_STRUCTS or base in types.ptr_structs:
            return "manual"
        return "i32"
    if stars == 1:
        if base in types.ptr_structs and base not in LANE_OWNED:
            return "manual"
        return "ptr"
    if stars == 2:
        return "out"
    return "manual"


def read_protos():
    texts = [strip_comments(open(h, encoding="utf-8").read()) for h in HEADERS]
    types = Types(texts + [strip_comments(open(h, encoding="utf-8").read()) for h in TYPE_HEADERS])
    gdl_names = {}
    protos = []
    for t in texts:
        for m in DEFINE_GDL.finditer(t):
            gdl_names[m.group(1)] = m.group(2)
        body = re.sub(r"^\s*#.*$", " ", t, flags=re.M)
        body = strip_struct_typedefs(body)
        body = re.sub(r"typedef[^;]*;", " ", body)
        for m in PROTO.finditer(body):
            ret = re.sub(r".*\b(extern)\b", "", m.group(1))
            protos.append(Proto(ret, m.group(2), m.group(3), m.group(4), types))
    return protos, gdl_names


def lib_symbols(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"!<arch>\n":
        sys.exit(f"gen_rc_wraps: {path} is not a COFF archive")
    size = int(data[8 + 48: 8 + 58].decode().strip())
    body = data[8 + 60: 8 + 60 + size]
    n = struct.unpack_from(">I", body, 0)[0]
    return {x.decode("latin-1") for x in body[4 + 4 * n:].split(b"\0")[:n]}


def emit(p):
    w = [f"static void rcw_{p.name}(void)", "{", "    uint32_t sp = R.esp;"]
    args, outs, off, regs = [], [], 0, ["R.ecx", "R.edx"] if p.conv == "fastcall" else []
    for i, (ty, k) in enumerate(p.params):
        if k in ("i32", "ptr", "out") and regs:
            src = regs.pop(0)
        elif k in ("f64", "i64"):
            src = None
        else:
            src = f"RD32(sp + {off})"
            off += 4
        if k == "i32":
            w.append(f"    {ty} a{i} = ({ty}){src};")
        elif k == "f32":
            w.append(f"    float a{i} = RDF32(sp + {off - 4});")
        elif k == "f64":
            w.append(f"    double a{i} = RDF64(sp + {off});")
            off += 8
        elif k == "i64":
            w.append(f"    {ty} a{i} = ({ty})RD64(sp + {off});")
            off += 8
        elif k == "ptr":
            w.append(f"    {ty} a{i} = ({ty})rc_g2h({src});")
        elif k == "out":
            elem = ty.rstrip()[:-1].rstrip()  # one * fewer: D3DTexture **pp -> D3DTexture *
            w.append(f"    uint32_t g{i} = {src};")
            w.append(f"    {elem} t{i} = g{i} ? ({elem})rc_g2h(RD32(g{i})) : NULL;")
            outs.append(i)
        args.append(f"g{i} ? &t{i} : NULL" if k == "out" else f"a{i}")
    call = f"{p.name}({', '.join(args)})"
    r = p.ret
    if r == "void":
        w.append(f"    {call};")
    elif r == "ptr":
        w.append(f"    R.eax = rc_h2g((const void *){call});")
    elif r == "i32":
        w.append(f"    R.eax = (uint32_t){call};")
    elif r == "i64":
        w.append(f"    uint64_t r = (uint64_t){call};")
        w.append("    R.eax = (uint32_t)r;")
        w.append("    R.edx = (uint32_t)(r >> 32);")
    else:
        w.append(f"    R.st0 = (double){call};")
        w.append("    R.fdepth = 1;")
    for i in outs:
        w.append(f"    if (g{i})")
        w.append(f"        WR32(g{i}, rc_h2g((const void *)t{i}));")
    pop = p.arg_bytes if p.conv == "stdcall" else (off if p.conv == "fastcall" else 0)
    w.append(f"    R.esp = sp + {pop};" if pop else "    R.esp = sp;")
    w.append("}")
    return "\n".join(w)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True)
    ap.add_argument("--lanes", nargs="*", default=[])
    a = ap.parse_args()
    protos, gdl_names = read_protos()
    have = set()
    for lib in a.lanes:
        have |= lib_symbols(lib)
    manual = set(re.findall(r'RC_MANUAL\("([^"]+)"', open(MANUAL, encoding="utf-8").read()))
    out = ["/* Generated by tools/scripts/gen_rc_wraps.py from include/xdk/*.h. */",
           '#include "rc_x64.h"', "", '#include "xdk/d3d8.h"', '#include "xdk/d3d8_formats.h"', '#include "xdk/dsound.h"',
           '#include "xdk/xapi.h"', ""]
    table, skipped, seen = [], [], set()
    for p in protos:
        sym = gdl_names.get(p.name, p.name)
        if p.decorated in seen or p.decorated in manual:
            continue
        seen.add(p.decorated)
        if a.lanes and sym not in have:
            continue
        if p.why:
            skipped.append(f"{p.decorated}: {p.why}")
            continue
        out.append(emit(p))
        out.append("")
        table.append(f'    {{"{p.decorated}", rcw_{p.name}}},')
    out.append("const RcWrap rc_wraps[] = {")
    out += table
    out.append("    {0, 0}};")
    out.append("")
    out.append("/* Left for rc_wrap_x64.c (or a stub that stops the run):")
    out += [f" *   {s}" for s in skipped]
    out.append(" */")
    data = ("\n".join(out) + "\n").encode()
    if not (os.path.exists(a.out) and open(a.out, "rb").read() == data):
        with open(a.out, "wb") as f:
            f.write(data)
    print(f"gen_rc_wraps: {len(table)} wrappers, {len(skipped)} left for hand-written ones")


if __name__ == "__main__":
    main()
