#!/usr/bin/env python3
"""The screen tour (docs/screen-tour.md): the screens after the game's key
events, reached headless on the fixed clock, with what each one shows read
back from GDL_SCREENLOG (src/game/screenlog.c: every string and 2D picture
drawn, by frame). Catches a screen that comes up without its words, as
Legacy-Unbound #13's level-end stats without their labels.

    python3 tools/scripts/screentour.py --exe build/ci-mac/gdl --disc <disc> [--work DIR] [--against DIR]
    python3 tools/scripts/screentour.py --android [--work DIR] [--against DIR]
    python3 tools/scripts/screentour.py --self-test

Two runs into A1 (GDL_START_WAVE=0x100), one player, damage on:

  level: screentour_level_pad.txt: the pause menu opened and closed, a
         level up in play (GDL_SCREENLOG_EXP, through the game's AddExp),
         player 1 on the level's exit (GDL_SCREENLOG_EXIT), then the
         level's stats, the level-up page, the shop, the inventory and the
         select screen, back to the Tower;
  death: screentour_death_pad.txt: player 1 killed by the grunts and sent
         back to the Tower, the Tower menu, the inventory, Quit Game and
         its question, the game over screen and the title.

Each screen must come, in its order, with the words listed in CHECKS (a
check names the frame it was first met). Prints "screen-tour <digest>":
the SHA-256 of both runs' log lines, cut to 32 hex digits, which ci.py puts in
this machine's commit status for the other machine's to match (every
platform draws the same words on the same frames). --against compares
both logs line by line with another platform's (its --work), naming the
first line that differs. The logs hold the game's own strings and texture
names, read from the player's disc: nothing is committed.

PASS, or every failure; exits 0 or 1. --self-test checks the checks on
made-up logs and pictures (ci.py's unit step).
"""
import argparse
import hashlib
import os
import re
import shutil
import sys

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
import gamecheck  # noqa: E402
import interp_pictures as pics  # noqa: E402

# name, pad, frames, the test hooks' settings
RUNS = (("level", "screentour_level_pad.txt", 2000,
         {"GDL_SCREENLOG_EXP": "1100:3000", "GDL_SCREENLOG_EXIT": "1130"}),
        ("death", "screentour_death_pad.txt", 3150, {}))

LABELED = re.compile(r"^(Gold|Kills|Exp\.): \d+$")  # a pile's line: "Gold: 120", "Exp.: 6000"

# run, check, game_mode or None, words that must all be on screen at once,
# (pattern, how many strings must match it) or None, and the frame the
# window is saved on for the pictures (its words must still be on screen
# then), or None. A word matches with or without the * of a glowing draw.
# Checks of a run are met in this order.
CHECKS = (
    ("level", "pause menu", 0x4010, ("Game Menu", "Settings", "Quit Level"), None, 1040),
    ("level", "level up in play", 0x4010, ("EXPERIENCE",), (re.compile(r"^LEVEL \d+$"), 1), 1110),
    ("level", "level-end stats", 0x4012, ("Stats",), (re.compile(r"^.*: \d+$"), 2), 1470),
    ("level", "level-end stats labels", 0x4012, ("Stats",), (LABELED, 3), None),
    ("level", "level-up page", 0x4012, ("Strength", "Armor", "Magic", "Speed", "Health"),
     (re.compile(r"^Level \d+$"), 1), 1684),
    ("level", "shop", 0x4012, ("Shop", "EXIT"), None, 1740),
    ("level", "inventory", 0x4012, ("Inv",), None, 1860),
    ("level", "select screen", 0x400b, ("Done", "Save", "Load"), None, 1930),
    ("level", "back in the Tower", 0x4010, ("Tower",), None, 1990),
    ("death", "died: back to the Tower", None, ("IN TOWER",), None, 1500),
    ("death", "Tower menu", 0x4010, ("Tower Menu", "Inventory", "Quit Game", "Shop"), None, 2030),
    ("death", "inventory from the menu", 0x4012, ("Inv",), None, 2200),
    ("death", "quit question", 0x4010, ("Quit Game?", "Yes", "No"), None, 2740),
    ("death", "game over", None, ("GAME OVER",), None, 2880),
    ("death", "title", 0x8009, ("Press START",), None, 3120),
)
# The pictures: the window cut to the game's 4:3 picture (interp_pictures'
# reduce) and averaged into GRID cells, a cell differing when a colour
# channel is more than TOL apart. Averaging takes out the edges that a
# different window size rasterises differently (the emulator's 2400x1080
# against the Mac's 1280x960: 0 cells on every screen), while a word gone
# is still seen (one 4-digit number erased from the stats: 17 cells). A
# screen may differ from another platform's in LIMIT cells.
# The desktop window asked for: 1280x960, the size the Mac's Retina window
# and the devices (720+ lines) draw at. At 640x480 (the PC's old size) thin
# HUD lines land differently in the cells: 56-456 cells past TOL, 0.9.8's gate.
WINDOW = (1280, 960)
GRID, TOL, LIMIT = (80, 60), 16, 4
# What every tour's pictures must be drawn with, on any platform, for them
# to compare (the game's "draw settings" line in each run's gdl.log,
# tour_settings): 720 lines or more (0.9.8's gate: the PC at 480 lines was
# 56-456 cells off everyone else), the game's 4:3, the Xbox's signs, and
# gamecheck.LOOK's internal resolution, anisotropy and MSAA (0.9.8's Switch
# drew at 2x with 16x anisotropy, its own defaults, and its shop scroll
# came out 10% brighter than every other platform's).
# Not one size: a desktop draws 1280x960, a Switch 1280x720 or 1920x1080.
MIN_LINES, ASPECT, SIGNS = 720, "4:3", "xbox"
SETTINGS = re.compile(r"gdl: draw settings: window (\d+)x(\d+), aspect (\S+), signs (\S+), scale (-?\d+), "
                      r"anisotropy (\d+), msaa (\d+)")
