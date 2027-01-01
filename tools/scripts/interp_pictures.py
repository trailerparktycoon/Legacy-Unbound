#!/usr/bin/env python3
"""The 60 fps pictures checked (GDL_INTERPOLATE, docs/pc-settings.md "Frame
pacing"; LU #6: a picture flickering every other one on Android only).
gamecheck.py's fighting route into A1 on the fixed clock with
GDL_INTERPOLATE=1, the window saved on frames where the camera and the
characters move (GDL_SHOT_WINDOW: window-<N>.ppm, the picture between
N-1 and N, and window-<N>-game.ppm, the game's own frame N).

    python3 tools/scripts/interp_pictures.py --exe <gdl> --disc <disc> [--work DIR]
    python3 tools/scripts/interp_pictures.py --android [--work DIR] [--against DIR]
    python3 tools/scripts/interp_pictures.py --self-test

The checks:

  - between: each in-between picture against the game's frames on either
    side (N-1 and N). Where it shows something neither of them has, over
    much more of the picture than the two frames differ from each other,
    it is not a picture between them (a texture drawn as another frame
    left it, a piece in the wrong place). Every run.
  - still: each in-between picture shows nothing new where frame N-1
    and N are the same (cells more than STILL_GROW cells from any the two
    frames differ in): a piece drawn stretched across to the model beside
    it (LU #6: a grunt's vertex blended with the same vertex of the grunt
    next to it, d3d_interp.c's blend_by_vertex). At most STILL_MAX of the
    picture. Every run.
  - gaps: on the camera's zoom at A1's start, each in-between picture has
    no black where frame N-1 and N both show something: pieces of the level
    drawn apart from the ones they join (LU #6, seen on an AYN Odin 2;
    d3d_interp.c, scene_check). At most GAP_MAX of the picture. Every run.
  - against: with --against, another platform's run of the same frames
    (the Mac's for the emulator): on the fixed clock their games are the
    same frame for frame (fighthash.py), so their pictures are too, up to
    GPU rounding. An in-between picture that differs from the other's much
    more than its game picture does fails.
  - menu: a second, short run on the title menu (interp_menu_pad.txt: the
    cursor down to Options and back up, then down the lines of Options and
    of its Controls), in <work>/menu. Menu text comes
    a letter a draw, and the in-between picture once paired a line's
    letters with the same letters of the line the cursor moved to and drew
    them half way between the two (src/game/draw_owner.c, "Text and
    pictures on the screen"). Each
    in-between picture of the move may show at most MENU_MAX of the
    picture unlike both frames: 0.04% now, 0.2 to 0.34% with the letters
    between the lines (GDL_INTERP_FLAT=0); on 316 and 370, two lines that
    start alike ("Compass" and "Controls"), 0.7 and 1.5% with
    GDL_INTERP_OWNER=0. Every run.

Pictures are compared in the game's 4:3 picture (the window's letterbox
left out), reduced to 320x240, a cell differing when a colour channel is
more than TOL apart. A failure names the frame and writes a diff picture
(diff-<N>-<check>.ppm: differing cells red over the picture) into --work.
Prints each frame's figures, then PASS or every failure; exits 0 or 1.
--self-test checks the comparisons on made-up pictures (ci.py's unit step).
Nothing is committed: the pictures are output of the player's disc.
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
# A1 starts at 800; from 830 the player turns, steps and swings among the
# grunts, which close in and hit back from about 930 (gamecheck_fight_pad.txt).
SHOTS = (840, 900, 960, 1020, 1100, 1200, 1300)
# zoom: the camera zooming in on the player at A1's start, 879 to 888, where
# the pieces at the picture's edges move out, each its own way.
ZOOM_SHOTS = tuple(range(879, 889))
FRAMES = max(SHOTS) + 10
W, H = 320, 240
TOL = 24
# between: a picture may show this fraction of cells that neither frame
# has, or EXTRA times the two frames' own difference if more. On the Mac
# good pictures show 0.1 to 0.33 times it; drawn two steps back
# (GDL_INTERP_T=-2), 1.2 to 1.6 times.
BETWEEN_MIN, BETWEEN_EXTRA = 0.02, 0.6
# against: the in-between pictures may differ this much beyond their game
# pictures' difference (AGAINST_EXTRA times it).
AGAINST_MIN, AGAINST_EXTRA = 0.02, 2.0
# against: the game pictures themselves may differ this much (GPU rounding:
# 0.4 to 0.5% between the Mac and the emulator); more is another place (the
# emulator's gate run once stayed in the Tower, 57%, and passed).
AGAINST_GAME_MAX = 0.05
MENU_PAD = "interp_menu_pad.txt"
MENU_SHOTS = (232, 247, 316, 370)
MENU_FRAMES = max(MENU_SHOTS) + 10
MENU_MAX = 0.0012
# still: cells unlike both frames where they agree, this far from any cell
# they differ in. Mac: 0 to 10 cells of 76,800 (0.013%); with
# GDL_INTERP_VGUARD=0, 14, 111 and 39 on the crowd's frames.
STILL_GROW = 3
STILL_MAX = 0.0003
# gaps: cells darker than GAP_DARK (r + g + b) where both frames are lighter
# than GAP_LIT. On the zoom's frames 0.03 to 0.32% on the Mac, 0.40% on an Odin 2; with
# GDL_INTERP_SCENE=0, up to 1.78% (LU #6).
GAP_DARK, GAP_LIT = 12, 45
GAP_MAX = 0.005
CROWD_SHOTS = (1418, 1460, 2201)
CROWD_FRAMES = max(CROWD_SHOTS) + 5
CROWD_ENV = {"GDL_BOT": "0", "GDL_BOT_FROM": "830", "GDL_NO_DAMAGE": "1"}
# gate: the Forsaken Province's gate in the Tower (interp_gate_pad.txt,
# GDL_GOTO), a new character walking through it and back, the camera
# swinging round, with 16x anisotropy as the AYN Thor of LU #6 had: 1558,
# 1559 and 1561, where the vortex sky's tunnels showed a green band on the
# left (LU #6), 0.45 to 0.68% of the picture with GDL_INTERP_VGUARD=0, none
# now (d3d_interp.c, scrolled_pair).
GATE_PAD = "interp_gate_pad.txt"
GATE_SHOTS = (1558, 1559, 1561)
GATE_FRAMES = max(GATE_SHOTS) + 5
GATE_ENV = {"GDL_START_WAVE": None, "GDL_GOTO": "36.5,0,-105@1450", "GDL_ANISOTROPY": "16"}


def load_ppm(path):
    """(width, height, RGB bytes) of a binary PPM, or None."""
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError:
        return None
    parts, i = [], 0
    while len(parts) < 4:
        while data[i:i + 1].isspace():
            i += 1
        if data[i:i + 1] == b"#":
            i = data.index(b"\n", i)
            continue
        j = i
        while not data[j:j + 1].isspace():
            j += 1
        parts.append(data[i:j])
        i = j
    if parts[0] != b"P6" or parts[3] != b"255":
        return None
    w, h = int(parts[1]), int(parts[2])
    return w, h, data[i + 1:i + 1 + w * h * 3]


def reduce(img):
    """The game's 4:3 picture in the window, W x H cells, each the mean of
    2x2 samples: a list of (r, g, b)."""
    w, h, px = img
    if w * 3 > h * 4:
        cw, ch = h * 4 // 3, h
    else:
        cw, ch = w, w * 3 // 4
    x0, y0 = (w - cw) // 2, (h - ch) // 2
    out = []
    for cy in range(H):
        rows = [y0 + min(ch - 1, int((cy + f) * ch / H)) for f in (0.25, 0.75)]
        for cx in range(W):
            cols = [x0 + min(cw - 1, int((cx + f) * cw / W)) for f in (0.25, 0.75)]
            r = g = b = 0
            for y in rows:
                base = y * w
                for x in cols:
                    o = (base + x) * 3
                    r += px[o]
                    g += px[o + 1]
                    b += px[o + 2]
            out.append((r >> 2, g >> 2, b >> 2))
    return out


def differs(a, b):
    return abs(a[0] - b[0]) > TOL or abs(a[1] - b[1]) > TOL or abs(a[2] - b[2]) > TOL


def diff_mask(a, b):
    return [differs(x, y) for x, y in zip(a, b)]


def save_diff(path, base, mask):
    with open(path, "wb") as f:
        f.write(b"P6\n%d %d\n255\n" % (W, H))
        f.write(bytes(v for c, m in zip(base, mask) for v in ((255, 0, 0) if m else (c[0] // 3, c[1] // 3, c[2] // 3))))


def shots_env(shots=SHOTS):
    frames = sorted({n for s in shots for n in (s - 1, s)})
    return ",".join(str(n) for n in frames)


def names(shots=SHOTS):
    """The files the run leaves for shots."""
    out = []
    for s in shots:
        out += ["window-%d.ppm" % s, "window-%d-game.ppm" % s, "window-%d-game.ppm" % (s - 1)]
    return out


def run(exe, disc, work, pad=PAD, frames=FRAMES, shots=SHOTS, env=None):
    """The run into work; None, or why it failed."""
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "user"))
    extra = dict(env or {}, GDL_INTERPOLATE="1", GDL_SHOT_WINDOW=shots_env(shots))
    if sys.platform == "darwin" and exe is not None:
        # GL needs a window: the hidden one GDL_HEADLESS makes, not the
        # offscreen driver run_here picks, which has no GL on a Mac.
        extra["SDL_VIDEODRIVER"] = "cocoa"
    if exe is None:
        cmd = [sys.executable, os.path.join(SCR, "android.py"), "run", "--out", work, "--timeout", "600",
               "--push", os.path.join(SCR, pad), "--env", "GDL_PAD_SCRIPT=$EXT/" + pad]
        for k, v in dict(gamecheck.settings(None, pad, frames), **extra).items():
            if v is not None:  # None: not set
                cmd += ["--env", "%s=%s" % (k, v)]
        for n in names(shots):
            cmd += ["--fetch", n]
        out = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout
        with open(os.path.join(work, "android-run.txt"), "w") as f:
            f.write(out)
        if "still running after" in out:
            return "the run hung"
    else:
        rc = gamecheck.run_here(exe, disc, work, pad, frames, extra)
        if rc is None:
            return "the run hung"
        if rc != 0:
            return "exit %d, not the frame limit (%s)" % (rc, os.path.join(work, "gdl.log"))
    return None


def pictures(work, n):
    """{'mid', 'game', 'prev'}: frame n's reduced pictures, or None where missing."""
    def get(name):
        img = load_ppm(os.path.join(work, name))
        return reduce(img) if img else None
    return {"mid": get("window-%d.ppm" % n), "game": get("window-%d-game.ppm" % n),
            "prev": get("window-%d-game.ppm" % (n - 1))}


