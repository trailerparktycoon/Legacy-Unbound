#!/usr/bin/env python3
"""0.9.9's player improvements, checked in the real game (docs/screen-tour.md
"The new-player and settings checks"). Each check fails on a build without its change.

    python3 tools/scripts/feature_check.py --exe <gdl> --disc <disc> [--work DIR] [--only NAME]
    python3 tools/scripts/feature_check.py --android [--work DIR]
    python3 tools/scripts/feature_check.py --device SPEC [--only controls]

controls  A new player (GDL_CONTROLS_SEEN=0) chooses Play on the start
          screen: the Controls page comes first and says what the buttons
          do. The menu's Controls item shows it again.
restart   Options > Graphics at the title: a new Frame Rate brings Restart
          now, which starts the game again. The page then shows the new
          Frame Rate, with no Restart now, and the run ends by itself. The
          same log and screen log go on in the second run.
stats     A save with stats bought for every class but one is loaded, that
          class, never played, is chosen, and the game saves: every bought
          stat must still be in the file. On this machine only (a save
          can't be put in a device's folder here).
who       Three consoles in a LAN game. The third goes quiet for 3 s, in
          play and on the select screen: the other two must say they wait
          for player 3. Then it leaves: both must show that player 3 left
          the game. On this machine only; dropin_check.py has the emulator's.

Results in --work (default build/feature-check). PASS, or every failure;
exits 0 or 1.
"""
import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import time

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
import gamecheck  # noqa: E402
import screentour  # noqa: E402
import ui_pages_check  # noqa: E402

CONTROLS_SCRIPT = "feature_controls_script.txt"
CONTROLS_WORDS = ("Quick attack. From a distance, throw or shoot.", "Block.",
                  "Use a potion. Hold to throw it, press twice for a shield.",
                  "Pause. The options are there too.")
PAGES = (("menu", ("Play", "Controls")), ("play", CONTROLS_WORDS), ("item", CONTROLS_WORDS))

RESTART_PADS = ("feature_restart_pad.txt", "feature_graphics_pad.txt")
RESTART_FRAMES = 900
RATE = re.compile(r"^Frame Rate +(\d+) fps$")
LINE = "Restart now"
AGAIN, STOP = "Restart now: the game starts again", "stop: frame limit"
AGAIN_SECS = 60

# The save the stats run loads: a class STATS_CLASS character, and stats
# bought for every class but STATS_NEW, the next one the select screen offers.
STATS_SLOT, STATS_CLASS, STATS_NEW = 0, 6, 7
P_SAVE = 0x2A74
STATS_OUT = 4
STATS_FRAMES = 1900
ATTS, ATTS_SIZE = 0x10, 0x18  # P_SAVE.atts[16]: exp, health, then the four bought stats

# In play in the Tower (frames 803 to 1392 of the host's pads), and in a
# run of its own on the select screen before it, where a frame waits
# elsewhere (gdl_net_wait_final; docs/netplay.md, "Who everyone is waiting
# for").
WHO_FRAMES, WHO_CUT, WHO_LEAVE = 1500, "1000:3000", 1250
WHO_SELECT_FRAMES, WHO_SELECT_CUT = 600, "440:3000"


def fresh(work, name):
    d = os.path.join(work, name)
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(os.path.join(d, "user"))
    return d


