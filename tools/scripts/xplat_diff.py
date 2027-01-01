#!/usr/bin/env python3
"""Whole-state differential between two runs of the same pads (LU #14).

Two builds (pc64 and Linux, say) that play the same pads must make the
same canonical image every frame (docs/livecopy.md). Each run writes a
digest every N frames (GDL_CANON_DIGEST=every:N[@F]:<dir>, src/game/canon.c);
this names the first frame whose digests differ and what differs there,
globals by name and pages by number, long before a state hash notices:

    python tools/scripts/xplat_diff.py <dir a> <dir b> [--names gdl.canon.names]

Then bisect: run both again with every:1@<the last same frame> to find the
exact frame. Exit status 0 when every frame both have matches.
"""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import canon_digest_diff  # noqa: E402


def frames(d):
    out = {}
    for n in os.listdir(d):
        m = re.match(r"d-(\d+)\.dig$", n)
        if m:
            out[int(m.group(1))] = os.path.join(d, n)
    return out


def same(a, b):
    """Every global both builds have, and every page, the same (a global
    only one build keeps, a static, doesn't count: canon_digest_diff)."""
    ga, pa = canon_digest_diff.read(a)[:2]
    gb, pb = canon_digest_diff.read(b)[:2]
    return all(ga[k] == gb[k] for k in set(ga) & set(gb)) and pa == pb


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--names", help="gdl.canon.names, to name the globals")
    args = ap.parse_args()
    fa, fb = frames(args.a), frames(args.b)
    common = sorted(set(fa) & set(fb))
    if not common:
        print("xplat_diff: no frame both runs have a digest of")
        return 2
    last = None
    for f in common:
        if same(fa[f], fb[f]):
            last = f
            continue
        print("xplat_diff: first frame that differs: %d (the last the same: %s; %d frames compared)" % (
            f, last if last is not None else "none", len(common)))
        cmd = [sys.executable, os.path.join(HERE, "canon_digest_diff.py"), fa[f], fb[f]]
        if args.names:
            cmd += ["--names", args.names]
        sys.stdout.write(subprocess.run(cmd, capture_output=True, text=True).stdout)
        print("bisect: GDL_CANON_DIGEST=every:1@%d:<dir> on both" % ((last or 0) + 1))
        return 1
    print("xplat_diff: SAME at all %d frames (%d to %d)" % (len(common), common[0], common[-1]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