def check_between(work, n, p, fails, limit=None):
    """The in-between picture shows only what frame n-1 or n has, or a
    blend: cells unlike both, and unlike their mean, beyond the frames' own
    difference (or beyond limit, a fraction of the picture)."""
    mid, prev, game = p["mid"], p["prev"], p["game"]
    step = sum(diff_mask(prev, game)) / float(W * H)
    odd = [differs(m, a) and differs(m, b) and differs(m, ((a[0] + b[0]) >> 1, (a[1] + b[1]) >> 1, (a[2] + b[2]) >> 1))
           for m, a, b in zip(mid, prev, game)]
    u = sum(odd) / float(W * H)
    if limit is None:
        limit = max(BETWEEN_MIN, step * BETWEEN_EXTRA)
    print("frame %d between: %.2f%% unlike both frames (N-1 and N differ by %.2f%%; limit %.2f%%)"
          % (n, u * 100, step * 100, limit * 100))
    if u > limit:
        path = os.path.join(work, "diff-%d-between.ppm" % n)
        save_diff(path, mid, odd)
        fails.append("frame %d: the in-between picture shows %.1f%% of the picture unlike frame %d and %d "
                     "(they differ by %.1f%%): %s" % (n, u * 100, n - 1, n, step * 100, path))


def check_still(work, n, p, fails):
    """Nothing new in the in-between picture where frames n-1 and n are the
    same, away from where they differ."""
    mid, prev, game = p["mid"], p["prev"], p["game"]
    moved = diff_mask(prev, game)
    near = [False] * (W * H)
    for y in range(H):
        for x in range(W):
            if moved[y * W + x]:
                for yy in range(max(0, y - STILL_GROW), min(H, y + STILL_GROW + 1)):
                    row = yy * W
                    for xx in range(max(0, x - STILL_GROW), min(W, x + STILL_GROW + 1)):
                        near[row + xx] = True
    odd = [differs(m, a) and differs(m, b) and not c for m, a, b, c in zip(mid, prev, game, near)]
    u = sum(odd) / float(W * H)
    print("frame %d still: %.3f%% unlike both frames where they agree (limit %.3f%%)" % (n, u * 100, STILL_MAX * 100))
    if u > STILL_MAX:
        path = os.path.join(work, "diff-%d-still.ppm" % n)
        save_diff(path, mid, odd)
        fails.append("frame %d: the in-between picture shows %.2f%% of the picture where frame %d and %d agree "
                     "(a piece stretched across): %s" % (n, u * 100, n - 1, n, path))


