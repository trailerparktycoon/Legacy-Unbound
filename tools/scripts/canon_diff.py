#!/usr/bin/env python3
"""Compare two canonical game images (src/game/canon.c, docs/livecopy.md).

Images of the same game state from two builds should be the same bytes.
This reads both by their names, so it still says where they differ when
the builds' symbol tables don't list the same globals:

  canon_diff.py a.bin b.bin [--max 20] [--names gdl.canon.names ...]

A shipped table keys each name by its hash (canon_syms.py), so images name
globals by hash too; --names gives build-folder tables with the names, to
print those instead.

It prints the globals only one image has, then each global, pool range and
host block that differs, with the first differing offsets. A tagged word
is compared by what it refers to (the name and offset), not by its index
in the image's list of names. Exit 0 when the common part is the same.
"""
import argparse
import struct
import sys

NAMES = {}


def nm(key):
    return NAMES.get(key, key)


def load_names(path):
    sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
    from canon_syms import fnv1a64
    for line in open(path, encoding="utf-8"):
        x = line.split()
        if len(x) == 4:
            NAMES["%016x" % fnv1a64(x[3])] = x[3]


HDR = struct.Struct("<8sIIQ6QII3Q")


def read(path):
    d = open(path, "rb").read()
    (magic, ver, nglob, frame, keys_off, body_off, pool_off, pool_len, pool_hi_len, host_off, nhost, nrefs, refs_off,
     bits_off, total) = HDR.unpack_from(d, 0)
    if magic != b"GDLCANON" or ver not in (1, 2):
        raise SystemExit("%s: not a canonical image" % path)
    img = {"d": d, "frame": frame, "body": body_off, "bits": bits_off}
    p = keys_off
    off = 0
    glob = {}
    for _ in range(nglob):
        sz, kl = struct.unpack_from("<IH", d, p)
        key = d[p + 6:p + 6 + kl].decode("latin-1")
        p += 6 + kl
        glob[key] = (off, sz)
        off += (sz + 7) & ~7
    img["glob"] = glob
    refs = []
    p = refs_off
    for _ in range(nrefs):
        c = chr(d[p])
        kl, = struct.unpack_from("<H", d, p + 1)
        refs.append(c + ":" + d[p + 3:p + 3 + kl].decode("latin-1"))
        p += 3 + kl
    img["refs"] = refs
    img["pool"] = (pool_off - body_off, pool_len, pool_hi_len)
    hosts = []
    off = host_off - body_off
    for _ in range(nhost):
        ln, = struct.unpack_from("<Q", d, body_off + off)
        hosts.append((off + 8, ln))
        off += 8 + ((ln + 7) & ~7)
    img["hosts"] = hosts
    return img


def word(img, off):
    """The word at body offset off as something comparable across images."""
    d, b = img["d"], img["body"]
    v, = struct.unpack_from("<Q", d, b + off)
    if tagged(img, off):
        tag = v >> 60
        if tag == 2:
            i = (v >> 32) & 0x0FFFFFFF
            return ("ref", img["refs"][i] if i < len(img["refs"]) else "?%d" % i, v & 0xFFFFFFFF)
        if tag == 1:
            return ("pool", v & 0x0FFFFFFFFFFFFFFF)
        if tag == 3:
            return ("xbox", v & 0x0FFFFFFFFFFFFFFF)
        if tag == 5:
            return ("host", (v >> 32) & 0x0FFFFFFF, v & 0xFFFFFFFF)
        return ("local",)
    return v


