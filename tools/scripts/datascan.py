#!/usr/bin/env python3
"""Does a built gdl.exe or gdl.nro carry the game's data tables?

    python tools/scripts/datascan.py --gen build/pc64r/gen --xbe default.xbe \\
        [--want none|all] BINARY...

Samples 16-byte runs of the player's XBE from inside the decomp's
transcribed tables (src/data's .data and src/rdata's .rdata): runs made only
of values the data units' fill functions name (the put() rows gen_game.py
writes into <gen>/src/data and <gen>/src/rdata, in either build mode), so a
run is game values and nothing else, never pointers or padding. Runs that
are all zero or repeat one short pattern are skipped. Each run is searched
for in every binary, byte for byte.

A GDL_DATA_AT_RUNTIME build (docs/data-at-runtime.md) must have no hits:
--want none fails on any. A normal build compiles the values in, so it
should hit most runs (--want all fails unless every binary hits at least
half): the check that the scan finds what it looks for.
"""

import argparse
import os
import random
import re
import sys

ROW = re.compile(r"put\(0x([0-9A-F]{8}), GDL_K_(\w+), 0x([0-9A-F]+), \(void \*\)&(\w+)")


def load_xbe(path):
    """[(va, bytes, name)] of the XBE's sections' raw bytes."""
    import struct
    with open(path, "rb") as f:
        b = f.read()
    if b[:4] != b"XBEH":
        sys.exit(f"datascan: {path} isn't an XBE")
    base, = struct.unpack_from("<I", b, 0x104)
    nsec, secs = struct.unpack_from("<II", b, 0x11C)
    out = []
    for k in range(nsec):
        o = secs - base + 56 * k
        _, va, vsize, raw, rsize, name_va = struct.unpack_from("<IIIIII", b, o)
        n = name_va - base
        name = b[n:b.index(b"\0", n)].decode("latin-1")
        out.append((va, b[raw:raw + rsize], name))
    return out


def read_at(secs, va, n):
    for sva, data, _ in secs:
        if sva <= va and va + n <= sva + len(data):
            return data[va - sva:va - sva + n]
    return None


def value_bytes(gen):
    """{(unit, variable): set of Xbox addresses holding a value byte} from the
    put() rows. A run stays inside one variable: compilers order a unit's
    variables their own way (GCC differs from cl), so bytes across two of
    them needn't be neighbours in a binary that has both."""
    out = {}
    for sub in ("data", "rdata"):
        base = os.path.join(gen, "src", sub)
        for dp, _, files in os.walk(base):
            for f in files:
                if not f.endswith(".c"):
                    continue
                path = os.path.join(dp, f)
                unit = os.path.relpath(path, gen).replace(os.sep, "/")
                with open(path, encoding="latin-1") as fh:
                    for m in ROW.finditer(fh.read()):
                        va, n = int(m.group(1), 16), int(m.group(3), 16)
                        out.setdefault((unit, m.group(4)), set()).update(range(va, va + n))
    return out


def trivial(run):
    if not any(run):
        return True
    if len(set(run)) < 5:
        return True
    for period in (1, 2, 4, 8):
        if run == (run[:period] * (16 // period)):
            return True
    return False


def windows(cov, secs):
    """16-byte runs, 4-byte aligned, fully covered by value bytes."""
    out = []
    for va in sorted(v for v in cov if v % 4 == 0):
        if all(va + k in cov for k in range(16)):
            run = read_at(secs, va, 16)
            if run is not None and not trivial(run):
                out.append((va, run))
    return out


def sample(units, secs, n_data, n_rdata, seed):
    rng = random.Random(seed)
    picks = []
    for sub, n in (("src/data/", n_data), ("src/rdata/", n_rdata)):
        cands = {}
        for (u, _), c in sorted(units.items()):
            if u.startswith(sub):
                cands.setdefault(u, []).extend(windows(c, secs))
        cands = {u: w for u, w in cands.items() if w}
        order = sorted(cands)
        rng.shuffle(order)
        k = 0
        while len([p for p in picks if p[0].startswith(sub)]) < n and order:
            u = order[k % len(order)]
            left = [w for w in cands[u] if all(abs(w[0] - p[1]) >= 16 for p in picks)]
            if left:
                va, run = rng.choice(left)
                picks.append((u, va, run))
            else:
                order.remove(u)
                continue
            k += 1
    return picks


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--gen", required=True, help="a build's gen folder (gen_game.py --out)")
    ap.add_argument("--xbe", required=True)
    ap.add_argument("--runs", type=int, default=20, help="runs to sample (default 20)")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--want", choices=("none", "all"), help="fail unless no binary hits (none), "
                    "or every binary hits at least half the runs (all)")
    ap.add_argument("binaries", nargs="+")
    a = ap.parse_args()
    secs = load_xbe(a.xbe)
    units = value_bytes(a.gen)
    if not units:
        sys.exit(f"datascan: no put() rows under {a.gen}/src/data or src/rdata")
    n_rdata = a.runs * 2 // 5
    picks = sample(units, secs, a.runs - n_rdata, n_rdata, a.seed)
    if len(picks) < a.runs:
        print(f"datascan: only {len(picks)} runs to sample")
    blobs = []
    for b in a.binaries:
        with open(b, "rb") as f:
            blobs.append((b, f.read()))
    hits = {b: 0 for b, _ in blobs}
    # Addresses only: the runs are the game's bytes, which stay out of logs.
    print(f"{'unit':44} {'VA':10}" + "".join(f"  {os.path.basename(b):>9}" for b, _ in blobs))
    for u, va, run in picks:
        line = f"{u[4:]:44} {va:#010x}"
        for b, blob in blobs:
            n = blob.count(run)
            hits[b] += n > 0
            line += f"  {n:9}"
        print(line)
    ok = True
    for b, _ in blobs:
        print(f"datascan: {b}: {hits[b]} of {len(picks)} runs found")
        if a.want == "none" and hits[b]:
            ok = False
        if a.want == "all" and hits[b] * 2 < len(picks):
            ok = False
    if a.want:
        print("datascan: " + ("PASS" if ok else "FAIL") + f" (want {a.want})")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