# Checks that fail on main today, each with its issue: reported, not a
# failure, until the fix lands (then the check says to take it out of here).
KNOWN = {}

# Words the port puts in the game's strings for the machine it runs on
# (src/platform/button_words.c: the save screens name the Xbox, its
# HardDisk and START as this machine's: the Mac, the PC, the Switch and its
# SD Card, an Android device and its storage), each platform's own: the digest
# and --against compare them as one.
PLATFORM_WORDS = ((re.compile(r'"(?:your )?(?:Mac|PC|Switch|device)"'), '"<this machine>"'),
                  (re.compile(r'"(?:MAC|PC|SWITCH|DEVICE)"'), '"<THIS MACHINE>"'),
                  (re.compile(r'"(?:SD Card|storage)(\.?)"'), r'"HardDisk\1"'),
                  (re.compile(r'"or quit\."'), '"console."'),
                  (re.compile(r'\bPLUS\b'), 'START'))


def same_everywhere(line):
    """line with each platform's own words (PLATFORM_WORDS) as one; a text
    line's words sorted again after (as screenlog.c sorts them), since
    "storage" and "HardDisk" sort to different places."""
    for pat, to in PLATFORM_WORDS:
        line = pat.sub(to, line)
    m = re.match(r'^(frame \d+ (?:text|pics) \d+)((?: "(?:[^"\\]|\\.)*")*)$', line)
    if m:
        words = sorted(re.findall(r' "(?:[^"\\]|\\.)*"', m.group(2)), key=lambda w: w[2:-1])
        line = m.group(1) + "".join(words)
    return line


LINE = re.compile(r"^frame (\d+) (screen|text|pics) (.*)$")
WORD = re.compile(r'"((?:[^"\\]|\\.)*)"')


def screens(path):
    """[(frame, game_mode, {strings on screen})], one per text line."""
    out, mode = [], None
    try:
        f = open(path, encoding="utf-8", errors="replace")
    except OSError:
        return out
    with f:
        for line in f:
            m = LINE.match(line.rstrip("\n"))
            if not m:
                continue
            if m.group(2) == "screen":
                mode = int(m.group(3), 16)
            elif m.group(2) == "text":
                words = {w.replace('\\"', '"').replace("\\\\", "\\") for w in WORD.findall(m.group(3))}
                words |= {w[1:] for w in words if w.startswith("*")}
                # The Switch's own button names count as the checks' words
                # (its title says "Press PLUS" where the others say START).
                out.append((int(m.group(1)), mode, words | {re.sub(r"\bPLUS\b", "START", w) for w in words}))
    return out


def holds(entry, mode, words, pattern):
    frame, m, have = entry
    return (mode is None or m == mode) and all(w in have for w in words) and \
        (not pattern or sum(1 for w in have if pattern[0].match(w)) >= pattern[1])


def on_screen(log, frame):
    """The log's entry for what is on screen at frame, or None."""
    last = None
    for e in log:
        if e[0] > frame:
            break
        last = e
    return last