def read(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def window():
    """The real driver on a Mac, whose GL needs a window (screentour.py)."""
    return {"SDL_VIDEODRIVER": "cocoa"} if sys.platform == "darwin" else {}


# ---- controls ----

def controls_fails(words):
    """What page_words found against PAGES."""
    fails = []
    for page, want in PAGES:
        missing = [w for w in want if w not in words.get(page, set())]
        if missing:
            fails.append("controls: the %s page doesn't say %s" % (page, "; ".join(missing)))
    return fails


def controls(a, fails):
    d = fresh(a.work, "controls")
    script, log = os.path.join(SCR, CONTROLS_SCRIPT), os.path.join(d, "ui.txt")
    extra = {"GDL_CONTROLS_SEEN": "0", "GDL_START_WAVE": None}
    if a.away:
        gamecheck.run_android(d, "gamecheck_idle_pad.txt", 100,
                              dict(extra, GDL_START_SCREEN_SCRIPT=gamecheck.push(script), GDL_UI_TEXTLOG="ui.txt"),
                              fetch=["window-1.ppm", "window-2.ppm"])
    else:
        gamecheck.run_here(a.exe, a.disc, d, None, 100,
                           dict(extra, GDL_START_SCREEN_SCRIPT=script, GDL_UI_TEXTLOG=log, **window()))
    if not os.path.exists(log):
        fails.append("controls: no words from the start screen (%s)" % os.path.join(d, "gdl.log"))
        return
    got = controls_fails(ui_pages_check.page_words(log))
    fails += ["%s (%s)" % (f, log) for f in got]
    if not got:
        print("controls: shown before the first Play, and from the menu's Controls item")


# ---- restart ----

def runs_of(text):
    """A screen log's lines by run: a game that started again counts its
    frames from the start again."""
    out, last = [[]], -1
    for line in text.splitlines(True):
        m = re.match(r"frame (\d+) ", line)
        if m:
            if int(m.group(1)) < last:
                out.append([])
            last = int(m.group(1))
        out[-1].append(line)
    return ["".join(r) for r in out]


def rates(d, i, text):
    """[(Frame Rate, Restart now is there)] as the page showed them, each
    change once."""
    path = os.path.join(d, "screen-%d.txt" % (i + 1))
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    out = []
    for _, _, words in screentour.screens(path):
        rate = [m.group(1) for m in map(RATE.match, words) if m]
        if rate and (not out or out[-1] != (rate[0], LINE in words)):
            out.append((rate[0], LINE in words))
    return out


def came_back(log):
    """The game that started again ran to its frame limit."""
    return AGAIN in log and STOP in log.split(AGAIN)[-1]


def wait_again(path, secs):
    """Windows starts the game again as a process of its own, which goes on
    after the first one's exit: until its log says it is done, at most secs.
    What the log says by then is judged as anywhere else."""
    end = time.time() + secs
    log = read(path)
    while AGAIN in log and not came_back(log) and time.time() < end:
        time.sleep(0.2)
        log = read(path)
    return log


def restart_fails(d, screen, log):
    runs = runs_of(screen)
    first = rates(d, 0, runs[0])
    if not first:
        return ["restart: the first run never showed Options > Graphics"]
    old, new = first[0][0], first[-1][0]
    if first[0][1] or not first[-1][1] or old == new:
        return ["restart: a changed Frame Rate didn't bring %s (%s)" % (LINE, first)]
    if AGAIN not in log or len(runs) < 2:
        return ["restart: %s didn't start the game again" % LINE]
    again = rates(d, 1, runs[-1])
    fails = []
    if not again:
        fails.append("restart: the game that started again never showed Options > Graphics")
    elif again != [(new, False)]:
        fails.append("restart: after the restart the page shows %s, not %s fps without %s" % (again, new, LINE))
    if not came_back(log):
        fails.append("restart: the game that started again didn't run to its frame limit")
    if not fails:
        print("restart: Frame Rate %s to %s fps, %s, and the game started again with it" % (old, new, LINE))
    return fails


def restart(a, fails):
    d = fresh(a.work, "restart")
    # Neither variable set: the page's choice goes through gdl.ini, as a player's does.
    extra = {"GDL_START_WAVE": None, "GDL_INTERPOLATE": None}
    if a.away:
        rc = gamecheck.run_android(d, RESTART_PADS[0], RESTART_FRAMES,
                                   dict(extra, GDL_CONFIG="feature-check.ini", GDL_SCREENLOG="screen.txt",
                                        GDL_GFX_RESTART_TEST=gamecheck.push(os.path.join(SCR, RESTART_PADS[1]))))
    else:
        rc = gamecheck.run_here(a.exe, a.disc, d, RESTART_PADS[0], RESTART_FRAMES,
                                dict(extra, GDL_CONFIG=os.path.join(d, "gdl.ini"),
                                     GDL_SCREENLOG=os.path.join(d, "screen.txt"),
                                     GDL_GFX_RESTART_TEST=os.path.join(SCR, RESTART_PADS[1]), **window()))
    if rc != 0:
        fails.append("restart: %s (%s)" % ("hung" if rc is None else "exit %s" % rc, os.path.join(d, "gdl.log")))
        return
    log = wait_again(os.path.join(d, "gdl.log"), 0 if a.away else AGAIN_SECS)
    fails += ["%s (%s)" % (f, d) for f in restart_fails(d, read(os.path.join(d, "screen.txt")), log)]


# ---- stats ----

def bought(body):
    """{class: its four bought stats} of a P_SAVE."""
    return {c: struct.unpack_from("<4f", body, ATTS + c * ATTS_SIZE + 8) for c in range(16)}


def stats_save(user):
    """A save in slot STATS_SLOT of user, as XBOX_SaveGauntletPlayer writes
    one (src/platform/xdk/xapi/savestore.c): Game.xsv is the SHA-1 of the
    P_SAVE record, then the record (the decomp's shared/player.h), and
    SaveMeta.xbx the slot's name. Its bought stats."""
    body = bytearray(P_SAVE)
    body[0:2] = b"CI"
    struct.pack_into("<h", body, 0x8, STATS_CLASS)  # last_alttype
    struct.pack_into("<H", body, 0xE, 16)           # leveltot
    struct.pack_into("<if", body, ATTS + STATS_CLASS * ATTS_SIZE, 153, 500.0)
    for c in range(16):
        if c != STATS_NEW:
            struct.pack_into("<4f", body, ATTS + c * ATTS_SIZE + 8, *(10.0 + c + i * 20 for i in range(4)))
    path = save_path(user, STATS_SLOT)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(hashlib.sha1(bytes(body)).digest() + bytes(body))
    with open(os.path.join(os.path.dirname(path), "SaveMeta.xbx"), "wb") as f:
        f.write("\ufeffName=CI\r\n".encode("utf-16-le"))
    return bought(body)


def save_path(user, slot):
    return os.path.join(user, "U", "0000000000%02X" % ord(str(slot)), "Game.xsv")


def stats_fails(before, body):
    cls = struct.unpack_from("<h", body, 8)[0]
    if cls != STATS_NEW:
        return ["stats: the game saved class %d, not the new one, %d" % (cls, STATS_NEW)]
    after = bought(body)
    lost = [c for c in range(16) if c != STATS_NEW and after[c] != before[c]]
    if lost:
        return ["stats: choosing a class never played changed what classes %s had bought" % ", ".join(map(str, lost))]
    print("stats: 15 classes keep what they bought when a new one is chosen")
    return []


def stats(a, fails):
    d = fresh(a.work, "stats")
    before = stats_save(os.path.join(d, "user"))
    rc = gamecheck.run_here(a.exe, a.disc, d, "feature_stats_pad.txt", STATS_FRAMES,
                            {"GDL_START_WAVE": None, "GDL_SCREENLOG": os.path.join(d, "screen.txt"),
                             "GDL_GAMECHECK_SAVE": "%d:%d" % (STATS_FRAMES - 10, STATS_OUT)})
    try:
        with open(save_path(os.path.join(d, "user"), STATS_OUT), "rb") as f:
            body = f.read()[20:]
    except OSError:
        body = b""
    if rc != 0 or len(body) != P_SAVE:
        fails.append("stats: exit %s, %s (%s)" % (rc, "saved" if body else "nothing saved", d))
        return
    fails += ["%s (%s)" % (f, d) for f in stats_fails(before, body)]


# ---- who ----

def shown_in_play(log):
    """What the console showed of who left or came, without a player who left
    because the run was over there: a console may reach its frame limit just
    before the others, and the host's place then goes to joiner 1."""
    over = {m.group(1) for m in re.finditer(r"player (\d) (?:left: .*\(|dropped out \(|is out )from frame (\d+)", log)
            if int(m.group(2)) >= WHO_FRAMES - 10}
    return [s for s in re.findall(r"gdl: net: shown: (.*)", log)
            if s not in ["player %s left the game" % p for p in over]]


def who_fails(logs):
    fails = []
    for role in ("host", "join1"):
        log = logs[role]
        if not waited(log):
            fails.append("who: %s never said it waited for player 3" % role)
        shown = shown_in_play(log)
        if shown != ["player 3 left the game"]:
            fails.append("who: %s showed %s, not that player 3 left the game" % (role, shown or "nothing"))
        if "stop: frame limit" not in log:
            fails.append("who: %s didn't play on to its frame limit" % role)
    if not fails:
        print("who: both consoles waited for player 3 by name, then said it left the game")
    return fails


def waited(log):
    return re.search(r"frame \d+: waiting for player 3\b", log) is not None


def who_run(a, run, frames, third):
    """The host's and joiner 1's logs of a game with third's settings for
    player 3, and their folder."""
    out = os.path.join(ROOT, "scratch", "runs", run)
    p = subprocess.run([sys.executable, os.path.join(SCR, "netrun.py"), run, "--joiners", "2", "--frames",
                        str(frames), "--no-ref", "--timeout", "200", "--exe", a.exe, "--disc", a.disc,
                        "--join2-extra", third], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "netrun.txt"), "w", encoding="utf-8") as f:
        f.write(p.stdout)
    return {r: read(os.path.join(out, r, "gdl.log")) for r in ("host", "join1")}, out


