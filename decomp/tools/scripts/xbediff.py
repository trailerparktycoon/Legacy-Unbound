"""Show where two Xbox images differ, by section and virtual address.

For when the rebuilt XBE's SHA-1 fails. Compares the header fields and the
section table, then each section's bytes, and prints the first differing
runs with their VAs (and the nearest symbol, given a symbols.txt). The
second image may be the linked PE, to look before mkxbe.

    python tools/scripts/xbediff.py ORIG.xbe BUILT.xbe|BUILT.exe
        [--symbols config/xbox/symbols.txt] [--max 10] [--context 16]
"""

import argparse
import bisect
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import coff  # noqa: E402
import splits as sp  # noqa: E402
from xbe import Xbe  # noqa: E402


class Img:
    """name -> (vaddr, vsize, raw bytes) for either an XBE or a PE."""

    def __init__(self, path):
        with open(path, "rb") as f:
            blob = f.read()
        self.xbe = None
        if blob[:4] == b"XBEH":
            self.xbe = Xbe(blob)
            self.secs = {s.name: (s.vaddr, s.vsize, s.data) for s in self.xbe.sections}
            self.order = [s.name for s in self.xbe.sections]
        else:
            pe = coff.PeImage(blob)
            self.secs, self.order = {}, []
            for s in pe.sections:
                if s.name not in self.secs:  # first of a name; later ones are linker extras
                    self.secs[s.name] = (s.vaddr, s.vsize, s.data)
                    self.order.append(s.name)


def runs(a, b, limit):
    """Yield (offset, length) of differing runs between two byte strings."""
    n = min(len(a), len(b))
    i = 0
    found = 0
    while i < n and found < limit:
        if a[i] != b[i]:
            j = i
            while j < n and a[j] != b[j]:
                j += 1
            yield i, j - i
            found += 1
            i = j
        else:
            i += 1


def hexline(data):
    return " ".join(f"{c:02x}" for c in data)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("orig")
    ap.add_argument("built")
    ap.add_argument("--symbols", help="symbols.txt for naming addresses")
    ap.add_argument("--max", type=int, default=10, help="differing runs to show per section")
    ap.add_argument("--context", type=int, default=16, help="bytes to show per run")
    a = ap.parse_args()

    o, b = Img(a.orig), Img(a.built)
    syms = sp.load_symbols(a.symbols)
    addrs = sorted(syms)

    def where(va, lo):
        i = bisect.bisect_right(addrs, va) - 1
        return f" {syms[addrs[i]]}+{va - addrs[i]:#x}" if i >= 0 and addrs[i] >= lo else ""

    diffs = 0
    if o.xbe and b.xbe:
        for k in o.xbe.h:
            if o.xbe.h[k] != b.xbe.h[k]:
                print(f"header {k}: {o.xbe.h[k]:#x} -> {b.xbe.h[k]:#x}")
                diffs += 1
        if len(o.xbe.blob) != len(b.xbe.blob):
            print(f"file size: {len(o.xbe.blob):#x} -> {len(b.xbe.blob):#x}")
            diffs += 1
        for s, t in zip(o.xbe.sections, b.xbe.sections):
            if s.digest != t.digest and s.computed_digest() == s.digest and \
                    t.computed_digest() != t.digest:
                print(f"{t.name}: stored digest is stale in the rebuilt image")
                diffs += 1

    for name in o.order:
        if name not in b.secs:
            if not (o.xbe and any(s.name == name and s.flags & 0x8 for s in o.xbe.sections)):
                print(f"{name}: missing from {a.built}")
                diffs += 1
            continue
        ova, ovs, od = o.secs[name]
        bva, bvs, bd = b.secs[name]
        if (ova, ovs) != (bva, bvs):
            print(f"{name}: at {ova:#x}+{ovs:#x}, built {bva:#x}+{bvs:#x}")
            diffs += 1
        bd = bd[:len(od)]
        if len(bd) < len(od):
            print(f"{name}: built has {len(bd):#x} raw bytes, original {len(od):#x}")
            diffs += 1
        total = sum(1 for x, y in zip(od, bd) if x != y)
        if not total:
            continue
        diffs += 1
        print(f"{name}: {total:#x} bytes differ")
        for off, ln in runs(od, bd, a.max):
            va = bva + off
            print(f"  {va:#010x}{where(va, bva)}  {ln:#x} bytes")
            print(f"    orig  {hexline(od[off:off + min(ln, a.context)])}")
            print(f"    built {hexline(bd[off:off + min(ln, a.context)])}")
    for name in b.order:
        if name not in o.secs and name != ".hdrpad":  # link.py's header padding
            print(f"{name}: only in {a.built}")
    if not diffs:
        print("no differences")
    return 1 if diffs else 0


if __name__ == "__main__":
    sys.exit(main())