def tour(log, checks):
    """{check: frame it was met, or None}, met in order; a check not met
    leaves the next to search from the last one met."""
    got, start = {}, 0
    for name, mode, words, pattern in checks:
        got[name] = None
        for i in range(start, len(log)):
            if holds(log[i], mode, words, pattern):
                got[name] = log[i][0]
                start = i  # the next check from here (one missed leaves it)
                break
    return got


def first_difference(a, b):
    """The first line two logs differ at, or None."""
    try:
        la = open(a, encoding="utf-8", errors="replace").read().splitlines()
        lb = open(b, encoding="utf-8", errors="replace").read().splitlines()
    except OSError as e:
        return str(e)
    for n, (x, y) in enumerate(zip(la, lb), 1):
        if same_everywhere(x) != same_everywhere(y):
            return "line %d: %s | %s" % (n, x[:160], y[:160])
    if len(la) != len(lb):
        return "%s has %d lines, %s %d" % (a, len(la), b, len(lb))
    return None


def run(exe, disc, work, name, pad, frames, extra):
    """The run's screen log, or (None, why)."""
    d = os.path.join(work, name)
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(os.path.join(d, "user"))
    log = os.path.join(d, "screen.txt")
    shots = [c[5] for c in CHECKS if c[0] == name and c[5]]
    extra = dict(extra, GDL_SHOT_WINDOW=",".join(map(str, shots)), GDL_WIDTH=str(WINDOW[0]),
                 GDL_HEIGHT=str(WINDOW[1]))
    if exe is None:
        rc = gamecheck.run_android(d, pad, frames, dict(extra, GDL_SCREENLOG="screen.txt"),
                                   fetch=["window-%d.ppm" % n for n in shots])
    else:
        if sys.platform == "darwin":
            # GL needs a window: the hidden one GDL_HEADLESS makes, not the
            # offscreen driver run_here picks, which has no GL on a Mac.
            extra["SDL_VIDEODRIVER"] = "cocoa"
        rc = gamecheck.run_here(exe, disc, d, pad, frames, dict(extra, GDL_SCREENLOG=log))
    if rc is None:
        return None, "%s: hung" % name
    if not os.path.exists(log):
        return None, "%s: no screen log (exit %s; %s)" % (name, rc, os.path.join(d, "gdl.log"))
    if rc != 0:
        return None, "%s: exit %s, not the frame limit (%s)" % (name, rc, os.path.join(d, "gdl.log"))
    return log, None


