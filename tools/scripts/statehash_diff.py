#!/usr/bin/env python3
"""Compare two state-hash logs (GDL_STATEHASH, docs/statehash.md) and name
the first sampled frame where they differ, and which part went first
(the RNG seed, a player, the enemies or the items).

    python tools/scripts/statehash_diff.py pc64/statehash.txt switch/statehash.txt

With two dumps (GDL_STATEHASH_DUMP, <file>.dump) it also prints the first
fields that differ at that frame:

    python tools/scripts/statehash_diff.py a.txt b.txt --dump a.txt.dump b.txt.dump

Exit status 0 when every frame both logs have matches, 1 otherwise.
"""
import argparse
import re
import sys

LINE = re.compile(r"(\d+) all=(\w+) seed=(\w+) p=(\w+),(\w+),(\w+),(\w+) e(\d+)=(\w+) i(\d+)=(\w+)")
PARTS = ["all", "seed", "p0", "p1", "p2", "p3", "enemy count", "enemies", "item count", "items"]


def read(path):
    out = {}
    with open(path, errors="replace") as f:
        for line in f:
            m = LINE.match(line.strip())
            if m:
                out[int(m.group(1))] = m.groups()[1:]
    return out


def read_dump(path):
    frames, cur = {}, None
    with open(path, errors="replace") as f:
        for line in f:
            line = line.rstrip("\n")
            if line.startswith("frame "):
                cur = frames.setdefault(int(line.split()[1]), [])
            if cur is not None:
                cur.append(line)
    return frames


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--dump", nargs=2, metavar=("A_DUMP", "B_DUMP"))
    ap.add_argument("--fields", type=int, default=20, help="field lines to show")
    ap.add_argument("--upto", type=int, default=None,
                    help="compare frames up to this one only (with rollback a run's last frames were hashed "
                         "on predicted pads when it stopped)")
    a = ap.parse_args()

    ha, hb = read(a.a), read(a.b)
    common = sorted(f for f in set(ha) & set(hb) if a.upto is None or f <= a.upto)
    if not common:
        sys.exit("statehash_diff: no frames in common")
    print("%d frames in common, %d to %d" % (len(common), common[0], common[-1]))
    first = next((f for f in common if ha[f] != hb[f]), None)
    if first is None:
        print("MATCH")
        return 0
    diff = [PARTS[i] for i in range(len(PARTS)) if ha[first][i] != hb[first][i] and i]
    prev = [f for f in common if f < first]
    print("DIFFER at frame %d (last match %s): %s" % (first, prev[-1] if prev else "none", ", ".join(diff)))
    if a.dump:
        da, db = read_dump(a.dump[0]), read_dump(a.dump[1])
        frames = sorted(set(da) & set(db))
        f = next((f for f in frames if da[f] != db[f]), None)
        if f is None:
            print("dumps: no frame differs (dumped %d frames)" % len(frames))
        else:
            ka = {l.split(" ", 1)[0]: l for l in da[f]}
            kb = {l.split(" ", 1)[0]: l for l in db[f]}
            shown = 0
            print("dump frame %d:" % f)
            for k, la in ka.items():
                if kb.get(k) != la:
                    print("  %s\n  %s" % (la, kb.get(k, k + " (missing)")))
                    shown += 1
                    if shown >= a.fields:
                        break
    return 1


if __name__ == "__main__":
    sys.exit(main())
