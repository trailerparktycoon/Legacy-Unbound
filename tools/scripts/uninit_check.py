#!/usr/bin/env python3
"""Uninitialised locals that reach the game (issue #14's search).

The original reads a few locals it never set (PlayerGetTarget's epos,
CritterGetSingleTargetPlayer's target): on the Xbox one compiler made them
the same every time, but MSVC, gcc and clang leave different stack contents
there, so a Windows console and a Linux, Mac or Switch one played the same
pads differently. This catches the class with one compiler: the same game
built twice with gcc's or clang's -ftrivial-auto-var-init, =zero and
=pattern, plays the same routes, and any difference between the two, in
the state hash (every frame) or the whole-state digest (every 150 frames,
tools/scripts/xplat_diff.py), is a local read before it was set.

The routes: gamecheck's fight, four players in A1, the screen tour's level
route (a level-up, the exit), and two players fighting by each of G1's
locked doors, where both reads above happened (GDL_SCREENLOG_WARP puts them
there).

    python tools/scripts/uninit_check.py --zero <gdl> --pattern <gdl> --disc <dir> --work <dir> [--only door1 ...]

Exit 0 when every route plays the same on both. ci.py's uninit step
builds the two (docs/statehash.md, "Uninitialised locals").
"""
import argparse
import os
import random
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gamecheck  # noqa: E402

DOORS = {"door1": "-44.5,66,-396.6", "door2": "26.5,45,-350.2"}  # G1's locked doors (item type 7)


def door_pad(path):
    """two_players_pad.txt into G1, then both players near still with
    attacks: by a door they touch it while their swings take a target."""
    r = random.Random(1)
    with open(os.path.join(HERE, "two_players_pad.txt"), encoding="utf-8") as f:
        lines = [l for l in f.read().splitlines() if l.strip() and not l.startswith("#")]
    for t in range(2320, 6000, 12):
        for p in (0, 1):
            x, y = r.randint(-9000, 9000), r.randint(-9000, 9000)
            lines.append("%d %d LX=%d LY=%d%s" % (t, p, x, y, " A" if r.random() < 0.6 else ""))
            lines.append("%d %d LX=%d LY=%d" % (t + 5, p, x, y))
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


def routes(work):
    pad = os.path.join(work, "door_pad.txt")
    door_pad(pad)
    out = [("fight", "gamecheck_fight_pad.txt", 1500, {}),
           ("a1", "four_players_a1_pad.txt", 3000, {"GDL_NO_DAMAGE": "1"}),
           ("level", "screentour_level_pad.txt", 2000, {"GDL_SCREENLOG_EXP": "1100:3000",
                                                       "GDL_SCREENLOG_EXIT": "1130"})]
    for name, at in sorted(DOORS.items()):
        out.append((name, pad, 6000, {"GDL_START_WAVE": "0x700", "GDL_SCREENLOG_WARP": "2300:" + at}))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--zero", required=True, help="the game built with -ftrivial-auto-var-init=zero")
    ap.add_argument("--pattern", required=True, help="the same with =pattern")
    ap.add_argument("--disc", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--only", nargs="*", default=[])
    a = ap.parse_args()
    shutil.rmtree(a.work, ignore_errors=True)
    os.makedirs(a.work)
    bad = []
    for name, pad, frames, extra in routes(a.work):
        if a.only and name not in a.only:
            continue
        runs = {}
        for side, exe in (("zero", a.zero), ("pattern", a.pattern)):
            d = os.path.join(a.work, name, side)
            os.makedirs(os.path.join(d, "user"))
            dig = os.path.join(d, "dig")
            os.makedirs(dig)
            e = dict(extra, GDL_STATEHASH=os.path.join(d, "statehash.txt"), GDL_STATEHASH_EVERY="1",
                     GDL_CANON_DIGEST="every:150:" + dig, GDL_SCREENLOG=os.path.join(d, "screen.txt"))
            rc = gamecheck.run_here(exe, a.disc, d, pad, frames + 1, e)
            runs[side] = (d, dig, rc)
        if any(rc is None for _, _, rc in runs.values()):
            bad.append("%s: a run hung" % name)
            continue
        (zd, zdig, _), (pd, pdig, _) = runs["zero"], runs["pattern"]
        h = subprocess.run([sys.executable, os.path.join(HERE, "statehash_diff.py"), os.path.join(zd, "statehash.txt"),
                            os.path.join(pd, "statehash.txt")], capture_output=True, text=True)
        g = subprocess.run([sys.executable, os.path.join(HERE, "xplat_diff.py"), zdig, pdig],
                           capture_output=True, text=True)
        hl = [l for l in h.stdout.splitlines() if l.startswith(("MATCH", "DIFFER"))]
        gl = g.stdout.splitlines()
        print("%s: state hash %s; digest %s" % (name, hl[0] if hl else "?", gl[0] if gl else "?"))
        if h.returncode or not hl or not hl[0].startswith("MATCH"):
            bad.append("%s: state hash %s" % (name, hl[0] if hl else "not compared"))
        if g.returncode:
            bad.append("%s: %s" % (name, "; ".join(l.strip() for l in gl[:4])))
    for b in bad:
        print("FAIL " + b)
    if bad:
        print("uninit_check: a local read before it was set reaches the game: compare the two runs' folders in %s"
              % a.work)
        return 1
    print("uninit_check: every route the same with zeroed and patterned locals")
    return 0


if __name__ == "__main__":
    sys.exit(main())
