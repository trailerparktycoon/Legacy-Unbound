#!/usr/bin/env python3
"""Compare two live-copy digests of the same pads and frame
(GDL_CANON_DIGEST=F:<file>, src/game/canon.c; docs/livecopy.md).

A digest is what a joiner sends before a copy: each global's name hash,
size and hash, the hash of each page of the rest of the image (the pool
and the host blocks), and each big global's 4 KB chunk hashes. Two builds
in the same state give the same hashes for every global both have and
every page, so this says what differs without moving whole images (a
console's FTP can't fetch 30 MB):

  canon_digest_diff.py a.dig b.dig [--names gdl.canon.names ...] [--max 30]

Globals only one side has are counted (statics one build kept), and
listed with --names. Exit 0 when every common global and every page is
the same.
"""
import argparse
import os
import struct
import sys

MAGIC = 0x31474944  # "DIG1"
CHUNK = 4096


def read(path):
    d = open(path, "rb").read()
    magic, ng = struct.unpack_from("<II", d, 0)
    if magic != MAGIC:
        raise SystemExit("%s: not a digest (magic %08x)" % (path, magic))
    o = 8
    glob = []
    for _ in range(ng):
        name, size, h = struct.unpack_from("<QIQ", d, o)
        glob.append((name, size, h))
        o += 20
    np, = struct.unpack_from("<I", d, o)
    o += 4
    pages = list(struct.unpack_from("<%dQ" % np, d, o))
    o += 8 * np
    chunks = {}
    for name, size, _h in glob:
        n = (size + CHUNK - 1) // CHUNK if size > CHUNK else 0
        chunks[name] = list(struct.unpack_from("<%dQ" % n, d, o))
        o += 8 * n
    if o != len(d):
        raise SystemExit("%s: %d bytes left over (not a digest of this version)" % (path, len(d) - o))
    return {n: (s, h) for n, s, h in glob}, pages, chunks


def fnv(name):
    h = 0xcbf29ce484222325
    for b in name.encode("utf-8"):
        h = ((h ^ b) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return h


M64 = 0xFFFFFFFFFFFFFFFF


def gdl_canon_hash(b):
    """canon.c's gdl_canon_hash (the digest names a global by the hash of
    its key)."""
    h = 0x9E3779B97F4A7C15 ^ len(b)
    i = 0
    while i + 8 <= len(b):
        v = int.from_bytes(b[i:i + 8], "little")
        h ^= (v * 0xBF58476D1CE4E5B9) & M64
        h = ((((h << 31) | (h >> 33)) & M64) * 0x94D049BB133111EB) & M64
        i += 8
    for c in b[i:]:
        h = ((h ^ c) * 0x100000001B3) & M64
    h ^= h >> 31
    h = (h * 0xBF58476D1CE4E5B9) & M64
    h ^= h >> 29
    return h


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--names", action="append", default=[],
                    help="a gdl.canon.names, to print names (the digest holds hashes of the keys)")
    ap.add_argument("--max", type=int, default=30)
    o = ap.parse_args()
    (ga, pa, ca), (gb, pb, cb) = read(o.a), read(o.b)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    names = {}
    if o.names:
        for path in o.names:
            for line in open(path, encoding="utf-8"):
                x = line.split()
                if len(x) == 4 and x[0] in "DB":
                    names[gdl_canon_hash(("%016x" % fnv(x[3])).encode())] = x[3]
    nm = lambda h: names.get(h, "%016x" % h)
    common = sorted(set(ga) & set(gb))
    print("globals: %d common, %d only in a, %d only in b" % (len(common), len(set(ga) - set(gb)),
                                                                len(set(gb) - set(ga))))
    if names:
        for side, only in (("a", set(ga) - set(gb)), ("b", set(gb) - set(ga))):
            if only:
                print("  only in %s: %s" % (side, " ".join(sorted(nm(h) for h in only))))
    bad = 0
    for h in common:
        (sa, ha), (sb, hb) = ga[h], gb[h]
        if sa != sb:
            msg = "size %d vs %d" % (sa, sb)
        elif ha != hb:
            cd = [i for i, (x, y) in enumerate(zip(ca[h], cb[h])) if x != y]
            msg = "differs" + (" in chunks %s" % cd[:8] if cd else "")
        else:
            continue
        bad += 1
        if bad <= o.max:
            print("  %s (%d bytes): %s" % (nm(h), sa, msg))
    print("globals that differ: %d" % bad)
    if len(pa) != len(pb):
        print("pages: %d vs %d" % (len(pa), len(pb)))
    dp = [i for i, (x, y) in enumerate(zip(pa, pb)) if x != y]
    print("pages that differ: %d of %d%s" % (len(dp), min(len(pa), len(pb)),
                                             (": " + " ".join(map(str, dp[:o.max]))) if dp else ""))
    ok = not bad and not dp and len(pa) == len(pb)
    print("SAME" if ok else "DIFFERENT")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
