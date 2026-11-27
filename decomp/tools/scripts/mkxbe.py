"""Rebuild an XBE from the linked PE, and check its SHA-1.

The image headers (certificate, signature, library versions, logo, kernel
thunk table address) are taken from the original XBE: they come from the
image builder, not from code we rebuild. Every linked section's bytes come
from the PE, its address and size are checked against the original, and its
digest is recomputed. Sections the image builder inserted ($$XTIMAGE and the
like) are carried over unchanged.

    python tools/scripts/mkxbe.py --orig ORIG.xbe --pe LINKED.exe --out OUT.xbe
    python tools/scripts/mkxbe.py --check OUT.xbe --sha1 FILE [--stamp S]
"""

import argparse
import hashlib
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import coff  # noqa: E402
import splits as sp  # noqa: E402
from xbe import Xbe, rebuild, relayout  # noqa: E402


def read_map(path):
    """{symbol: VA} from a LINK /MAP file's public symbol lines."""
    out = {}
    if os.path.exists(path):
        with open(path, encoding="latin-1") as f:
            for line in f:
                p = line.split()
                if len(p) >= 3 and ":" in p[0] and len(p[2]) == 8:
                    try:
                        out.setdefault(p[1], int(p[2], 16))
                    except ValueError:
                        pass
    return out


def linked_from_pe(x, pe):
    out = {}
    for s in sp.linked_sections(x):
        p = pe.section(s.name)
        if p is None:
            raise SystemExit(f"mkxbe: {s.name} is missing from the linked image")
        # Trailing zeros stay virtual, as the image builder left them (the
        # loader zero-fills a section past its raw data).
        data = bytes(p.data[:p.vsize]).rstrip(bytes(1))
        out[s.name] = (p.vaddr, p.vsize, data)
    return out


def header_targets(x, pe, mapfile):
    syms = read_map(mapfile)
    tls = syms.get("__xbe_tls", x.h["tls_addr"])
    thunks = syms.get("__xbe_thunks", x.kernel_thunk())
    return pe.entry, tls, thunks


def build(a):
    x = Xbe.load(a.orig)
    pe = coff.PeImage.load(a.pe)
    mapfile = os.path.splitext(a.pe)[0] + ".map"
    if a.relayout:
        # Non-matching: sections may have moved or changed size.
        linked = linked_from_pe(x, pe)
        entry, tls, thunks = header_targets(x, pe, mapfile)
        grow = sum(v[1] for v in linked.values()) - sum(s.vsize for s in sp.linked_sections(x))
        out = relayout(x, linked, entry, tls, thunks, x.h["pe_image_size"] + grow)
        with open(a.out, "wb") as f:
            f.write(out)
        return 0
    errors = []
    contents = {}
    for s in sp.linked_sections(x):
        p = pe.section(s.name)
        if p is None:
            errors.append(f"{s.name}: missing from the linked image")
            continue
        if p.vaddr != s.vaddr or p.vsize != s.vsize:
            errors.append(f"{s.name}: linked at {p.vaddr:#x}+{p.vsize:#x}, "
                          f"original {s.vaddr:#x}+{s.vsize:#x}")
            continue
        data = p.data[:s.raw_size]
        contents[s.name] = data + bytes(s.raw_size - len(data))
    if pe.entry != x.entry():
        errors.append(f"entry point {pe.entry:#x}, original {x.entry():#x}")
    if errors:
        print("mkxbe: layout differs from the original (see tools/scripts/xbediff.py):")
        print("\n".join("  " + e for e in errors))
        return 1
    out = rebuild(x, contents)
    # The non-matching path must reproduce a matching link exactly.
    entry, tls, thunks = header_targets(x, pe, mapfile)
    again = relayout(x, {n: (x.section(n).vaddr, x.section(n).vsize, d) for n, d in contents.items()},
                     entry, tls, thunks)
    if again != out:
        i = next((i for i in range(min(len(out), len(again))) if out[i] != again[i]),
                 min(len(out), len(again)))
        print(f"mkxbe: the relayout path differs from the original at file offset {i:#x}")
        return 1
    with open(a.out, "wb") as f:
        f.write(out)
    return 0


def check(a):
    with open(a.sha1) as f:
        want = f.read().split()[0].lower()
    with open(a.check, "rb") as f:
        got = hashlib.sha1(f.read()).hexdigest()
    if got != want:
        print(f"{a.check}: FAIL sha1 {got}, expected {want}")
        print(f"  compare: python tools/scripts/xbediff.py <original.xbe> {a.check}")
        return 1
    print(f"{a.check}: OK")
    if a.stamp:
        with open(a.stamp, "w") as f:
            f.write(got + "\n")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--orig")
    ap.add_argument("--pe")
    ap.add_argument("--out")
    ap.add_argument("--check")
    ap.add_argument("--sha1")
    ap.add_argument("--stamp")
    ap.add_argument("--relayout", action="store_true",
                    help="non-matching: take every section's address and size from the link")
    a = ap.parse_args()
    if a.check:
        return check(a)
    return build(a)


if __name__ == "__main__":
    sys.exit(main())
