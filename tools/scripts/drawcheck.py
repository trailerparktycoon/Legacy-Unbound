#!/usr/bin/env python3
"""The game never depends on the picture (#14, docs/statehash.md "The
same game at every aspect"): the same pads, drawn at 4:3
and at 21:9 with interpolation and MSAA 4x, must play the same game frame
for frame, and give every node the game reads the same alpha.

Each run is gamecheck.py's fighting route on the fixed clock, drawn into
the hidden window of a headless run (GDL_HEADLESS=1 hides the window but
draws every frame; the picture settings are given outright, since headless
would otherwise default them to 4:3 and no MSAA), with a state hash every frame (GDL_STATEHASH_EVERY=1) and the scene tree's fade state
(GDL_ALPHA_DUMP, src/game/alpha_dump.c). Into A1 and into D1, whose
scenery has a hundred distance-faded nodes.

    python3 tools/scripts/drawcheck.py --exe <gdl> --disc <disc> [--work DIR] [--frames N]

Prints PASS, or FAIL lines naming the level, the aspect, the first frame
that differs and in what (the state, the faded nodes, enemies' or items'
alpha). Nothing is committed (the runs are output of the player's disc).
"""
import argparse
import os
import shutil
import sys

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
import gamecheck  # noqa: E402

PAD = "gamecheck_fight_pad.txt"
LEVELS = (("A1", "0x100"), ("D1", "0x400"))
PICTURES = (
    ("4x3", dict(GDL_ASPECT="4:3", GDL_WIDTH="640", GDL_HEIGHT="480", GDL_INTERPOLATE="0", GDL_MSAA="0")),
    ("21x9", dict(GDL_ASPECT="21:9", GDL_WIDTH="1120", GDL_HEIGHT="480", GDL_INTERPOLATE="1", GDL_MSAA="4")),
)


def lines(path, field):
    """{frame: the line's other fields} (field 1: the state hash file's
    'all=', or every field of the alpha dump's)."""
    out = {}
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                p = line.split()
                if len(p) > 1 and p[0].isdigit():
                    out[int(p[0])] = p[1] if field else p[1:]
    except OSError:
        pass
    return out


def run(exe, disc, work, wave, frames, extra):
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "user"))
    env = dict(extra, GDL_START_WAVE=wave, GDL_FULLSCREEN="0",
               GDL_STATEHASH=os.path.join(work, "statehash.txt"), GDL_STATEHASH_EVERY="1",
               GDL_ALPHA_DUMP=os.path.join(work, "alpha.txt"))
    if sys.platform == "darwin":
        # gamecheck runs the Mac's game on SDL's offscreen driver, which
        # has no GL, so nothing would be drawn: here it makes its hidden
        # window with a GL context, as a headless run does without the
        # override (docs/macos.md).
        env["SDL_VIDEODRIVER"] = "cocoa"
    rc = gamecheck.run_here(exe, disc, work, PAD, frames, env)
    if rc is None:
        return "the run hung"
    state = lines(os.path.join(work, "statehash.txt"), 1)
    if len(state) < frames - 60:
        return "only %d frames hashed of %d (exit %s; %s)" % (len(state), frames, rc, os.path.join(work, "gdl.log"))
    try:
        with open(os.path.join(work, "gdl.log"), encoding="utf-8", errors="replace") as f:
            log = f.read()
    except OSError:
        log = ""
    if "gdl: GL " not in log:
        return "nothing was drawn: no GL context (no 'gdl: GL' line in %s)" % os.path.join(work, "gdl.log")
    if extra["GDL_ASPECT"] != "4:3" and "drawn 1120 wide" not in log:
        return "the picture wasn't drawn wide (no 'drawn 1120 wide' in %s)" % os.path.join(work, "gdl.log")
    return None


def compare(a, b):
    """The first frame and part where two runs differ, or None."""
    sa, sb = lines(os.path.join(a, "statehash.txt"), 1), lines(os.path.join(b, "statehash.txt"), 1)
    aa, ab = lines(os.path.join(a, "alpha.txt"), 0), lines(os.path.join(b, "alpha.txt"), 0)
    for f in sorted(set(sa) & set(sb)):
        why = []
        if sa[f] != sb[f]:
            why.append("the state")
        if f in aa and f in ab:
            for i, name in ((0, "the faded nodes' alpha"), (2, "enemies' alpha"), (3, "items' alpha")):
                if aa[f][i] != ab[f][i]:
                    why.append(name)
        if why:
            return "frame %d: %s" % (f, ", ".join(why))
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--disc", required=True)
    ap.add_argument("--work", default=os.path.join(ROOT, "build", "drawcheck"))
    ap.add_argument("--frames", type=int, default=1500)
    a = ap.parse_args()
    exe, work = os.path.abspath(a.exe), os.path.abspath(a.work)
    fails = []
    for level, wave in LEVELS:
        dirs = []
        for name, extra in PICTURES:
            d = os.path.join(work, level + "-" + name)
            why = run(exe, a.disc, d, wave, a.frames, extra)
            if why:
                fails.append("%s at %s: %s" % (level, name, why))
            dirs.append((name, d))
        if len(dirs) == 2 and not any(f.startswith(level + " ") for f in fails):
            why = compare(dirs[0][1], dirs[1][1])
            if why:
                fails.append("%s: %s and %s differ at %s (%s, %s)" % (level, dirs[0][0], dirs[1][0], why,
                                                                    dirs[0][1], dirs[1][1]))
            else:
                n = max((int(v[1][2:]) for v in lines(os.path.join(dirs[0][1], "alpha.txt"), 0).values()), default=0)
                print("%s: 4:3 and 21:9 the same, %d frames (up to %d faded nodes)" % (
                    level, len(lines(os.path.join(dirs[0][1], "statehash.txt"), 1)), n))
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