def tagged(img, off):
    """Whether a tagged word starts at body offset off (one bit each 4 bytes)."""
    u = off // 4
    return off % 4 == 0 and img["d"][img["bits"] + u // 8] >> (u % 8) & 1


def diff_range(a, ao, b, bo, n):
    """Offsets (relative) where two body ranges of n bytes differ, by word
    where either side has a tag there, else by byte."""
    da, db = a["d"], b["d"]
    out = []
    k = 0
    while k < n:
        if k + 8 <= n and (tagged(a, ao + k) or tagged(b, bo + k)):
            wa, wb = word(a, ao + k), word(b, bo + k)
            if wa != wb:
                out.append((k, wa, wb))
            k += 8
            continue
        if da[a["body"] + ao + k] != db[b["body"] + bo + k]:
            out.append((k, da[a["body"] + ao + k], db[b["body"] + bo + k]))
        k += 1
    return out


def fast_same(a, ao, b, bo, n):
    da, db = a["d"], b["d"]
    if da[a["body"] + ao:a["body"] + ao + n] != db[b["body"] + bo:b["body"] + bo + n]:
        # The indices in the lists of names may differ where the names don't.
        return not diff_range(a, ao, b, bo, n)
    # The same bytes: tagged refs must also name the same thing.
    for k in range(0, n - 7, 4):
        if tagged(a, ao + k) or tagged(b, bo + k):
            if word(a, ao + k) != word(b, bo + k):
                return False
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--max", type=int, default=20)
    ap.add_argument("--names", action="append", default=[])
    o = ap.parse_args()
    for n in o.names:
        load_names(n)
    a, b = read(o.a), read(o.b)
    bad = 0
    ka, kb = set(a["glob"]), set(b["glob"])
    only_a, only_b = sorted(ka - kb), sorted(kb - ka)
    print("frame %d vs %d; globals: %d common, %d only in a, %d only in b" % (a["frame"], b["frame"],
                                                                         len(ka & kb), len(only_a), len(only_b)))
    if only_a:
        print("  only in a: " + " ".join(map(nm, only_a)))
    if only_b:
        print("  only in b: " + " ".join(map(nm, only_b)))
    shown = 0
    nglob = 0
    for key in sorted(ka & kb):
        (ao, asz), (bo, bsz) = a["glob"][key], b["glob"][key]
        if asz != bsz:
            print("  %s: size %d vs %d" % (nm(key), asz, bsz))
            nglob += 1
            continue
        if fast_same(a, ao, b, bo, asz):
            continue
        nglob += 1
        if shown < o.max:
            d = diff_range(a, ao, b, bo, asz)
            print("  %s (%d bytes): %d differ; first %s" % (nm(key), asz, len(d),
                  ", ".join("+0x%X %r/%r" % t for t in d[:4])))
            shown += 1
    print("globals that differ: %d" % nglob)
    bad += nglob
    (pa, la, ha), (pb, lb, hb) = a["pool"], b["pool"]
    if (la, ha) != (lb, hb):
        print("pool: %d+%d bytes vs %d+%d" % (la, ha, lb, hb))
        bad += 1
    n = min(la, lb)
    chunk = 1 << 16
    pd = 0
    for s in range(0, n, chunk):
        m = min(chunk, n - s)
        if fast_same(a, pa + s, b, pb + s, m):
            continue
        d = diff_range(a, pa + s, b, pb + s, m)
        pd += len(d)
        if shown < o.max and d:
            print("  pool +0x%X: %d differ; first %s" % (s, len(d), ", ".join("+0x%X %r/%r" % (s + t[0], t[1], t[2])
                                                                            for t in d[:4])))
            shown += 1
    print("pool: %d differences" % pd)
    bad += pd
    if len(a["hosts"]) != len(b["hosts"]):
        print("host blocks: %d vs %d" % (len(a["hosts"]), len(b["hosts"])))
        bad += 1
    for i, ((ao, al), (bo, bl)) in enumerate(zip(a["hosts"], b["hosts"])):
        if al != bl:
            print("  host %d: %d bytes vs %d" % (i, al, bl))
            bad += 1
            continue
        if not fast_same(a, ao, b, bo, al):
            d = diff_range(a, ao, b, bo, al)
            bad += 1
            print("  host %d (%d bytes): %d differ; first %s" % (i, al, len(d),
                  ", ".join("+0x%X %r/%r" % t for t in d[:4])))
    print("SAME" if not bad else "DIFFER")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
