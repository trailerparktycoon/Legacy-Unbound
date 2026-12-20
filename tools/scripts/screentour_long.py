#!/usr/bin/env python3
"""The long screen tour, for the release gate (tools/rc_check.py;
docs/screen-tour.md "The long tour"): the screens of a boss fight, the
world's end, a purchase, a secret level, save, quit and load, every
option page, a movie and four players, each with its words
(GDL_SCREENLOG) and its picture, as screentour.py checks the short tour's.

    python3 tools/scripts/screentour_long.py --exe <gdl> --disc <disc> [--work DIR] [--against DIR] [--only RUN]
    python3 tools/scripts/screentour_long.py --android [--ext] [--work DIR] [--against DIR] [--only RUN]

Runs, each on the fixed clock from its own pad script, one player unless
said:

  boss:    A6 (the castle's boss, GDL_START_WAVE=0x105), GDL_BOT from frame
           900 with damage off: the boss dies, then the stats, the level
           page, the shop (a Key bought twice), the inventory, the select
           screen and the Tower, where the world-complete story plays;
  save:    the same boss and shop, then Save on the select screen, Quit,
           Load from the title: the character comes back as saved;
  secret:  S1 (wave 0xC00, the timed coin room), the bot until time runs
           out and the map screen;
  options: the title's Options, each page (Audio, Game Options, Compass,
           Controls, Graphics) opened and closed;
  movie:   GDL_MOVIES=1: the opening movie (midway.wmv), its picture, and
           gdl.log's count of the pictures shown;
  four:    four players (four_players_pad.txt) into the Tower; GDL_GAMECHECK
           says all four are in play;
  startsaves: the start screen (GDL_START_SCREEN_SCRIPT,
           screentour_long_saves_script.txt) from the save run's saves:
           its Saves pages, Export, Import that file, the question, Replace,
           Restore a backup, Download saves and Sync, each page's words
           (GDL_UI_TEXTLOG) and picture. Its words aren't in the digest:
           file names carry the time, and the folders are the machine's.

Each run's screens (CHECKS) must come in order with their words; the
window is saved on each one's frame and, with --against (another
platform's --work: the PC's is the reference), compared as screentour.py
compares pictures. Prints "screen-tour-long <digest>" over every run's log
lines (screentour.same_everywhere: the save screens' "Mac", "PC" or
"Switch" as one), and with --against names the first line of a run that
differs. --only runs one. A run is a pad script and settings, so another
machine runs the same tour (Part 4: the Switch, the Deck, the RG552).

Nothing is committed: the logs and pictures are output of the player's
disc. PASS, or every failure; exits 0 or 1.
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
import screentour  # noqa: E402

BOSS = {"GDL_START_WAVE": "0x105", "GDL_BOT": "0", "GDL_BOT_FROM": "900", "GDL_NO_DAMAGE": "1"}
# name, pad, frames, settings
RUNS = (("boss", "screentour_long_boss_pad.txt", 8000, BOSS),
        ("save", "screentour_long_save_pad.txt", 8400, BOSS),
        ("secret", "gamecheck_idle_pad.txt", 3100, dict(BOSS, GDL_START_WAVE="0xc00")),
        ("options", "screentour_long_options_pad.txt", 1150, {"GDL_START_WAVE": None}),
        ("graphics", "screentour_long_options_pad.txt", 1500, {"GDL_START_WAVE": None}),
        ("movie", "gamecheck_idle_pad.txt", 400, {"GDL_MOVIES": "1", "GDL_START_WAVE": None}),
        ("four", "four_players_pad.txt", 3700, {"GDL_START_WAVE": None}),
        ("startsaves", None, 100, {}))

# The start screen's Saves pages (net_screen.c, drawn by ui_saves.c as the
# launcher's are), driven by GDL_START_SCREEN_SCRIPT from the save run's
# saves: each page mark's words (GDL_UI_TEXTLOG: the page, and the next
# one opening) and its picture (window-<n>.ppm, in the script's order),
# compared with --against's only where the page shows no folder of this
# machine's and no file named by the time (the last column).
SAVES_SCRIPT = "screentour_long_saves_script.txt"
SAVES_PAGES = (
    ("menu", ("Play", "Saves", "Report a problem"), True),
    ("saves", ("SAVES", "Export saves", "Import saves", "Restore a backup", "Upload saves", "Download saves",
               "Sync: off"), False),
    ("exported", ("Your saves were exported", "Done"), False),
    ("import", ("IMPORT SAVES", "Pick a saves file", "Choose"), False),
    ("question", ("Replace all your saves?", "THIS DEVICE", "INCOMING", "Sorceress, level 6"), False),
    ("replaced", ("Your saves were replaced",), False),
    ("restore", ("RESTORE A BACKUP", "Pick a backup"), False),
    ("download", ("DOWNLOAD SAVES", "Enter the code", "Download"), True),
    ("sync", ("Sync is off", "Turn on sync", "Join sync"), True),
)

LEVEL = (re.compile(r"^LEVEL \d+$"), 1)
# Runs whose screens are each platform's own by design: the port's Graphics
# page lists what the platform has (Fullscreen on a desktop, not on Android
# or the Switch). Their words are checked; they aren't in the digest, and
# --against doesn't compare their text or pictures.
OWN = ("graphics",)
# run, check, game_mode or None, words all on screen at once, (pattern,
# how many) or None, the frame its picture is saved on or None
CHECKS = (
    ("boss", "the boss level", 0x4010, ("LIMITED GROWTH",), None, 1000),
    ("boss", "a level up in the fight", 0x4010, ("EXPERIENCE",), LEVEL, None),
    ("boss", "the stats after the boss", 0x4012, ("Stats",), (screentour.LABELED, 3), 6080),
    ("boss", "the shop", 0x4012, ("Shop", "EXIT", "Key", "Levitation"), None, 6340),
    ("boss", "a Key bought twice", 0x4012, ("Shop", "5800", "2"), None, 6500),
    ("boss", "the inventory", 0x4012, ("Inv",), None, 6680),
    ("boss", "the select screen", 0x400b, ("Done", "Save", "Load", "Quit"), None, 6740),
    ("boss", "back in the Tower", 0x4010, ("Tower",), None, None),
    ("boss", "the world complete", 0x4010, ("Congratulations!",), None, 7010),
    ("boss", "the world's story", 0x4010, ("You have recovered the Shard",), None, None),
    ("boss", "the next quest", 0x4010, ("To recover all eight shards that restore",), None, 7700),
    ("save", "the save's device", 0x400b, ("will now be", "accessed."), None, None),
    ("save", "the save's slot", 0x400b, ("Choose a", "Location to", "Write to", "Empty"), None, 6960),
    ("save", "saved", 0x400b, ("Save", "Complete"), None, None),
    ("save", "the title after Quit", 0x8009, ("Start", "Options"), None, 7350),
    ("save", "the load's slot", 0x400b, ("Choose a", "File to Load"), None, 7660),
    ("save", "loaded", 0x400b, ("Load", "Complete"), None, None),
    ("save", "the loaded character", 0x400b, ("Level 6", "5800", "Strength"), None, 7770),
    ("save", "the Tower, as saved", 0x4010, ("Tower", "5800"), None, 7900),
    ("save", "the Tower's story", 0x4010, ("You need 20 Golden Eagle Feathers",), None, 8300),
    ("secret", "the secret level", 0x4010, ("Lab", "GRAB COINS BEFORE TIME RUNS OUT"), None, 820),
    ("secret", "time's up: the map", 0x400f, (), None, None),
    ("options", "the options menu", 0x8009, ("Options", "Audio", "Game Options", "Compass", "Controls", "Graphics"),
     None, 380),
    ("options", "Audio", 0x8009, ("Music Volume",), None, 480),
    ("options", "Game Options", 0x8009, ("Difficulty",), None, 680),
    ("options", "Compass", 0x8009, ("Hide",), None, 880),
    ("options", "Controls", 0x8009, ("Vibration ",), None, 1080),
    ("graphics", "Graphics", 0x8009, ("Graphics",), (re.compile(r"^Frame Rate +\d+ fps$"), 1), 1280),
    ("movie", "the title after the movie", 0x8009, ("Press START",), None, None),
    ("four", "the Tower", 0x4010, ("Tower",), None, None),
    ("four", "four players in play", 0x4010, ("LV 1", "500"), None, 3600),
)
MOVIE_SHOT = 150  # midway.wmv on screen (the movie run's own picture)


def run_saves(exe, disc, work, fails):
    """The startsaves run: the start screen's Saves pages from the save
    run's saves (its user folder copied; on a device its tour user folder, which
    the save run left). Its UI text log, or None."""
    d = os.path.join(work, "startsaves")
    shutil.rmtree(d, ignore_errors=True)
    script = os.path.join(SCR, SAVES_SCRIPT)
    shots = ["window-%d.ppm" % (i + 1) for i in range(len(SAVES_PAGES))]
    if exe is None:
        os.makedirs(d)
        rc = gamecheck.run_android(d, "gamecheck_idle_pad.txt", 100,
                                   {"GDL_START_SCREEN_SCRIPT": gamecheck.push(script),
                                    "GDL_UI_TEXTLOG": "ui.txt", "GDL_START_WAVE": None}, fetch=shots)
    else:
        saved = os.path.join(work, "save", "user")
        if not os.path.isdir(saved):
            fails.append("startsaves: no saves from the save run (%s)" % saved)
            return None
        shutil.copytree(saved, os.path.join(d, "user"))
        extra = {"GDL_START_SCREEN_SCRIPT": script, "GDL_UI_TEXTLOG": os.path.join(d, "ui.txt")}
        if sys.platform == "darwin":
            extra["SDL_VIDEODRIVER"] = "cocoa"
        rc = gamecheck.run_here(exe, disc, d, None, 100, extra)
    log = os.path.join(d, "ui.txt")
    if rc is None or not os.path.exists(log):
        fails.append("startsaves: %s (%s)" % ("hung" if rc is None else "no UI text log", os.path.join(d, "gdl.log")))
        return None
    return log


def saves_checks(work, log, against, fails):
    import ui_pages_check
    words = ui_pages_check.page_words(log)
    for i, (page, want, same) in enumerate(SAVES_PAGES):
        missing = [w for w in want if w not in words.get(page, set())]
        print("startsaves: %s%s" % (page, ": missing %s" % missing if missing else ""))
        if missing:
            fails.append("startsaves: the %s page doesn't say %s (%s)" % (page, "; ".join(missing), log))
        screentour.picture_check(work, against if same else None, "startsaves", page, i + 1, fails)


# The save run has run on the device: its saves stay from then on.
SAVED = []


def fresh_before(name):
    """Whether a device's tour user folder is emptied before run name
    (devices.py fresh_saves): up to and including the save run, as each
    run here starts with a new user folder; after it never, since the
    startsaves run reads the save run's saves and a device has one folder
    for every run (here startsaves copies the save run's)."""
    if not getattr(gamecheck.DEVICE, "fresh_saves", None):
        return False
    fresh = not SAVED
    if name == "save":
        SAVED.append(name)
    return fresh


def run(exe, disc, work, name, pad, frames, extra):
    """The run's screen log, or (None, why)."""
    d = os.path.join(work, name)
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(os.path.join(d, "user"))
    shots = [c[5] for c in CHECKS if c[0] == name and c[5]] + ([MOVIE_SHOT] if name == "movie" else [])
    extra = dict(extra, GDL_SHOT_WINDOW=",".join(map(str, shots)), GDL_WIDTH=str(screentour.WINDOW[0]),
                 GDL_HEIGHT=str(screentour.WINDOW[1]))
    log = os.path.join(d, "screen.txt")
    if exe is None:
        if fresh_before(name):
            gamecheck.DEVICE.fresh_saves()
        rc = gamecheck.run_android(d, pad, frames, dict(extra, GDL_SCREENLOG="screen.txt"),
                                   fetch=["window-%d.ppm" % n for n in shots])
    else:
        if sys.platform == "darwin":
            extra["SDL_VIDEODRIVER"] = "cocoa"  # GL needs a window (screentour.py)
        rc = gamecheck.run_here(exe, disc, d, pad, frames, dict(extra, GDL_SCREENLOG=log))
    if rc is None:
        return None, "%s: hung" % name
    if not os.path.exists(log):
        return None, "%s: no screen log (exit %s; %s)" % (name, rc, os.path.join(d, "gdl.log"))
    if rc != 0:
        return None, "%s: exit %s, not the frame limit (%s)" % (name, rc, os.path.join(d, "gdl.log"))
    why = screentour.tour_settings(d, name)
    if why:
        return None, why
    return log, None


def extra_checks(work, name, fails):
    """What a run shows outside the screen log."""
    d = os.path.join(work, name)
    if name == "movie":
        try:
            with open(os.path.join(d, "gdl.log"), encoding="utf-8", errors="replace") as f:
                text = f.read()
        except OSError:
            text = ""
        m = re.search(r"movie \S*midway\.wmv \w+ at [\d.]+ s after \d+ frames: (\d+) pictures shown", text)
        print("movie: %s" % (m.group(0) if m else "midway.wmv didn't play"))
        if not m or int(m.group(1)) < 30:
            fails.append("movie: midway.wmv didn't play (gdl.log)")
    if name == "four":
        lines = gamecheck.read_report(os.path.join(d, "gamecheck.txt"))
        try:
            with open(os.path.join(d, "gamecheck.txt"), encoding="utf-8", errors="replace") as f:
                hp = re.findall(r"hp ([-\d.]+),([-\d.]+),([-\d.]+),([-\d.]+)", f.read())
        except OSError:
            hp = []
        last = [float(x) for x in hp[-1]] if hp else []
        print("four: players' health at the end %s" % last)
        if not lines or len(last) != 4 or min(last) <= 0:
            fails.append("four: not all four players in play at the end (%s)" % os.path.join(d, "gamecheck.txt"))


def self_test():
    """fresh_before over the tour's runs with a stand-in device: emptied
    before boss and save, never after (the runs between save and
    startsaves once wiped the saves startsaves reads: #423), and never
    without a device that has fresh_saves."""
    fails = []

    class Dev:
        def fresh_saves(self):
            pass

    was = gamecheck.DEVICE
    try:
        gamecheck.DEVICE = Dev()
        del SAVED[:]
        got = [r[0] for r in RUNS if r[0] != "startsaves" and fresh_before(r[0])]
        if got != ["boss", "save"]:
            fails.append("emptied before %s, not boss and save" % got)
        del SAVED[:]
        if not fresh_before("save") or fresh_before("save"):
            fails.append("--only save twice: not emptied first, or emptied again")
        gamecheck.DEVICE = None
        del SAVED[:]
        if fresh_before("boss"):
            fails.append("emptied with no device")
    finally:
        gamecheck.DEVICE = was
        del SAVED[:]
    for f in fails:
        print("FAIL " + f)
    print("screentour_long self-test: " + ("FAIL" if fails else "PASS"))
    return 1 if fails else 0


def main():
    if "--self-test" in sys.argv[1:]:
        return self_test()
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe")
    ap.add_argument("--disc")
    ap.add_argument("--android", action="store_true", help="on the attached device or emulator (android.py)")
    ap.add_argument("--work", default=os.path.join(ROOT, "build", "screentour-long"))
    ap.add_argument("--against", help="another platform's --work (the PC's is the reference)")
    ap.add_argument("--only", choices=[r[0] for r in RUNS])
    ap.add_argument("--ext", action="store_true",
                    help="--android: the game works in its external files folder, read back with no run-as "
                    "(a release APK: rc_check.py)")
    ap.add_argument("--device", help="on another device instead (tools/scripts/devices.py: android:<serial>, "
                    "android-ext, ssh:<host>, switch:<console>)")
    a = ap.parse_args()
    if a.device:
        import devices
        devices.use(a.device)
        a.android = True  # every run through gamecheck.run_android, which hands it to the device
    gamecheck.ANDROID_EXT = a.ext
    if not a.android and not (a.exe and a.disc):
        ap.error("--exe and --disc, or --android")
    work = os.path.abspath(a.work)
    fails, logs = [], []
    for name, pad, frames, extra in RUNS:
        if a.only and name != a.only:
            continue
        if name == "startsaves":
            log = run_saves(None if a.android else os.path.abspath(a.exe), a.disc, work, fails)
            if log:
                saves_checks(work, log, a.against, fails)
            continue
        log, why = run(None if a.android else os.path.abspath(a.exe), a.disc, work, name, pad, frames, extra)
        if not log:
            fails.append(why)
            continue
        if name not in OWN:
            logs.append(log)
        entries = screentour.screens(log)
        checks = [c for c in CHECKS if c[0] == name]
        got = screentour.tour(entries, [c[1:5] for c in checks])
        for c in checks:
            frame = got.get(c[1])
            if frame is None:
                fails.append("%s: %s never came (see %s)" % (name, c[1], log))
                continue
            print("%s: %s at frame %d" % (name, c[1], frame))
            if c[5]:
                e = screentour.on_screen(entries, c[5])
                if not e or not screentour.holds(e, *c[2:5]):
                    fails.append("%s: frame %d, the %s's picture, isn't on that screen any more (the tour's "
                                 "timing moved: set its frame in CHECKS)" % (name, c[5], c[1]))
                else:
                    screentour.picture_check(work, None if name in OWN else a.against, name, c[1], c[5], fails)
        if name == "movie":
            screentour.picture_check(work, a.against, name, "midway.wmv", MOVIE_SHOT, fails)
        extra_checks(work, name, fails)
        if a.against and name not in OWN:
            other = os.path.join(a.against, name, "screen.txt")
            diff = screentour.first_difference(other, log) if os.path.exists(other) else "no %s" % other
            if diff:
                fails.append("%s: the screens differ from %s's: %s" % (name, a.against, diff))
            else:
                print("%s: the same screens as %s's" % (name, a.against))
    if logs and not a.only:
        h = hashlib.sha256()
        for log in logs:
            with open(log, "rb") as f:
                for line in f.read().decode("utf-8", "replace").splitlines():
                    h.update(screentour.same_everywhere(line).encode("utf-8") + b"\n")
        print("screen-tour-long %s" % h.hexdigest()[:32])
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
