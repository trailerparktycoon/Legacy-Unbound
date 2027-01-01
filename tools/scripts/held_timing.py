#!/usr/bin/env python3
"""GDL_INTERPOLATE's two pictures a frame evenly spaced with vsync off
(LU #6: on a Galaxy S23 at 120 Hz, where vsync went off, the held frame
went out 29 ms after the frame end's picture and 5 ms before the next, one
picture on the screen a refresh and the other three: a flicker).

    python3 tools/scripts/held_timing.py --exe <gdl> --disc <disc> [--work DIR]
    python3 tools/scripts/held_timing.py --check <present-times.txt>
    python3 tools/scripts/held_timing.py --self-test

gamecheck.py's fighting route into A1 on the live clock (GDL_HEADLESS=1
with GDL_FIXED_CLOCK=0: a hidden window and vsync off, the PC's default)
with GDL_INTERPOLATE=1 and GDL_PRESENT_TIMES=1, which logs each picture's
swap (platform.c). In A1 the time from the frame end's picture (e) to the
held frame (m) and from there to the next frame end's must each be about
half the game's 34 ms frame: their medians between LOW and HIGH. Prints
the figures, then PASS or FAIL; exits 0 or 1. --check reads a
present-times.txt from elsewhere (a phone's, firebase_lab.py); --self-test
checks the reading on made-up times (ci.py's unit step).
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
import gamecheck  # noqa: E402

PAD = "gamecheck_fight_pad.txt"
# A1 starts at 800 (gamecheck_fight_pad.txt); from 850 the player moves
# among the grunts. About 37 s on the live clock.
FROM, FRAMES = 850, 1100
# Half the game's frame is 17 ms; either gap's median outside this fails.
# Before the fix: 5 and 29 ms (the S23), 2 and 32 (a Mac, vsync off).
LOW, HIGH = 11000, 23000
# Windows: the game at normal priority even under a CI runner's below normal
# run (ci_runner.py's RUN). It sleeps between frames and is timed: below
# normal on a busy PC it woke late (90% of the gaps up to 50 ms, not 18).
NORMAL_PRIORITY_CLASS = 0x00000020 if os.name == "nt" else 0


def gaps(path, start=FROM):
    """{'e>m': [us...], 'm>e': [us...]}: the swap-to-swap times in present-
    times.txt from frame start on, between pictures of neighbouring frames."""
    rows = []
    with open(path) as f:
        for line in f:
            if line.startswith("#") or not line.strip():
                continue
            p = line.split()
            rows.append((int(p[0]), p[1], float(p[2])))
    out = {"e>m": [], "m>e": []}
    for (f0, k0, t0), (f1, k1, t1) in zip(rows, rows[1:]):
        if f0 >= start and k0 != k1 and 0 <= f1 - f0 <= 1:
            out[k0 + ">" + k1].append(t1 - t0)
    return out


def median(v):
    v = sorted(v)
    return v[len(v) // 2] if v else None


def check(path, start=FROM):
    """The figures printed; a failure's reason, or None."""
    g = gaps(path, start)
    why = None
    for k in ("e>m", "m>e"):
        v = sorted(g[k])
        if len(v) < 20:
            print("held timing %s: %d pairs" % (k, len(v)))
            why = why or "only %d %s pairs from frame %d (%s)" % (len(v), k, start, path)
            continue
        m = median(v)
        print("held timing %s: median %.1f ms, 10%% %.1f, 90%% %.1f (%d pairs; %.0f-%.0f ms wanted)"
              % (k, m / 1000, v[len(v) // 10] / 1000, v[len(v) * 9 // 10] / 1000, len(v), LOW / 1000, HIGH / 1000))
        if not LOW <= m <= HIGH:
            why = why or "the %s gap's median is %.1f ms, not about 17 (%s)" % (k, m / 1000, path)
    return why


def run(exe, disc, work):
    """The run into work; None, or why it failed."""
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "user"))
    extra = {"GDL_FIXED_CLOCK": "0", "GDL_WAITS_FREE": "0", "GDL_INTERPOLATE": "1", "GDL_PRESENT_TIMES": "1",
             "GDL_NO_DAMAGE": "1", "GDL_FRAME_STATS": "2"}
    if sys.platform == "darwin":
        extra["SDL_VIDEODRIVER"] = "cocoa"  # GL needs a window: GDL_HEADLESS's hidden one
    rc = gamecheck.run_here(exe, disc, work, PAD, FRAMES, extra, flags=NORMAL_PRIORITY_CLASS)
    if rc is None:
        return "the run hung"
    if rc != 0:
        return "exit %d, not the frame limit (%s)" % (rc, os.path.join(work, "gdl.log"))
    if not os.path.exists(os.path.join(work, "present-times.txt")):
        return "no present-times.txt (%s)" % os.path.join(work, "gdl.log")
    return None


def self_test():
    """Even spacing passes; the S23's 5/29 split and too few pairs fail."""
    bad = []
    tmp = tempfile.mkdtemp(prefix="held-timing-test-")
    try:
        for name, em, me, n, want in (("even", 17000, 17000, 200, None), ("split", 29100, 4900, 200, "fail"),
                                      ("render thread", 15000, 19000, 200, None), ("few", 17000, 17000, 5, "fail")):
            path = os.path.join(tmp, name + ".txt")
            with open(path, "w") as f:
                f.write("# frame picture swap latch present (us)\n")
                t = 0
                for fr in range(FROM - 2, FROM + n):
                    f.write("%d e %d -1 -1\n" % (fr, t))
                    t += em
                    f.write("%d m %d -1 -1\n" % (fr + 1, t))
                    t += me
            got = check(path)
            if bool(got) != bool(want):
                bad.append("%s: %s" % (name, got or "passed"))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for b in bad:
        print("FAIL " + b)
    print("held_timing self-test: %s" % ("FAIL" if bad else "PASS"))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe")
    ap.add_argument("--disc")
    ap.add_argument("--work", default=os.path.join(ROOT, "build", "held-timing"))
    ap.add_argument("--check", help="a present-times.txt to read instead of a run")
    ap.add_argument("--from-frame", type=int, default=FROM, help="the first frame counted (--check)")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if a.check:
        why = check(a.check, a.from_frame)
    elif a.exe and a.disc:
        work = os.path.abspath(a.work)
        why = run(os.path.abspath(a.exe), a.disc, work) or check(os.path.join(work, "present-times.txt"))
    else:
        ap.error("--exe and --disc, --check or --self-test")
    print("FAIL " + why if why else "PASS")
    return 1 if why else 0


if __name__ == "__main__":
    sys.exit(main())