def check_gaps(work, n, p, fails):
    """No black in the in-between picture where frames n-1 and n both show
    something."""
    odd = [sum(m) < GAP_DARK and sum(a) > GAP_LIT and sum(b) > GAP_LIT
           for m, a, b in zip(p["mid"], p["prev"], p["game"])]
    u = sum(odd) / float(W * H)
    print("frame %d gaps: %.2f%% black where both frames show something (limit %.2f%%)" % (n, u * 100, GAP_MAX * 100))
    if u > GAP_MAX:
        path = os.path.join(work, "diff-%d-gaps.ppm" % n)
        save_diff(path, p["mid"], odd)
        fails.append("frame %d: %.2f%% of the in-between picture is black where frame %d and %d show something "
                     "(pieces drawn apart): %s" % (n, u * 100, n - 1, n, path))


def check_against(work, other, n, p, fails):
    q = pictures(other, n)
    if not q["mid"] or not q["game"]:
        print("frame %d against: not in %s" % (n, other))
        return
    gm = diff_mask(p["game"], q["game"])
    mm = diff_mask(p["mid"], q["mid"])
    g, m = sum(gm) / float(W * H), sum(mm) / float(W * H)
    if g > AGAINST_GAME_MAX:
        print("frame %d against: game pictures differ by %.2f%% (limit %.2f%%)" % (n, g * 100, AGAINST_GAME_MAX * 100))
        fails.append("frame %d: the game's own picture differs from %s's by %.1f%%: not the same game there "
                     "(%s)" % (n, other, g * 100, os.path.join(work, "gdl.log")))
        return
    limit = max(AGAINST_MIN, g * AGAINST_EXTRA)
    print("frame %d against: in-between pictures differ by %.2f%%, game pictures by %.2f%% (limit %.2f%%)"
          % (n, m * 100, g * 100, limit * 100))
    if m > limit:
        path = os.path.join(work, "diff-%d-against.ppm" % n)
        save_diff(path, p["mid"], mm)
        save_diff(os.path.join(work, "diff-%d-against-game.ppm" % n), p["game"], gm)
        fails.append("frame %d: the in-between picture differs from %s's by %.1f%% where the game's frame "
                     "differs by %.1f%%: %s" % (n, other, m * 100, g * 100, path))