def cells(img):
    """The picture as GRID cells, each the mean of its part of reduce's."""
    r, (gw, gh) = pics.reduce(img), GRID
    fx, fy = pics.W // gw, pics.H // gh
    out = []
    for y in range(gh):
        for x in range(gw):
            s = [0, 0, 0]
            for yy in range(y * fy, (y + 1) * fy):
                for c in r[yy * pics.W + x * fx:yy * pics.W + (x + 1) * fx]:
                    s[0] += c[0]
                    s[1] += c[1]
                    s[2] += c[2]
            out.append(tuple(v // (fx * fy) for v in s))
    return out


def save_diff(path, img, mask):
    """interp_pictures' diff picture at its size: the cells that differ red."""
    gw = GRID[0]
    fx, fy = pics.W // gw, pics.H // GRID[1]
    big = [mask[(i // pics.W // fy) * gw + (i % pics.W) // fx] for i in range(pics.W * pics.H)]
    pics.save_diff(path, pics.reduce(img), big)


def tour_settings(d, name):
    """Why the run in d didn't draw as every tour must (MIN_LINES, ASPECT,
    SIGNS, gamecheck.LOOK), from the draw settings line in its gdl.log, or
    None."""
    path = os.path.join(d, "gdl.log")
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            m = SETTINGS.search(f.read())
    except OSError:
        return "%s: no gdl.log to read the draw settings from (%s)" % (name, path)
    if not m:
        return "%s: no draw settings line in %s (a build from before it?)" % (name, path)
    w, h, aspect, signs = int(m.group(1)), int(m.group(2)), m.group(3), m.group(4)
    look = m.group(5, 6, 7)
    wrong = []
    if h < MIN_LINES:
        wrong.append("%dx%d, under %d lines" % (w, h, MIN_LINES))
    if aspect != ASPECT:
        wrong.append("aspect %s, not %s" % (aspect, ASPECT))
    if signs != SIGNS:
        wrong.append("signs %s, not %s" % (signs, SIGNS))
    for what, got, want in zip(("scale", "anisotropy", "msaa"), look, gamecheck.LOOK):
        if got != want:
            wrong.append("%s %s, not %s" % (what, got, want))
    if wrong:
        return ("%s: drawn with other settings than every tour's (%s), so its pictures don't compare with other "
                "platforms': %s" % (name, "; ".join(wrong), path))
    print("%s: draw settings %dx%d, aspect %s, signs %s" % (name, w, h, aspect, signs))
    return None


def picture_check(work, against, name, check, frame, fails):
    """The screen's picture at frame against another platform's."""
    mine = pics.load_ppm(os.path.join(work, name, "window-%d.ppm" % frame))
    if not mine:
        fails.append("%s: no picture of the %s (window-%d.ppm)" % (name, check, frame))
        return
    if not against:
        return
    other = pics.load_ppm(os.path.join(against, name, "window-%d.ppm" % frame))
    if not other:
        print("%s: %s picture: none in %s" % (name, check, against))
        return
    mask = [max(abs(x[0] - y[0]), abs(x[1] - y[1]), abs(x[2] - y[2])) > TOL
            for x, y in zip(cells(mine), cells(other))]
    n = sum(mask)
    print("%s: %s picture: %d of %dx%d cells differ from %s's (limit %d)" % (name, check, n, GRID[0], GRID[1],
                                                                            against, LIMIT))
    if n > LIMIT:
        path = os.path.join(work, name, "diff-%d.ppm" % frame)
        save_diff(path, mine, mask)
        fails.append("%s: the %s picture differs from %s's in %d cells: %s" % (name, check, against, n, path))


def self_test():
    """The checks on made-up logs and pictures, no disc (ci.py's unit
    step): a stats page with its labels passes and #13's fails; a missing
    word fails; a shot off its screen is caught; a picture with a word gone
    differs, one only rasterised at another size doesn't."""
    import tempfile
    fails = []
    d = tempfile.mkdtemp()
    log = os.path.join(d, "screen.txt")
    with open(log, "w") as f:
        f.write('frame 10 screen 0x4012\nframe 11 text 3 "Stats" ": 0" ": 6000"\n'
                'frame 20 text 5 "*Gold: 0" "Gold: 0" "Kills: 3" "Exp.: 600" "Stats"\n'
                'frame 30 text 2 "Shop" "Inv"\nframe 40 screen 0x4010\n')
    e = screens(log)
    stats = [c[1:5] for c in CHECKS if c[1] in ("level-end stats", "level-end stats labels", "shop", "inventory")]
    got = tour(e, stats)
    if got != {"level-end stats": 11, "level-end stats labels": 20, "shop": None, "inventory": 30}:
        fails.append("tour: %s" % got)
    if not holds(on_screen(e, 25), 0x4012, ("Stats",), (LABELED, 3)) or holds(on_screen(e, 15), 0x4012, ("Stats",),
                                                                               (LABELED, 3)):
        fails.append("on_screen: the labels")

    def picture(w, h, word):
        """A dark picture with a light bar, and a block of 'text' if word."""
        px = bytearray(w * h * 3)
        for y in range(h):
            for x in range(w):
                o = (y * w + x) * 3
                px[o:o + 3] = (20, 30, 60) if y < h * 2 // 3 else (40, 120, 40)
                if word and w // 10 <= x < w // 10 + w // 8 and h // 5 <= y < h // 5 + h // 20:
                    px[o:o + 3] = (240, 240, 240)
        return w, h, bytes(px)

    def write(name, img):
        os.makedirs(os.path.join(d, name, "level"), exist_ok=True)
        w, h, px = img
        with open(os.path.join(d, name, "level", "window-5.ppm"), "wb") as f:
            f.write(b"P6\n%d %d\n255\n" % (w, h) + px)

    write("ref", picture(1280, 960, True))
    write("same", picture(640, 480, True))
    write("gone", picture(640, 480, False))
    for name, want in (("same", 0), ("gone", 1)):
        f = []
        picture_check(os.path.join(d, name), os.path.join(d, "ref"), "level", "test", 5, f)
        if len(f) != want:
            fails.append("pictures %s: %s" % (name, f or "passed"))
    # The draw settings line: right at 1280x960 or 1280x720, wrong at the
    # old 640x480, with other signs, at the Switch's own 2x and 16x
    # anisotropy (0.9.8), with MSAA, from a build before the look was
    # logged, and missing.
    look = ", scale 1, anisotropy 1, msaa 0"
    for line, ok in (("window 1280x960, aspect 4:3, signs xbox" + look, True),
                     ("window 1280x720, aspect 4:3, signs xbox" + look, True),
                     ("window 640x480, aspect 4:3, signs xbox" + look, False),
                     ("window 1280x960, aspect auto, signs switch" + look, False),
                     ("window 1280x720, aspect 4:3, signs xbox, scale 0, anisotropy 16, msaa 0", False),
                     ("window 1280x960, aspect 4:3, signs xbox, scale 1, anisotropy 1, msaa 4", False),
                     ("window 1280x960, aspect 4:3, signs xbox", False), (None, False)):
        sd = os.path.join(d, "settings")
        os.makedirs(sd, exist_ok=True)
        with open(os.path.join(sd, "gdl.log"), "w") as f:
            f.write("gdl: GL 4.3\n" + ("gdl: draw settings: %s\n" % line if line else ""))
        why = tour_settings(sd, "level")
        if ((why is None) != ok or (line and "640x480" in line and "under 720 lines" not in why) or
                (line and "anisotropy 16" in line and "anisotropy 16, not 1" not in why)):
            fails.append("draw settings %r: %s" % (line, why or "passed"))
    shutil.rmtree(d, ignore_errors=True)
    for f in fails:
        print("FAIL " + f)
    print("screentour self-test: " + ("FAIL" if fails else "PASS"))
    return 1 if fails else 0


def main():
    if "--self-test" in sys.argv[1:]:
        return self_test()
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe")
    ap.add_argument("--disc")
    ap.add_argument("--android", action="store_true", help="on the attached device or emulator (android.py)")
    ap.add_argument("--work", default=os.path.join(ROOT, "build", "screentour"))
    ap.add_argument("--against", help="another platform's --work, whose logs these must equal")
    ap.add_argument("--device", help="on another device instead (tools/scripts/devices.py: android:<serial>, "
                    "android-ext, ssh:<host>, switch:<console>)")
    a = ap.parse_args()
    if a.device:
        import devices
        devices.use(a.device)
        a.android = True  # every run through gamecheck.run_android, which hands it to the device
    if not a.android and not (a.exe and a.disc):
        ap.error("--exe and --disc, or --android")
    work = os.path.abspath(a.work)
    fails, logs = [], []
    for name, pad, frames, extra in RUNS:
        log, why = run(None if a.android else os.path.abspath(a.exe), a.disc, work, name, pad, frames, extra)
        if not log:
            fails.append(why)
            continue
        logs.append(log)
        why = tour_settings(os.path.join(work, name), name)
        if why:
            fails.append(why)
        entries = screens(log)
        got = tour(entries, [c[1:5] for c in CHECKS if c[0] == name])
        for c in CHECKS:
            if c[0] != name or not c[5] or got.get(c[1]) is None:
                continue
            e = on_screen(entries, c[5])
            if not e or not holds(e, *c[2:5]):
                fails.append("%s: frame %d, the %s's picture, isn't on that screen any more (the tour's "
                             "timing moved: set its frame in CHECKS)" % (name, c[5], c[1]))
            else:
                picture_check(work, a.against, name, c[1], c[5], fails)
        for check, frame in got.items():
            known = KNOWN.get(check)
            if frame is not None:
                print("%s: %s at frame %d" % (name, check, frame))
                if known:
                    fails.append("%s: %s passes now: take it out of screentour.py's KNOWN (%s)" % (name, check,
                                                                                                    known))
            elif known:
                print("%s: %s not met (known: %s)" % (name, check, known))
            else:
                fails.append("%s: %s never came (see %s)" % (name, check, log))
        if a.against:
            other = os.path.join(a.against, name, "screen.txt")
            diff = first_difference(other, log) if os.path.exists(other) else "no %s" % other
            if diff:
                fails.append("%s: the screens differ from %s's: %s" % (name, a.against, diff))
            else:
                print("%s: the same screens as %s's" % (name, a.against))
    if len(logs) == len(RUNS):
        # The lines, not the bytes: a build that wrote \r\n (Windows' text
        # mode) draws the same screens.
        h = hashlib.sha256()
        for log in logs:
            with open(log, "rb") as f:
                for line in f.read().decode("utf-8", "replace").splitlines():
                    h.update(same_everywhere(line).encode("utf-8") + b"\n")
        print("screen-tour %s" % h.hexdigest()[:32])
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