def who(a, fails):
    logs, out = who_run(a, "ci-who", WHO_FRAMES, "GDL_NET_CUT=%s,GDL_NET_LEAVE_AT=%d" % (WHO_CUT, WHO_LEAVE))
    fails += ["%s (%s)" % (f, out) for f in who_fails(logs)]
    logs, out = who_run(a, "ci-who-select", WHO_SELECT_FRAMES, "GDL_NET_CUT=" + WHO_SELECT_CUT)
    for role, log in logs.items():
        if not waited(log):
            fails.append("who: on the select screen %s never said it waited for player 3 (%s)" % (role, out))


CHECKS = (("controls", controls), ("restart", restart), ("stats", stats), ("who", who))
AWAY = ("controls", "restart")  # what runs on a device or the emulator


def self_test():
    """The checks' own reading, each on what a build without its change leaves."""
    import tempfile
    import threading
    d = tempfile.mkdtemp(prefix="gdl-feature-")
    try:
        ok = {p: set(w) for p, w in PAGES}
        assert not controls_fails(ok)
        assert len(controls_fails({"menu": {"Play"}})) == 3
        page = 'frame %d text 1 "Graphics" "Frame Rate  %d fps"%s\n'
        first = 'frame 5 screen 0x8009\n' + page % (570, 60, "") + page % (641, 30, ' "Restart now"')
        log = "x\ngdl: graphics: Restart now: the game starts again\n%s"
        end = log % "gdl: stop: frame limit\n"
        good = first + 'frame 5 screen 0x8009\n' + page % (570, 30, "")
        assert not restart_fails(d, good, end)
        assert restart_fails(d, first.replace(' "Restart now"', ""), "")
        assert restart_fails(d, first, "gdl: stop: frame limit")
        assert restart_fails(d, good, log % "")
        assert restart_fails(d, first + 'frame 5 screen 0x8009\n' + page % (570, 60, ""), end)
        # A game that comes back late is waited for; one that never does fails.
        late = os.path.join(d, "late.log")
        with open(late, "w") as f:
            f.write(STOP + "\n" + log % "")
        t0 = time.time()
        assert restart_fails(d, good, wait_again(late, 1)) and time.time() - t0 >= 1

        def back():
            with open(late, "a") as f:
                f.write(STOP + "\n")
        comes = threading.Timer(0.5, back)
        comes.start()
        assert not restart_fails(d, good, wait_again(late, 20))
        comes.join()
        with open(late, "w") as f:
            f.write(STOP + "\n")
        t0 = time.time()
        assert restart_fails(d, first, wait_again(late, 20)) and time.time() - t0 < 5  # no restart: no wait
        before = stats_save(d)
        with open(save_path(d, STATS_SLOT), "rb") as f:
            body = bytearray(f.read()[20:])
        assert stats_fails(before, body)  # still the old class
        struct.pack_into("<h", body, 8, STATS_NEW)
        assert not stats_fails(before, body)
        struct.pack_into("<4f", body, ATTS + 2 * ATTS_SIZE + 8, 0, 0, 0, 0)
        assert "classes 2 had" in stats_fails(before, body)[0]
        log = "frame 460: waiting for player 3\ngdl: net: shown: player 3 left the game\ngdl: stop: frame limit\n"
        assert not who_fails({"host": log, "join1": log})
        assert len(who_fails({"host": log, "join1": log.replace("player 3\n", "the host\n", 1)})) == 1
        assert len(who_fails({"host": log.replace("left", "lost"), "join1": log})) == 1
        # Player 2 at its frame limit first is no fault; gone before it is.
        gone = log + "player 2 left: the player left (from frame %d on)\ngdl: net: shown: player 2 left the game\n"
        assert not who_fails({"host": gone % (WHO_FRAMES + 2), "join1": log})
        assert len(who_fails({"host": gone % (WHO_FRAMES - 100), "join1": log})) == 1
        # Nor the host, whose place joiner 1 takes for its last frames.
        gone = log + "term 1: player 1 is out from frame %d\ngdl: net: shown: player 1 left the game\n"
        assert not who_fails({"host": log, "join1": gone % (WHO_FRAMES - 1)})
        assert len(who_fails({"host": log, "join1": gone % (WHO_FRAMES - 100)})) == 1
    finally:
        shutil.rmtree(d, ignore_errors=True)
    print("feature_check self-test: PASS")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe")
    ap.add_argument("--disc")
    ap.add_argument("--work", default=os.path.join(ROOT, "build", "feature-check"))
    ap.add_argument("--android", action="store_true", help="on the attached emulator or device")
    ap.add_argument("--device", help="on another device (tools/scripts/devices.py)")
    ap.add_argument("--only", action="append", choices=[n for n, _ in CHECKS])
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    a.away = bool(a.android or a.device)
    if a.device:
        import devices
        gamecheck.DEVICE = devices.from_spec(a.device)
    elif not a.android and not (a.exe and a.disc):
        ap.error("--exe and --disc, --android or --device")
    a.work, fails = os.path.abspath(a.work), []
    if a.exe:
        a.exe = os.path.abspath(a.exe)
    for name, check in CHECKS:
        if (not a.only or name in a.only) and (not a.away or name in AWAY):
            check(a, fails)
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