def self_test():
    """The comparisons on made-up pictures: a block moving 8 cells, its
    in-between pictures half way (passes), with the block's colour wrong
    (fails between), with a bar where the frames agree (fails still), and
    against another run's that is the same but for a small rounding
    (passes) or a wrong picture (fails against)."""
    def picture(x, colour, noise=0, bar=False):
        px = bytearray()
        for y in range(H):
            for c in range(W):
                v = (c + y) % 64 + noise
                if x <= c < x + 80 and 60 <= y < 140:
                    px += bytes(colour)
                elif bar and 20 <= c < 50 and 180 <= y < 190:
                    px += bytes((230, 230, 230))
                else:
                    px += bytes((v, v, v))
        return W, H, bytes(px)

    def write(d, name, img):
        with open(os.path.join(d, name), "wb") as f:
            f.write(b"P6\n%d %d\n255\n" % (img[0], img[1]) + img[2])

    def frames(d, mid, noise=0):
        os.makedirs(d, exist_ok=True)
        for n in SHOTS:
            write(d, "window-%d-game.ppm" % (n - 1), picture(100, (200, 40, 40), noise))
            write(d, "window-%d-game.ppm" % n, picture(108, (200, 40, 40), noise))
            write(d, "window-%d.ppm" % n, mid)

    bad = []
    lit = [(60, 60, 60)] * (W * H)
    for name, mid, want in (("no gaps", lit, 0), ("a gap", [(0, 0, 0)] * 500 + lit[500:], 1)):
        fails = []
        d = tempfile.mkdtemp(prefix="interp-pictures-gaps-")
        check_gaps(d, 1, {"mid": mid, "prev": lit, "game": lit}, fails)
        shutil.rmtree(d, ignore_errors=True)
        if bool(fails) != bool(want):
            bad.append("%s: gaps %s" % (name, "failed" if fails else "passed"))
    tmp = tempfile.mkdtemp(prefix="interp-pictures-test-")
    try:
        for name, mid, noise, want_between, want_against, want_still in (
                ("good", picture(104, (200, 40, 40)), 0, 0, 0, 0),
                ("wrong colour", picture(104, (40, 200, 40)), 0, 1, None, None),
                ("stray bar", picture(104, (200, 40, 40), bar=True), 0, 0, None, 1),
                ("rounding", picture(104, (204, 44, 38), 3), 3, 0, 0, 0),
                ("another picture", picture(160, (200, 40, 40), 3), 3, None, 1, None)):
            d = os.path.join(tmp, name.replace(" ", "-"))
            frames(d, mid, noise)
            for n in SHOTS[:1]:
                p = pictures(d, n)
                if want_between is not None:
                    fails = []
                    check_between(d, n, p, fails)
                    if bool(fails) != bool(want_between):
                        bad.append("%s: between %s" % (name, "failed" if fails else "passed"))
                if want_still is not None:
                    fails = []
                    check_still(d, n, p, fails)
                    if bool(fails) != bool(want_still):
                        bad.append("%s: still %s" % (name, "failed" if fails else "passed"))
                if want_against is not None and name != "good":
                    fails = []
                    check_against(d, os.path.join(tmp, "good"), n, p, fails)
                    if bool(fails) != bool(want_against):
                        bad.append("%s: against %s" % (name, "failed" if fails else "passed"))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for b in bad:
        print("FAIL " + b)
    print("interp_pictures self-test: %s" % ("FAIL" if bad else "PASS"))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe")
    ap.add_argument("--disc")
    ap.add_argument("--android", action="store_true", help="on the attached device or emulator (android.py)")
    ap.add_argument("--work", default=os.path.join(ROOT, "build", "interp-pictures"))
    ap.add_argument("--against", help="another platform's --work of the same run, to compare with")
    ap.add_argument("--no-run", action="store_true", help="compare the pictures already in --work")
    ap.add_argument("--self-test", action="store_true", help="check the comparisons on made-up pictures")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if not a.no_run and not a.android and not (a.exe and a.disc):
        ap.error("--exe and --disc, or --android")
    work = os.path.abspath(a.work)
    fails = []
    if not a.no_run:
        why = run(None if a.android else os.path.abspath(a.exe), a.disc, work, shots=SHOTS + ZOOM_SHOTS)
        if why:
            print("FAIL " + why)
            return 1
    made = 0
    for n in SHOTS:
        p = pictures(work, n)
        if not p["game"] or not p["mid"]:
            # No held frame: the game's frame was shown as it is (a cut).
            print("frame %d: no in-between picture" % n)
            continue
        made += 1
        if p["prev"]:
            check_between(work, n, p, fails)
            check_still(work, n, p, fails)
        if a.against:
            check_against(work, os.path.abspath(a.against), n, p, fails)
    if made < len(SHOTS) // 2:
        fails.append("only %d of %d frames had an in-between picture (see %s)" % (made, len(SHOTS),
                                                                                  os.path.join(work, "gdl.log")))
    for n in ZOOM_SHOTS:
        p = pictures(work, n)
        if not p["game"] or not p["mid"] or not p["prev"]:
            fails.append("zoom frame %d: no in-between picture (see %s)" % (n, os.path.join(work, "gdl.log")))
            continue
        print("zoom", end=" ")
        check_between(work, n, p, fails)
        print("zoom", end=" ")
        check_gaps(work, n, p, fails)
        if a.against:
            print("zoom", end=" ")
            check_against(work, os.path.abspath(a.against), n, p, fails)
    menu = os.path.join(work, "menu")
    if not a.no_run:
        why = run(None if a.android else os.path.abspath(a.exe), a.disc, menu, MENU_PAD, MENU_FRAMES, MENU_SHOTS)
        if why:
            fails.append("the menu run: " + why)
    for n in MENU_SHOTS:
        p = pictures(menu, n)
        if not p["game"] or not p["mid"] or not p["prev"]:
            fails.append("menu frame %d: no in-between picture (see %s)" % (n, os.path.join(menu, "gdl.log")))
            continue
        print("menu", end=" ")
        check_between(menu, n, p, fails, MENU_MAX)
    crowd = os.path.join(work, "crowd")
    if not a.no_run:
        why = run(None if a.android else os.path.abspath(a.exe), a.disc, crowd, PAD, CROWD_FRAMES, CROWD_SHOTS,
                  CROWD_ENV)
        if why:
            fails.append("the crowd run: " + why)
    for n in CROWD_SHOTS:
        p = pictures(crowd, n)
        if not p["game"] or not p["mid"] or not p["prev"]:
            fails.append("crowd frame %d: no in-between picture (see %s)" % (n, os.path.join(crowd, "gdl.log")))
            continue
        print("crowd", end=" ")
        check_between(crowd, n, p, fails)
        print("crowd", end=" ")
        check_still(crowd, n, p, fails)
        if a.against:
            print("crowd", end=" ")
            check_against(crowd, os.path.join(os.path.abspath(a.against), "crowd"), n, p, fails)
    gate = os.path.join(work, "gate")
    if not a.no_run:
        why = run(None if a.android else os.path.abspath(a.exe), a.disc, gate, GATE_PAD, GATE_FRAMES, GATE_SHOTS,
                  GATE_ENV)
        if why:
            fails.append("the gate run: " + why)
    for n in GATE_SHOTS:
        p = pictures(gate, n)
        if not p["game"] or not p["mid"] or not p["prev"]:
            fails.append("gate frame %d: no in-between picture (see %s)" % (n, os.path.join(gate, "gdl.log")))
            continue
        print("gate", end=" ")
        check_between(gate, n, p, fails)
        print("gate", end=" ")
        check_still(gate, n, p, fails)
        if a.against:
            print("gate", end=" ")
            check_against(gate, os.path.join(os.path.abspath(a.against), "gate"), n, p, fails)
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
