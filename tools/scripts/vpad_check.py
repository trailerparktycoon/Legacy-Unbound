#!/usr/bin/env python3
"""Live input checked headless (docs/pc-settings.md, "Testing controllers
headless"): GDL_VPAD's virtual controllers and keyboard against a pad
script of the same presses.

    python3 tools/scripts/vpad_check.py --exe build/mac/gdl --disc <disc> [--work DIR]

From four_players_pad.txt (the title, a new game, four players joining in
the Tower, walking and attacking in A1), headless on the fixed clock:

  pads:   the pad script as is, then the same presses on four virtual
          controllers (pad 1 a Switch Pro Controller), which go through
          SDL's hot-plug events and the bindings: the state hashes MATCH;
  remap:  gdl.ini's [controller] with a and x swapped (as the launcher's
          Controls page writes it) and x pressed for a: MATCH the pad run;
  keys:   player 1 on the keyboard (SDL's key names, with [keyboard]
          a = Space), the others on virtual pads: MATCH the pad script with
          player 1's half tilts made full (a key is a full tilt);
  plug:   pad 2 unplugged and plugged in again mid-game: the game sees it go
          and come back on the same port;
  rumble: with GDL_BOT fighting, the game's rumble reaches the virtual
          pads (SDL_GameControllerRumble), in range, and stops again.

Prints PASS or the first failure, and exits 0 or 1.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCR = os.path.join(ROOT, "tools", "scripts")
PAD = os.path.join(SCR, "four_players_pad.txt")
FRAMES = 3700

# Pad script names -> SDL game controller names (by Xbox position).
BUTTONS = {"UP": "dpup", "DOWN": "dpdown", "LEFT": "dpleft", "RIGHT": "dpright", "START": "start",
           "BACK": "back", "LTHUMB": "leftstick", "RTHUMB": "rightstick", "A": "a", "B": "b", "X": "x",
           "Y": "y", "BLACK": "rightshoulder", "WHITE": "leftshoulder"}
TRIGGERS = {"LT": "lefttrigger", "RT": "righttrigger"}
# Player 1's default keys (docs/pc-settings.md, "Controls"), a on Space.
KEYS = {"UP": "T", "DOWN": "G", "LEFT": "F", "RIGHT": "H", "START": "Return", "BACK": "Backspace",
        "LTHUMB": "1", "RTHUMB": "2", "A": "Space", "B": "X", "X": "C", "Y": "V", "BLACK": "S",
        "WHITE": "A", "LT": "Q", "RT": "E"}
STICK_KEYS = {("LX", 1): "Right", ("LX", -1): "Left", ("LY", 1): "Up", ("LY", -1): "Down",
              ("RX", 1): "L", ("RX", -1): "J", ("RY", 1): "I", ("RY", -1): "K"}


class Fail(Exception):
    pass


def read_pad(path):
    """[(frame, port, [tokens])] with relative frames resolved."""
    out, last = [], 0
    for line in open(path, encoding="utf-8"):
        line = line.split("#")[0].split()
        if len(line) < 3:
            continue
        f = last + int(line[0][1:]) if line[0].startswith("+") else int(line[0])
        last = f
        out.append((f, int(line[1]), [t for t in line[2:] if t != "NONE"]))
    return sorted(out, key=lambda x: (x[0], x[1]))


def write_pad(lines, path):
    with open(path, "w") as f:
        for fr, port, toks in lines:
            f.write("%d %d %s\n" % (fr, port, " ".join(toks) or "NONE"))


def norm(lines, full_port=None):
    """XInput's Y from a controller is never -32768 (SDL's -32768 down is
    flipped to 32767 up, and 32767 down only reaches -32767); on full_port,
    every tilt is full, as a key gives."""
    out = []
    for fr, port, toks in lines:
        t2 = []
        for t in toks:
            m = re.fullmatch(r"([LR][XY])=(-?\d+)", t)
            if m:
                v = int(m.group(2))
                if port == full_port and v:
                    v = 32767 if v > 0 else -32768
                if m.group(1)[1] == "Y" and v == -32768:
                    v = -32767 if port != full_port else v
                t = "%s=%d" % (m.group(1), v)
            t2.append(t)
        out.append((fr, port, t2))
    return out


def vpad_tokens(toks, swap=False):
    out = []
    for t in toks:
        m = re.fullmatch(r"([LR])([XY])=(-?\d+)", t)
        if m:
            v = int(m.group(3))
            axis = ("left" if m.group(1) == "L" else "right") + m.group(2).lower()
            if m.group(2) == "Y":
                v = -v  # SDL's Y points down
            out.append("%s=%d" % (axis, max(-32768, min(32767, v))))
        elif t in TRIGGERS:
            out.append(TRIGGERS[t] + "=32767")
        else:
            b = BUTTONS[t]
            if swap and b in ("a", "x"):
                b = "x" if b == "a" else "a"
            out.append(b)
    return out or ["NONE"]


def key_tokens(toks):
    out = []
    for t in toks:
        m = re.fullmatch(r"([LR][XY])=(-?\d+)", t)
        if m:
            v = int(m.group(2))
            if v:
                out.append(STICK_KEYS[(m.group(1), 1 if v > 0 else -1)])
        else:
            out.append(KEYS[t])
    return out or ["NONE"]


def write_vpad(lines, path, swap=False, keys_port=None, plug=None):
    # All four, in order, so pad n is port n (the first pad plugged in
    # takes port 0, which the keyboard shares; with the keys it stays idle).
    rows = [(0, "plug %d xbox" % p) if p != 1 else (0, "plug 1 switch") for p in range(4)]
    for fr, port, toks in lines:
        if port == keys_port:
            rows.append((fr, "key " + " ".join(key_tokens(toks))))
        else:
            rows.append((fr, "pad %d %s" % (port, " ".join(vpad_tokens(toks, swap)))))
    rows += plug or []
    rows.sort(key=lambda r: r[0])
    with open(path, "w") as f:
        for fr, what in rows:
            f.write("%d %s\n" % (fr, what))


def run(a, name, env_extra):
    d = os.path.join(a.work, name)
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(os.path.join(d, "user"))
    env = dict(os.environ, GDL_HEADLESS="1", SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="offscreen",
               GDL_DISC_DIR=a.disc, GDL_FIXED_CLOCK="1", GDL_USER_DIR=os.path.join(d, "user"),
               GDL_STUBS="continue", GDL_STATEHASH=os.path.join(d, "statehash.txt"), GDL_FRAMES=str(FRAMES),
               GDL_LOG=os.path.join(d, "gdl.log"), GDL_START_WAVE="0x100", GDL_PAD_RECORD=os.path.join(d, "rec.txt"),
               GDL_WATCHDOG="30")
    for k in ("GDL_PAD_SCRIPT", "GDL_VPAD", "GDL_CONFIG"):
        env.pop(k, None)
    env.update(env_extra)
    p = subprocess.run([a.exe], cwd=d, env=env, timeout=600)
    log = open(os.path.join(d, "gdl.log"), encoding="utf-8", errors="replace").read()
    if p.returncode != 0:
        raise Fail("%s: gdl exit %d (%s)" % (name, p.returncode, os.path.join(d, "gdl.log")))
    print("ok      %s ran %d frames" % (name, FRAMES), flush=True)
    return d, log


def same(a, x, y, what):
    r = subprocess.run([sys.executable, os.path.join(SCR, "statehash_diff.py"), os.path.join(x, "statehash.txt"),
                        os.path.join(y, "statehash.txt")], capture_output=True, text=True)
    if r.returncode != 0:
        raise Fail("%s: %s" % (what, r.stdout.strip().splitlines()[-1] if r.stdout.strip() else r.stderr))
    print("ok      %s: the state hashes MATCH" % what, flush=True)


def check(cond, what):
    if not cond:
        raise Fail(what)
    print("ok      " + what, flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--disc", required=True)
    ap.add_argument("--work", default=os.path.join(ROOT, "scratch", "vpad-check"))
    a = ap.parse_args()
    a.exe, a.work = os.path.abspath(a.exe), os.path.abspath(a.work)
    os.makedirs(a.work, exist_ok=True)
    try:
        pads = norm(read_pad(PAD))
        write_pad(pads, os.path.join(a.work, "pads.txt"))
        base, _ = run(a, "script", {"GDL_PAD_SCRIPT": os.path.join(a.work, "pads.txt")})

        write_vpad(pads, os.path.join(a.work, "vpad.txt"))
        d, log = run(a, "vpad", {"GDL_VPAD": os.path.join(a.work, "vpad.txt")})
        check(len(re.findall(r"vpad: pad \d plugged in", log)) == 4 and "Switch pad" in log,
              "vpad: four virtual pads (one a Switch Pro Controller) plugged in")
        same(a, base, d, "virtual pads against the pad script")
        rumbles = [(int(x), int(y)) for x, y in re.findall(r"vpad: pad \d rumble (\d+) (\d+)", log)]

        ini = os.path.join(a.work, "remap.ini")
        with open(ini, "w") as f:
            f.write("[controller]\na = x\nx = a\n")
        write_vpad(pads, os.path.join(a.work, "vpad-remap.txt"), swap=True)
        d, log = run(a, "remap", {"GDL_VPAD": os.path.join(a.work, "vpad-remap.txt"), "GDL_CONFIG": ini})
        same(a, base, d, "a and x swapped in gdl.ini, x pressed for a")

        keypads = norm(read_pad(PAD), full_port=0)
        write_pad(keypads, os.path.join(a.work, "pads-keys.txt"))
        kbase, _ = run(a, "script-keys", {"GDL_PAD_SCRIPT": os.path.join(a.work, "pads-keys.txt")})
        ini = os.path.join(a.work, "keys.ini")
        with open(ini, "w") as f:
            f.write("[keyboard]\na = Space\n")
        write_vpad(pads, os.path.join(a.work, "vpad-keys.txt"), keys_port=0)
        d, log = run(a, "keys", {"GDL_VPAD": os.path.join(a.work, "vpad-keys.txt"), "GDL_CONFIG": ini})
        same(a, kbase, d, "player 1 on the keyboard (a on Space), the rest on virtual pads")

        # Pad 2 (joined at 2,750) unplugged in A1 and back: its port goes
        # quiet, then reads again.
        write_vpad(pads, os.path.join(a.work, "vpad-plug.txt"),
                   plug=[(3600, "unplug 2"), (3640, "plug 2 xbox"), (3660, "pad 2 a"), (3670, "pad 2 NONE")])
        d, log = run(a, "plug", {"GDL_VPAD": os.path.join(a.work, "vpad-plug.txt")})
        check("pad 2 unplugged at frame 3600" in log and re.search(r"pad 2 plugged in .* at frame 3640", log),
              "plug: pad 2 unplugged and plugged in again")
        rec = [ln.split() for ln in open(os.path.join(d, "rec.txt")) if not ln.startswith("#")]
        after = [r for r in rec if r[1] == "2" and int(r[0]) >= 3660]
        check(after and after[0][2:] == ["A"], "plug: the game reads pad 2 on port 2 again (A at frame %s)"
              % (after[0][0] if after else "-"))
        rumbles += [(int(x), int(y)) for x, y in re.findall(r"vpad: pad \d rumble (\d+) (\d+)", log)]
        # The route above never gets a player hit; the bot's fight does.
        d, log = run(a, "rumble", {"GDL_VPAD": os.path.join(a.work, "vpad.txt"), "GDL_BOT": "0123"})
        rumbles += [(int(x), int(y)) for x, y in re.findall(r"vpad: pad \d rumble (\d+) (\d+)", log)]

        check(rumbles and all(0 <= x <= 65535 and 0 <= y <= 65535 for x, y in rumbles) and
              any(x or y for x, y in rumbles) and rumbles[-1] == (0, 0),
              "rumble: %d changes sent to the virtual pads, in range, some on (%s)" %
              (len(rumbles), ", ".join("%d/%d" % r for r in rumbles[:4])))
    except Fail as e:
        print("FAIL    " + str(e), flush=True)
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
