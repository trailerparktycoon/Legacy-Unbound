"""Each player's own options in a LAN game (docs/netplay.md).

    python tools/scripts/personal_prefs_check.py --exe <gdl> --disc <disc> --work <folder>

Two sessions of two headless consoles with different options, at the same
time (about 10 s): in one the host's player changes the music volume, the
frame rate and the screen filter in Options, in the other the joiner's
player does. The changes must be in that console's files and nothing in
the other's, each file's difficulty must stay its own, and the state
hashes must be the same to the end.
"""
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import netports  # noqa: E402

FRAMES = 1275  # not a multiple of 30: a hash of the last frame can see the other console gone
# PREFS: effects, music, stereo, screen x and y, difficulty, compass, multiplayer mode
OPTIONS = {"host": (200, 180, 1, 0, 0, 1, 0, 0), "join": (40, 100, 1, 0, 0, 2, 1, 0)}
VIDEO = {"host": ("1", "linear"), "join": ("0", "nearest")}  # interpolate, filter


def pad_script():
    """The title's Options: Audio, the music volume held down, then the
    Graphics page's Frame Rate and Screen Filter stepped, and out."""
    lines = ["0 0 NONE"]

    def press(frame, button, hold=6):
        lines.extend(["%d 0 %s" % (frame, button), "%d 0 NONE" % (frame + hold)])
    press(200, "START")
    press(300, "DOWN")
    press(340, "A")
    press(400, "A")
    press(460, "LEFT", 40)
    press(560, "B")
    for i in range(4):
        press(620 + 40 * i, "DOWN")
    press(800, "A")
    press(860, "A")
    press(900, "UP")
    press(940, "UP")
    press(980, "A")
    press(1040, "B")
    return "\n".join(lines) + "\n"


def start(exe, disc, folder, who, port, run_id, plays):
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(os.path.join(folder, "user", "T"))
    with open(os.path.join(folder, "user", "T", "GameOptions.opt"), "wb") as f:
        f.write(struct.pack("<8i", *OPTIONS[who]))
    with open(os.path.join(folder, "gdl.ini"), "w", encoding="utf-8") as f:
        f.write("[settings]\nversion = 5\n\n[video]\ninterpolate = %s\nfilter = %s\n" % VIDEO[who])
    with open(os.path.join(folder, "pad.txt"), "w", encoding="utf-8") as f:
        f.write(pad_script() if plays else "0 0 NONE\n")
    env = dict(os.environ, GDL_HEADLESS="1", SDL_AUDIODRIVER="dummy", GDL_DISC_DIR=disc, GDL_STUBS="continue",
               GDL_USER_DIR=os.path.join(folder, "user"), GDL_CONFIG=os.path.join(folder, "gdl.ini"),
               GDL_FRAMES=str(FRAMES), GDL_LOG=os.path.join(folder, "gdl.log"), GDL_NET_PACE="0", GDL_NET=who,
               GDL_NET_PORT=str(port), GDL_NET_TEST_ID=run_id, GDL_PAD_SCRIPT=os.path.join(folder, "pad.txt"),
               GDL_STATEHASH=os.path.join(folder, "statehash.txt"))
    env.update({"GDL_NET_PLAYERS": "2", "GDL_NET_BIND": "127.0.0.1"} if who == "host" else
               {"GDL_NET_ADDRESS": "127.0.0.1:%d" % port})
    return subprocess.Popen([exe], cwd=folder, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                            creationflags=0x08000000 if os.name == "nt" else 0)


def settings(folder):
    with open(os.path.join(folder, "gdl.ini"), encoding="utf-8") as f:
        text = f.read()
    video = tuple(re.search(r"(?m)^%s = (\S+)" % k, text).group(1) for k in ("interpolate", "filter"))
    with open(os.path.join(folder, "user", "T", "GameOptions.opt"), "rb") as f:
        return struct.unpack("<8i", f.read()), video


def hashes(folder):
    with open(os.path.join(folder, "statehash.txt"), encoding="utf-8") as f:
        return dict(line.split()[:2] for line in f if line[:1].isdigit())


def check(session, player):
    """What is wrong with the session whose menus that player used."""
    fails = []
    for who in ("host", "join"):
        got, video = settings(os.path.join(session, who))
        print("%s's menu, %s: options %s -> %s, video %s -> %s" % (player, who, OPTIONS[who], got, VIDEO[who], video))
        if who != player:
            if (got, video) != (OPTIONS[who], VIDEO[who]):
                fails.append("%s's menu changed the %s's settings" % (player, who))
            continue
        if not got[1] < OPTIONS[who][1]:
            fails.append("the %s's music volume wasn't saved" % who)
        if got[:1] + got[2:] != OPTIONS[who][:1] + OPTIONS[who][2:]:
            fails.append("the %s's options its player didn't change are different" % who)
        if video[0] == VIDEO[who][0] or video[1] == VIDEO[who][1]:
            fails.append("the %s's video settings didn't both change" % who)
    h, j = hashes(os.path.join(session, "host")), hashes(os.path.join(session, "join"))
    same = set(h) & set(j)
    bad = sorted(int(f) for f in same if h[f] != j[f])
    if len(same) < FRAMES // 30 - 2 or bad:
        fails.append("%s's menu: %d state hashes compared, first difference at %s" % (
            player, len(same), bad[0] if bad else "none"))
    return fails


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--disc", required=True)
    ap.add_argument("--work", required=True)
    a = ap.parse_args()
    exe, disc, work = (os.path.abspath(p) for p in (a.exe, a.disc, a.work))
    base, run_id = netports.free_udp_base(4), netports.test_id()
    runs, fails = {}, []
    for i, player in enumerate(("host", "join")):
        for who in ("host", "join"):
            runs[player, who] = start(exe, disc, os.path.join(work, player + "-menu", who), who, base + 2 * i,
                                      "%s%d" % (run_id, i), who == player)
    for (player, who), p in runs.items():
        try:
            if p.wait(120) != 0:
                fails.append("%s's menu, %s: exit %d" % (player, who, p.returncode))
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait()
            fails.append("%s's menu, %s: still running after 120 s" % (player, who))
    if not fails:
        fails = check(os.path.join(work, "host-menu"), "host") + check(os.path.join(work, "join-menu"), "join")
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
