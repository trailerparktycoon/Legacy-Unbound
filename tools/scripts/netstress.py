#!/usr/bin/env python3
"""Netplay stress test: seeded LAN sessions and rollback simulator runs,
looking for desyncs (docs/netplay.md, "Stress test").

Every trial comes from one integer seed: the kind (a LAN session of 2-4
pc64 consoles, or one process with the rollback simulator), the player
count, the level, the frame count, each link's network (badnet.py: delay,
jitter, loss, duplicates, reordering), each console's rollback window, and
each player's seeded pad script. The consoles' final state hashes (the
last GDL_STATEHASH line for each frame) are compared with each other and
with a one-console reference of the same pads; a split is saved with
everything needed to run it again and triaged (smaller conditions, to find
the least one that still splits).

    python tools/scripts/netstress.py --seed 17            # one trial, again
    python tools/scripts/netstress.py --smoke              # 3 fixed seeds, a couple of minutes
    python tools/scripts/netstress.py --trials 200 --first 1000 --hours 2
    python tools/scripts/netstress.py --trials 40 --first 5000 --control   # no network sim at all

Output: scratch/netstress/<seed>/ for each split (trial.json, repro.md,
pads, logs, hashes, triage/), and scratch/netstress/results.jsonl, a line
per trial. Trials that match leave only their line.
"""
import argparse
import json
import os
import random
import re
import shutil
import subprocess
import sys
import threading
import time

WT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCR = os.path.join(WT, "tools", "scripts")
sys.path.insert(0, SCR)
import netports  # noqa: E402

# No console window for any child, and below normal priority: other
# threads' CI runs share the PC.
NOWIN = 0x08000000 if os.name == "nt" else 0
BELOW = 0x00004000 if os.name == "nt" else 0

# Ports for these runs only: netrun.py and lobbyrun.py (and so ci.py) pick
# theirs in 20000-59999 (netports.free_udp_base's defaults).
PORT_LO, PORT_HI = 60000, 64900

# Wave codes (GDL_START_WAVE): the world in the high byte (A=1 .. K=11,
# 12 the secret levels), the level from 0 in the low byte.
COUNTS = (("A", 6), ("B", 6), ("C", 5), ("D", 5), ("E", 2), ("F", 2), ("G", 5), ("H", 4), ("I", 5),
          ("J", 6), ("K", 5))
LEVELS = [("%s%d" % (w, i + 1), ((n + 1) << 8) | i) for n, (w, c) in enumerate(COUNTS) for i in range(c)]
LEVELS += [("S%d" % (i + 1), (12 << 8) | i) for i in range(9)]

# The route into a level (four_players_a1_pad.txt's, with GDL_START_WAVE):
# port 0 through the title, a new game and a one-letter name; ports 1-3
# press START on the name screen 24 frames apart and take the same steps.
# Every player is in the level by frame ~800; seeded play starts at PLAY0.
PLAY0 = 900
ROUTE0 = [(0, "NONE"), (200, "START"), (260, "NONE"), (300, "A"), (360, "NONE"), (400, "A"), (460, "NONE"),
          (620, "UP"), (626, "NONE"), (646, "RIGHT"), (652, "NONE"), (672, "A"), (678, "NONE")]
ROUTE_JOIN = [(0, "START"), (6, "NONE"), (80, "A"), (86, "NONE")]  # from 410 + 24 * (port - 1)
ROUTE_NAME = [(620, "UP"), (626, "NONE"), (646, "RIGHT"), (652, "NONE"), (672, "A"), (678, "NONE")]
SELECT = 758  # A on the character select (after LEFTs for another class), then the opening text

STICKS = [(0, 32767), (32767, 0), (0, -32768), (-32768, 0), (23170, 23170), (-23170, 23170),
          (23170, -23170), (-23170, -23170)]
# A attacks, Y is magic, B blocks, A+B the turbo attack (docs/bot.md); X,
# BLACK, WHITE and the triggers for the rest (items, the camera).
BUTTONS = [("NONE", 30), ("A", 26), ("Y", 7), ("B", 5), ("A B", 5), ("X", 6), ("BLACK", 3), ("WHITE", 3),
           ("RT", 3), ("LT", 2)]


def wpick(rng, table):
    t = rng.uniform(0, sum(w for _, w in table))
    for v, w in table:
        t -= w
        if t <= 0:
            return v
    return table[-1][0]


def player_pad(rng, port, end):
    """One player's lines (frame, items) for its own port: the route in,
    then seeded play to `end`, biased to keep moving."""
    out = []
    if port == 0:
        out += ROUTE0
    else:
        base = 410 + 24 * (port - 1)
        out += [(base + f, b) for f, b in ROUTE_JOIN]
        out += ROUTE_NAME
    f = SELECT - 50
    for _ in range(rng.randrange(4)):  # another class
        out += [(f, "LEFT"), (f + 6, "NONE")]
        f += 14
    for k in range(3):  # the character, then the opening text and a hint
        out += [(SELECT + 66 * k, "A"), (SELECT + 66 * k + 6, "NONE")]
    # Port 0 dismisses the opening text (its A at 890); the others may start
    # while it is still up: frames round a message box's end are where
    # predictions went wrong before (the G3 jitter split at frame 911).
    # A quarter of the players are frantic: a new pad every 2-8 frames, as
    # tools/scripts/rollback_psys_g3_pad.txt's remote players (every 5).
    short = 0.9 if rng.random() < 0.25 else 0.35
    f = PLAY0 + rng.randrange(40) if port == 0 else PLAY0 - 60 + rng.randrange(100)
    while f < end:
        r = rng.random()
        if r < 0.015:
            # The pause menu: START, a look round it, out again.
            hold = rng.randrange(20, 90)
            out += [(f, "START"), (f + 5, "NONE")]
            g = f + 5 + rng.randrange(5, 20)
            if rng.random() < 0.5 and g + 10 < f + hold:
                out += [(g, rng.choice(["UP", "DOWN"])), (g + 5, "NONE")]
            # B closes the menu (START there doesn't); twice, in case the
            # first only left a sub-page. In play B blocks.
            out += [(f + hold, "B"), (f + hold + 5, "NONE"), (f + hold + 20, "B"), (f + hold + 25, "NONE")]
            f += hold + 26 + rng.randrange(10)
            continue
        if r < 0.025:
            out += [(f, "BACK"), (f + 5, "NONE")]
            f += 6 + rng.randrange(20)
            continue
        stick = rng.choice(STICKS) if rng.random() < 0.88 else (0, 0)
        if rng.random() < 0.2:
            stick = (stick[0] // 2, stick[1] // 2)
        st = ([] if not stick[0] else ["LX=%d" % stick[0]]) + ([] if not stick[1] else ["LY=%d" % stick[1]])
        btn = wpick(rng, BUTTONS)
        # Short holds too: pads that change every few frames are what
        # predictions get wrong.
        hold = rng.randrange(2, 9) if rng.random() < short else rng.randrange(8, 80)
        if btn == "NONE":
            out.append((f, " ".join(st) or "NONE"))
        else:
            tap = min(hold, rng.randrange(2, 12)) if rng.random() < 0.7 else hold
            out.append((f, " ".join(btn.split() + st)))
            if tap < hold:
                out.append((f + tap, " ".join(st) or "NONE"))
        f += hold
    out.append((end, "NONE"))
    return out


def write_script(path, lines, port, header):
    lines = sorted(lines, key=lambda x: x[0])
    with open(path, "w", newline="\n") as fh:
        fh.write("# %s\n" % header)
        for f, items in lines:
            fh.write("%d %d %s\n" % (f, port, items))


def trial_params(seed, kind=None, control=False):
    """Everything about a trial, from its seed."""
    rng = random.Random(seed * 2654435761 % (1 << 32))
    if kind is None:
        kind = "lan" if control or rng.random() < 0.7 else "sim"
    players = rng.choice((2, 3, 4))
    level, wave = rng.choice(LEVELS)
    play = rng.randrange(1500, 3001)
    p = {"seed": seed, "kind": kind, "players": players, "level": level, "wave": "0x%x" % wave,
         "frames": PLAY0 + play, "no_damage": int(rng.random() < 0.75), "pad_seed": rng.getrandbits(31)}
    if kind == "sim":
        p["sim_latency"] = rng.randrange(1, 7)
        p["sim_jitter"] = 0 if rng.random() < 0.3 else rng.randrange(1, 4)
        p["window"] = rng.choice((2, 4, 4))
        return p
    p["control"] = bool(control)
    p["pace"] = int(rng.random() < 0.3)
    # The delay fixed after the start (GDL_NET_RAISE=0), so the one-console
    # reference (one delay for the whole run) still holds; a fifth of the
    # trials let the host raise it, compared between consoles only.
    p["raise"] = int(rng.random() < 0.2)
    # Each console's window (the session runs the smallest: a Switch's 2
    # among PCs' 4).
    p["windows"] = [rng.choice((2, 4, 4)) for _ in range(players)]
    links = []
    for _ in range(players - 1):
        if control:
            links.append(None)
            continue
        ln = {"delay": round(rng.uniform(0, 80), 1)}
        ln["jitter"] = 0.0 if rng.random() < 0.4 else round(rng.uniform(1, min(30, 5 + ln["delay"])), 1)
        ln["loss"] = 0.0 if rng.random() < 0.5 else round(rng.uniform(0.2, 5), 1)
        ln["dup"] = 0.0 if rng.random() < 0.7 else round(rng.uniform(0.2, 3), 1)
        ln["reorder"] = 0.0 if rng.random() < 0.7 else round(rng.uniform(0.5, 5), 1)
        ln["wifi"] = rng.random() < 0.1
        links.append(ln)
    p["links"] = links
    # Drawn after the rest, so the seeds before the mesh keep their trials.
    # The mesh (protocol 4): joiners send their own pads to each other; off
    # in a fifth of the trials (GDL_NET_MESH=0). Each joiner pair's link
    # through meshnet.py: conditions of its own, or blocked (the pair can't
    # reach each other and lives on the host's merged pads).
    p["mesh"] = int(rng.random() >= 0.2)
    pairs = {}
    for i in range(1, players):
        for j in range(i + 1, players):
            r = rng.random()
            if control:
                pairs["%d%d" % (i, j)] = None
            elif r < 0.15:
                pairs["%d%d" % (i, j)] = "block"
            else:
                pairs["%d%d" % (i, j)] = {
                    "delay": round(rng.uniform(0, 60), 1),
                    "jitter": 0.0 if rng.random() < 0.4 else round(rng.uniform(1, 20), 1),
                    "loss": 0.0 if rng.random() < 0.5 else round(rng.uniform(0.2, 5), 1),
                    "dup": 0.0 if rng.random() < 0.7 else round(rng.uniform(0.2, 3), 1),
                    "reorder": 0.0 if rng.random() < 0.7 else round(rng.uniform(0.5, 5), 1)}
    p["pairs"] = pairs
    # Events mid-game, in a third of the trials: a console leaves (BACK and
    # START held: GDL_NET_LEAVE_AT) or goes silent for a while
    # (GDL_NET_CUT), short blips and past the 3 s a host migration waits
    # for; a second one in some 3-4 player trials.
    events = []
    if rng.random() < 0.35:
        for _ in range(2 if players > 2 and rng.random() < 0.3 else 1):
            who = 0 if rng.random() < 0.5 else rng.randrange(1, players)
            what = rng.choice(("leave", "cut", "cut"))
            at = rng.randrange(PLAY0 + 200, max(PLAY0 + 300, p["frames"] - 500))
            ev = {"who": who, "what": what, "at": at}
            if what == "cut":
                ev["ms"] = rng.choice((rng.randrange(200, 1800), rng.randrange(2000, 2900),
                                       rng.randrange(3100, 8000)))
            events.append(ev)
    p["events"] = events
    # Online through a local gdl-relay (docs/online.md) in a fifth of the
    # trials: each console's link to the server through badnet.py, and each
    # console's path to the others: punched (direct), relayed only
    # (GDL_NET_RELAY_ONLY=1), or punches that never get through
    # (GDL_NET_DROP_PUNCH=1: the 3 s fallback to the server; for joiner
    # pairs, no peer pads). Mixed when consoles differ.
    p["online"] = int(not control and rng.random() < 0.2)
    if p["online"]:
        ln = {"delay": round(rng.uniform(0, 40), 1)}
        ln["jitter"] = 0.0 if rng.random() < 0.4 else round(rng.uniform(1, 15), 1)
        ln["loss"] = 0.0 if rng.random() < 0.5 else round(rng.uniform(0.2, 3), 1)
        ln.update(dup=0.0, reorder=0.0, wifi=False)
        p["host_link"] = ln
        p["paths"] = [rng.choice(("direct", "direct", "direct", "relay", "droppunch")) for _ in range(players)]
    if control:
        return p
    # Host migration (protocol 5, docs/netplay.md "Host migration"): the
    # host quits with BACK and START held (its pad script), or, in 3-4
    # player games, leaves and then the player who took its place (player 2)
    # leaves or goes quiet too: a second migration.
    r = rng.random()
    if r < 0.3:
        p["mesh"] = 1  # a migration needs the mesh
    if r < 0.15:
        p["events"] = p["events"] + [{"who": 0, "what": "quit",
                                      "at": rng.randrange(PLAY0 + 200, max(PLAY0 + 300, p["frames"] - 600))}]
    elif r < 0.3 and players > 2:
        f1 = rng.randrange(PLAY0 + 200, max(PLAY0 + 300, p["frames"] - 1100))
        second = {"who": 1, "what": rng.choice(("leave", "cut")), "at": f1 + rng.randrange(300, 600)}
        if second["what"] == "cut":
            second["ms"] = rng.randrange(3500, 8000)
        p["events"] = [e for e in p["events"] if e["who"] not in (0, 1)] + [
            {"who": 0, "what": rng.choice(("leave", "quit")), "at": f1}, second]
    # Best connection hosts (the room setting, GDL_NET_BEST_HOST=1): the
    # host counts its link to the last player 40-120 ms slower
    # (GDL_NET_BEST_TEST), so another joiner has the better links and the host's
    # place moves to it at the next lockstep frame (a level load, a pause
    # menu) once held GDL_NET_BEST_HOLD (3-8 s). Half of those trials play a
    # secret level, whose timer's end loads the map screen.
    p["best"] = int(players > 1 and rng.random() < 0.3)
    if p["best"]:
        p["mesh"] = 1
        ms = rng.randrange(40, 121)
        # Only the last player's link counts slower: slowing every link
        # leaves nobody better (a joiner's worst includes its own link to
        # the host).
        p["best_test"] = "%d:%d" % (players, ms)
        p["best_hold"] = rng.randrange(3, 7)
        # Lockstep frames for the handover besides a load: the host opens
        # its pause menu a few times (a menu runs in lockstep).
        p["events"] = p["events"] + [{"who": 0, "what": "pause", "at": f}
                                     for f in range(PLAY0 + 500, p["frames"] - 300, rng.randrange(400, 700))]
        if rng.random() < 0.5:
            p["level"], wave = rng.choice([x for x in LEVELS if x[0] in ("S1", "S2", "S3", "S4", "S7", "S8", "S9")])
            p["wave"] = "0x%x" % wave
            p["frames"] = max(p["frames"], 3000)
    return p


VARIANTS = {
    "jitter0": "no jitter (and no Wi-Fi spikes): the same delays",
    "clean": "no loss, duplicates or reordering",
    "players2": "the host and the first joiner (or ports 0-1) only",
    "nonet": "no network sim at all (LAN: straight to the host)",
    "again": "the same conditions again",
    "noevents": "no leaves or cuts",
}


def apply_variant(p, v):
    p = json.loads(json.dumps(p))
    p["variant"] = v
    if v == "jitter0":
        if p["kind"] == "sim":
            p["sim_jitter"] = 0
        for ln in p.get("links", []):
            if ln:
                ln["jitter"] = 0.0
                ln["wifi"] = False
        for ln in (p.get("pairs") or {}).values():
            if isinstance(ln, dict):
                ln["jitter"] = 0.0
    elif v == "clean":
        for ln in p.get("links", []) + list((p.get("pairs") or {}).values()):
            if isinstance(ln, dict):
                ln.update(loss=0.0, dup=0.0, reorder=0.0)
    elif v == "players2":
        p["players"] = 2
        if p["kind"] == "lan":
            p["links"] = p["links"][:1]
            p["windows"] = p["windows"][:2]
            p["pairs"] = {}
            p["events"] = [e for e in p.get("events", []) if e["who"] < 2]
            if p.get("paths"):
                p["paths"] = p["paths"][:2]
    elif v == "nonet":
        if p["kind"] == "sim":
            p["sim_latency"], p["sim_jitter"] = 1, 0
        else:
            p["links"] = [None] * len(p["links"])
            p["pairs"] = {k: None for k in p.get("pairs", {})}
            p["host_link"] = None
    elif v == "noevents":
        p["events"] = []
    return p


def badnet_args(ln, seed):
    a = ["--delay", str(ln["delay"]), "--jitter", str(ln["jitter"]), "--loss", str(ln["loss"]),
         "--dup", str(ln["dup"]), "--reorder", str(ln["reorder"]), "--seed", str(seed)]
    if ln.get("wifi"):
        a += ["--wifi", "--calm", "8"]
    return a


# --- the hashes -----------------------------------------------------------

LINE = re.compile(r"(\d+) all=(\w+) seed=(\w+) p=(\w+),(\w+),(\w+),(\w+) e(\d+)=(\w+) i(\d+)=(\w+)")
PARTS = ["all", "seed", "p0", "p1", "p2", "p3", "enemy count", "enemies", "item count", "items"]


def final_hashes(path):
    """The last line for each frame (a rollback logs a frame again when it
    replays it)."""
    out = {}
    try:
        with open(path, errors="replace") as fh:
            for ln in fh:
                m = LINE.match(ln.strip())
                if m:
                    out[int(m.group(1))] = m.groups()[1:]
    except OSError:
        pass
    return out


def compare(a, b, upto):
    common = sorted(f for f in set(a) & set(b) if f <= upto)
    if not common:
        return {"frames": 0, "first": None}
    first = next((f for f in common if a[f] != b[f]), None)
    r = {"frames": len(common), "first": first}
    if first is not None:
        r["parts"] = [PARTS[i] for i in range(1, len(PARTS)) if a[first][i] != b[first][i]]
        r["differ"] = sum(1 for f in common if a[f] != b[f])
    return r


def dump_fields(a, b, limit=24):
    """The fields that differ between two dumps (a desync report or a
    GDL_STATEHASH_DUMP frame): lines keyed by their first word."""
    def read(path):
        d = {}
        try:
            with open(path, errors="replace") as fh:
                for ln in fh:
                    ln = ln.rstrip("\n")
                    if ln and not ln.startswith("#"):
                        d.setdefault(ln.split(" ", 1)[0], ln)
        except OSError:
            return None
        return d
    da, db = read(a), read(b)
    if da is None or db is None:
        return None
    out = []
    for k, v in da.items():
        if db.get(k) != v:
            out.append([v, db.get(k, k + " (missing)")])
            if len(out) >= limit:
                break
    return out


PADLINE = re.compile(r"gdl: rollback pad: frame (\d+) port (\d) (\w+) buttons ([0-9A-F]+) a0 (\d+)")


def final_pads(log):
    """GDL_ROLLBACK_PADLOG: the pad each frame and port ended up with
    (the last line for it) and where it came from."""
    out = {}
    try:
        with open(log, errors="replace") as fh:
            for ln in fh:
                m = PADLINE.search(ln)
                if m:
                    out[(int(m.group(1)), int(m.group(2)))] = (m.group(4), m.group(5), m.group(3))
    except OSError:
        pass
    return out


# --- running --------------------------------------------------------------


class Slots:
    """At most N game processes at once over every running trial."""

    def __init__(self, n):
        self.n, self.used, self.cv = n, 0, threading.Condition()

    def take(self, k):
        k = min(k, self.n)
        with self.cv:
            while self.used + k > self.n:
                self.cv.wait()
            self.used += k
        return k

    def give(self, k):
        with self.cv:
            self.used -= k
            self.cv.notify_all()


def base_env(a, d, frames, p):
    os.makedirs(os.path.join(d, "user"), exist_ok=True)
    e = dict(os.environ)
    for k in list(e):
        if k.startswith("GDL_"):
            del e[k]  # nothing from the caller's shell
    e.update({
        "GDL_HEADLESS": "1", "SDL_AUDIODRIVER": "dummy", "GDL_DISC_DIR": a.disc, "GDL_STUBS": "continue",
        "GDL_USER_DIR": os.path.join(d, "user"), "GDL_STATEHASH": os.path.join(d, "statehash.txt"),
        "GDL_STATEHASH_EVERY": "1", "GDL_FRAMES": str(frames), "GDL_LOG": os.path.join(d, "gdl.log"),
        "GDL_START_WAVE": p["wave"], "GDL_NO_DAMAGE": str(p["no_damage"]), "GDL_MOVIES": "0",
        "GDL_START_SCREEN": "0", "GDL_WATCHDOG": "60",
        # A desync is what the trials hunt: no resync puts it right first
        # (docs/rollback.md, "Resyncing").
        "GDL_NET_RESYNC": "0",
    })
    for kv in getattr(a, "env", None) or []:
        k, v = kv.split("=", 1)
        e[k] = v
    return e


def launch(exe, d, env):
    with open(os.path.join(d, "env.json"), "w") as fh:
        json.dump({k: v for k, v in env.items() if k.startswith(("GDL_", "SDL_"))}, fh, indent=1, sort_keys=True)
    out = open(os.path.join(d, "stdout.txt"), "w")
    pr = subprocess.Popen([exe], cwd=d, env=env, stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT,
                          creationflags=NOWIN | BELOW)
    pr.gdl_dir = d
    return pr


CDB = r"C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\cdb.exe"


def wait_all(procs, deadline):
    codes = {}
    for name, pr in procs:
        try:
            codes[name] = pr.wait(timeout=max(1, deadline - time.time()))
        except subprocess.TimeoutExpired:
            # A hang: every thread's stack (cdb, non-invasive) into the
            # console's folder before it is stopped.
            d = getattr(pr, "gdl_dir", None)
            if d and os.name == "nt" and os.path.isfile(CDB):
                try:
                    r = subprocess.run([CDB, "-pv", "-p", str(pr.pid), "-c", "~*kn 30; qd"], capture_output=True,
                                       text=True, timeout=120, creationflags=NOWIN)
                    with open(os.path.join(d, "hang-stacks.txt"), "w") as fh:
                        fh.write(r.stdout)
                except (OSError, subprocess.TimeoutExpired):
                    pass
            pr.kill()
            pr.wait()
            codes[name] = "timeout"
    return codes


RESTARTED = re.compile(r"started again as process (\d+)")


def wait_all_restarts(procs, out, deadline):
    """wait_all, then stop the runs a console started of itself: a host
    that ends a game starts gdl.exe again into its lobby (net_title.c), and
    headless nobody ever comes. Only the PIDs these consoles logged."""
    codes = wait_all(procs, deadline)
    for role, _ in procs:
        for pid in RESTARTED.findall(read(os.path.join(out, role, "gdl.log"))):
            if os.name == "nt":
                subprocess.run(["taskkill", "/F", "/T", "/PID", pid], stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL, creationflags=NOWIN)
            else:
                try:
                    os.kill(int(pid), 9)
                except OSError:
                    pass
    return codes


def read(path):
    try:
        with open(path, errors="replace") as fh:
            return fh.read()
    except OSError:
        return ""


def run_ref(a, out, p, scripts, delay, slots, drops=None):
    """One console, the same pads at the session's delay, the session's 34 ms
    step and waits (netrun.py's reference). `drops`: {port: frame S} for
    players the session dropped (left, lost, or an old host): their pad is
    pulled out at S (UNPLUG) and nothing after it plays."""
    d = os.path.join(out, "ref")
    refpad = os.path.join(out, "pads", "ref.txt")
    r = subprocess.run([sys.executable, os.path.join(SCR, "net_ref_pad.py"), "--delay", str(delay)] + scripts,
                       capture_output=True, text=True, check=True, creationflags=NOWIN)
    lines = r.stdout.splitlines()
    if drops:
        keep = []
        for ln in lines:
            t = ln.split()
            if len(t) >= 3 and t[0].isdigit() and int(t[1]) in drops and int(t[0]) >= drops[int(t[1])]:
                continue
            keep.append(ln)
        for port, f in sorted(drops.items()):
            # The merged pads' frame is the game's (gdl_net_port_connected).
            keep.append("%d %d UNPLUG" % (f, port))
        head = [x for x in keep if not x[:1].isdigit()]
        body = sorted((x for x in keep if x[:1].isdigit()), key=lambda x: (int(x.split()[0]), int(x.split()[1])))
        lines = head + ["# dropped (port: frame): %s" % drops] + body
    with open(refpad, "w", newline="\n") as fh:
        fh.write("\n".join(lines) + "\n")
    e = base_env(a, d, p["frames"], p)
    e.update({"GDL_FRAME_US": "34000", "GDL_FIXED_CLOCK": "1", "GDL_WAITS_FREE": "1", "GDL_PAD_SCRIPT": refpad})
    k = slots.take(1)
    try:
        code = wait_all([("ref", launch(a.exe, d, e))], time.time() + a.timeout)["ref"]
    finally:
        slots.give(k)
    return code


def spec(ln):
    if ln is None:
        return ""
    if ln == "block":
        return "block"
    return "%g,%g,%g,%g,%g" % (ln["delay"], ln["jitter"], ln["loss"], ln["dup"], ln["reorder"])


DROP = re.compile(r"player (\d) ([^\n]*?) \(from frame (\d+) on\)")
OUT_AT = re.compile(r"player (\d) is out from frame (\d+)")
TERM = re.compile(r"is the host now,? \(?term (\d+)")  # a term taken, not one only claimed
NEW_HOST = re.compile(r"(?:player (\d) is the host now|this console \(player (\d)\) is the host now)")
MIGRATION = re.compile(r"[^\n]*(?:takeover|TAKEOVER|term \d+|new host|is the host now|hands the host)[^\n]*")


def crashed(code, log):
    return (isinstance(code, int) and (code < 0 or code > 0x7FFFFFFF)) or "crash: report" in log


def run_lan(a, out, p, slots):
    n = p["players"]
    rng = random.Random(p["pad_seed"])
    os.makedirs(os.path.join(out, "pads"), exist_ok=True)
    scripts = []
    for i in range(n):
        s = os.path.join(out, "pads", "p%d.txt" % (i + 1))
        lines = player_pad(random.Random(rng.getrandbits(31) + i), i, p["frames"])
        for ev in p.get("events") or []:
            if ev["who"] == i and ev["what"] == "pause":
                lines = [x for x in lines if not ev["at"] <= x[0] < ev["at"] + 90]
                lines += [(ev["at"], "START"), (ev["at"] + 6, "NONE"), (ev["at"] + 50, "B"), (ev["at"] + 56, "NONE"),
                          (ev["at"] + 75, "B"), (ev["at"] + 81, "NONE")]
            if ev["who"] == i and ev["what"] == "quit":
                # Leaving as a player does: BACK and START held (2 s in
                # net.c, LEAVE_HOLD_US), nothing else pressed meanwhile.
                # Held 400 frames: net.c times the hold in real time (2 s),
                # and an unpaced session runs frames faster than 34 ms.
                lines = [x for x in lines if not ev["at"] <= x[0] < ev["at"] + 400]
                lines += [(ev["at"], "BACK START"), (ev["at"] + 400, "NONE")]
        write_script(s, lines, 0, "netstress seed %d: player %d's pads (its console's port 0)" % (p["seed"], i + 1))
        scripts.append(s)
    pairs = p.get("pairs") or {}
    links = p["links"]
    wifi = any(ln and ln.get("wifi") for ln in links)
    shaped = any(ln is not None for ln in links) or any(v is not None for v in pairs.values())
    k = slots.take(n)
    procs, helpers = [], []
    try:
        base = netports.free_udp_base(n + 1, PORT_LO, PORT_HI)
        tid = netports.test_id()
        cmds = {"port": base, "test_id": tid, "net": []}
        online = bool(p.get("online"))
        if online:
            # The relay at base; each console to it through a badnet.py of
            # its own at base + 1 + console (straight when its link is None).
            helpers.append(subprocess.Popen([a.relay, "-listen", "127.0.0.1:%d" % base, "-log-every", "5s"], stdin=subprocess.DEVNULL,
                                            stdout=open(os.path.join(out, "relay.log"), "w"),
                                            stderr=subprocess.STDOUT, creationflags=NOWIN))
            server_at = []
            for i, ln in enumerate([p.get("host_link")] + links):
                if ln is None:
                    server_at.append(base)
                    continue
                args = [sys.executable, os.path.join(SCR, "badnet.py"), "--listen", "127.0.0.1:%d" % (base + 1 + i),
                        "--to", "127.0.0.1:%d" % base, "--stats", os.path.join(out, "badnet%d.json" % i)] \
                    + badnet_args(ln, p["seed"] * 10 + i)
                cmds["net"].append(args[1:])
                helpers.append(subprocess.Popen(
                    args, stdin=subprocess.DEVNULL, stdout=open(os.path.join(out, "badnet%d.log" % i), "w"),
                                                stderr=subprocess.STDOUT, creationflags=NOWIN))
                server_at.append(base + 1 + i)
            joined_to = server_at[1:]
            time.sleep(0.5)
        elif wifi:
            # Wi-Fi's bursts and stalls are badnet.py's: one per joiner (the
            # joiner pairs then cross the two joiners' links).
            for j, ln in enumerate(links):
                if ln is None:
                    continue
                args = [sys.executable, os.path.join(SCR, "badnet.py"), "--listen",
                        "127.0.0.1:%d" % (base + 1 + j), "--to", "127.0.0.1:%d" % base,
                        "--stats", os.path.join(out, "badnet%d.json" % (j + 1))] + badnet_args(ln, p["seed"] * 10 + j)
                cmds["net"].append(args[1:])
                helpers.append(subprocess.Popen(
                    args, stdin=subprocess.DEVNULL, stdout=open(os.path.join(out, "badnet%d.log" % (j + 1)), "w"),
                                                stderr=subprocess.STDOUT, creationflags=NOWIN))
            joined_to = [base + 1 + j if ln is not None else base for j, ln in enumerate(links)]
        elif shaped:
            # meshnet.py: every link its own, the joiner pairs' too.
            args = [sys.executable, os.path.join(SCR, "meshnet.py"), "--host", "127.0.0.1:%d" % base,
                    "--base", str(base + 1), "--joiners", str(n - 1), "--seed", str(p["seed"]),
                    "--stats", os.path.join(out, "meshnet.json")]
            for j, ln in enumerate(links):
                if ln is not None:
                    args += ["--link", "h%d=%s" % (j + 1, spec(ln))]
            for key, ln in sorted(pairs.items()):
                if ln is not None:
                    args += ["--link", "%s=%s" % (key, spec(ln))]
            cmds["net"].append(args[1:])
            helpers.append(subprocess.Popen(
                    args, stdin=subprocess.DEVNULL, stdout=open(os.path.join(out, "meshnet.log"), "w"),
                                            stderr=subprocess.STDOUT, creationflags=NOWIN))
            joined_to = [base + 1 + j for j in range(n - 1)]
        else:
            joined_to = [base] * (n - 1)
        room = None
        events = {}
        for ev in p.get("events") or []:
            if ev["what"] in ("quit", "pause"):
                continue  # in its pad script
            key = "GDL_NET_LEAVE_AT" if ev["what"] == "leave" else "GDL_NET_CUT"
            if ev["who"] < n and key not in events.get(ev["who"], {}):
                events.setdefault(ev["who"], {})[key] = (str(ev["at"]) if ev["what"] == "leave"
                                                         else "%d:%d" % (ev["at"], ev["ms"]))
        t0 = time.time()
        for i in range(n):
            role = "host" if i == 0 else "join%d" % i
            d = os.path.join(out, role)
            e = base_env(a, d, p["frames"], p)
            e.update({"GDL_NET_BIND": "127.0.0.1", "GDL_NET_PACE": str(p["pace"]), "GDL_NET_TEST_ID": tid,
                      "GDL_PAD_SCRIPT": scripts[i], "GDL_NET_DESYNC": "log", "GDL_ROLLBACK_PADLOG": "1",
                      "GDL_ROLLBACK_WINDOW": str(p["windows"][i]), "GDL_NET_RAISE": "auto" if p["raise"] else "0",
                      "GDL_NET_MESH": str(p.get("mesh", 1))})
            e.update(events.get(i, {}))
            if i == 0 and p.get("best"):
                e.update({"GDL_NET_BEST_HOST": "1", "GDL_NET_BEST_HOLD": str(p["best_hold"]),
                          "GDL_NET_BEST_TEST": p["best_test"]})
            if online:
                path = p["paths"][i]
                e.update({"GDL_NET_RELAY_ONLY": "1" if path == "relay" else "0",
                          "GDL_NET_DROP_PUNCH": "1" if path == "droppunch" else "0"})
                if i == 0:
                    e.update({"GDL_NET": "host-online", "GDL_NET_SERVER": "127.0.0.1:%d" % server_at[0],
                              "GDL_NET_PLAYERS": str(n)})
                else:
                    e.update({"GDL_NET": "join-online", "GDL_NET_SERVER": "127.0.0.1:%d" % server_at[i],
                              "GDL_NET_ROOM": room or "XXXXXX"})
            elif i == 0:
                e.update({"GDL_NET": "host", "GDL_NET_PORT": str(base), "GDL_NET_PLAYERS": str(n)})
            else:
                e.update({"GDL_NET": "join", "GDL_NET_ADDRESS": "127.0.0.1:%d" % joined_to[i - 1]})
            procs.append((role, launch(a.exe, d, e)))
            if online and i == 0:
                room = None
                for _ in range(300):
                    m = re.search(r"room code ([A-Z0-9]{6})", read(os.path.join(d, "gdl.log")))
                    if m:
                        room = m.group(1)
                        break
                    time.sleep(0.1)
                cmds["room"] = room
            if i:
                # In order: joiner i is player i + 1. Wait for the host to
                # have it before the next one says hello.
                for _ in range(100):
                    if len(re.findall(r"player \d+ joined", read(os.path.join(out, "host", "gdl.log")))) >= i:
                        break
                    time.sleep(0.1)
            else:
                time.sleep(0.3)
        cmds["roles"] = [r for r, _ in procs]
        codes = wait_all_restarts(procs, out, t0 + a.timeout)
        wall = time.time() - t0
    finally:
        for h in helpers:
            h.terminate()
            try:
                h.wait(timeout=10)
            except subprocess.TimeoutExpired:
                h.kill()
        slots.give(k)
    res = {"codes": codes, "wall": round(wall, 1), "cmds": cmds}
    roles = [r for r, _ in procs]
    logs = {r: read(os.path.join(out, r, "gdl.log")) for r in roles}
    res["paths"] = {r: re.findall(r"(?:direct path|relayed)[^\n]*", t)[:6] for r, t in logs.items()}
    if any(netports.refused_by_test_id(t) for t in logs.values()):
        res["error"] = "a joiner reached another test run's host"
        return res
    m = re.search(r"protocol (\d+)", logs["host"])
    res["protocol"] = int(m.group(1)) if m else None
    m = re.search(r"net: delay (\d+) frames", logs["host"])
    res["delay"] = int(m.group(1)) if m else None
    res["raised"] = "the delay is now" in logs["host"]
    res["started"] = all("the game starts" in t or "rollback in this session" in t for t in logs.values())
    res["desync_lines"] = sorted(set(re.findall(r"DESYNC at frame (\d+)", "\n".join(logs.values()))), key=int)
    res["cant_go_back"] = sum(t.count("can't go back before") for t in logs.values())
    res["crashed"] = [r for r in roles if crashed(codes[r], logs[r])]
    res["hung"] = [r for r in roles if codes[r] == "timeout"]
    if res["hung"]:
        res["hang_info"] = {}
        for r in roles:
            h = final_hashes(os.path.join(out, r, "statehash.txt"))
            net = [ln for ln in logs[r].splitlines() if "gdl: net:" in ln and "rollback pad" not in ln]
            res["hang_info"][r] = {"last_frame": max(h) if h else None, "last_net": net[-6:],
                                   "waits_lost": [ln for ln in net if "waiting for" in ln or "lost" in ln][-4:]}
    res["mesh_lines"] = {r: re.findall(r"mesh: [^\n]*", t)[:4] for r, t in logs.items() if "mesh:" in t}
    res["migration"] = {r: MIGRATION.findall(t)[:8] for r, t in logs.items() if MIGRATION.search(t)}
    # Drops as each console saw them: {console: {player: frame}}; the
    # survivors must agree on each (a host migration's S included).
    seen = {}
    for r, t in logs.items():
        for pl, why, f in DROP.findall(t) + [(x, "", y) for x, y in OUT_AT.findall(t)]:
            seen.setdefault(r, {}).setdefault(int(pl), int(f))
    res["drops_seen"] = seen
    # Host migration: each console's last term, the hosts it saw, and the
    # old host told it was replaced.
    res["terms"] = {r: max((int(x) for x in TERM.findall(t)), default=0) for r, t in logs.items()}
    res["hosts_seen"] = {r: [int(a or b) for a, b in NEW_HOST.findall(t)] for r, t in logs.items()}
    res["handover"] = {r: t.count("better connection") for r, t in logs.items() if "better connection" in t}
    res["replaced"] = [r for r, t in logs.items() if "replaced this console as the host" in t]
    agreed, disagree = {}, []
    for r, d in seen.items():
        for pl, f in d.items():
            if pl in agreed and agreed[pl] != f:
                disagree.append({"player": pl, "frames": sorted({x[pl] for x in seen.values() if pl in x})})
            agreed.setdefault(pl, f)
    # The run's own end: consoles stop at GDL_FRAMES one after another, and
    # the ones still running see the others leave (a host too: a last
    # migration). Those drops and terms are the harness's, not the game's.
    end = {pl: f for pl, f in agreed.items() if f >= p["frames"] - 120}
    res["end_drops"] = {str(kk): v for kk, v in end.items()}
    for pl in end:
        del agreed[pl]
    disagree = [d for d in disagree if d.get("player") not in end]
    res["drops"] = {str(kk): v for kk, v in agreed.items()}
    # The players still in at the end must agree on the last term.
    alive = [r for k, r in enumerate(roles) if (k + 1) not in agreed and codes.get(r) == 0]
    if not end and len({res["terms"][r] for r in alive}) > 1:
        disagree.append({"terms": {r: res["terms"][r] for r in alive}})
    rb = {}
    for r, t in logs.items():
        mm = re.search(r"rollback: (\d+) rollbacks \((\d+) frames replayed\), (\d+) mispredicted", t)
        if mm:
            rb[r] = [int(x) for x in mm.groups()]
    res["rollbacks"] = rb
    # A long stall: a frame that waited longer than the trial's own cuts
    # explain (a migration waits 3 s for a host gone quiet).
    cut = max([ev.get("ms", 0) for ev in p.get("events") or []] + [0])
    longest = {}
    for r, t in logs.items():
        mm = re.search(r"session stats \(\w+\):.*?longest (\d+) ms\);", t)
        if mm:
            longest[r] = int(mm.group(1))
    res["longest_wait"] = longest
    res["stall"] = [r for r, ms in longest.items() if ms > 6000 + cut]
    # A player dropped though nothing happened to it (by then).
    res["unplanned_drops"] = sorted(pl for pl, f in agreed.items()
                                    if not any(ev["who"] == pl - 1 and ev["at"] <= f + 10
                                               for ev in p.get("events") or []))
    if res["delay"] and not a.no_ref and not res["raised"]:
        res["ref_code"] = run_ref(a, out, p, scripts, res["delay"], slots, {pl - 1: f for pl, f in agreed.items()})
        roles = roles + ["ref"]
    hashes = {r: final_hashes(os.path.join(out, r, "statehash.txt")) for r in roles}
    pairs_c = {}
    for i, x in enumerate(roles):
        for y in roles[i + 1:]:
            if not hashes[x] or not hashes[y]:
                continue
            # Up to 60 frames before the earlier of the two ends (with
            # rollback a console's last frames ran on predicted pads; a
            # console that left or crashed ends early).
            upto = min(max(hashes[x]), max(hashes[y]), p["frames"]) - 60
            # A console that dropped out (left, cut, an old host) is only
            # compared before its S: past it, its own frames ran on its own.
            for r in (x, y):
                if r != "ref" and (roles.index(r) + 1) in agreed:
                    upto = min(upto, agreed[roles.index(r) + 1] - 10)
            pairs_c["%s~%s" % (x, y)] = compare(hashes[x], hashes[y], upto)
    res["pairs"] = pairs_c
    peers = [r for r in roles if r != "ref"]
    split = [v for kk, v in pairs_c.items() if "ref" not in kk and v["first"] is not None]
    res["split"] = bool(split) or bool(disagree)
    if disagree:
        res["drop_disagree"] = disagree
    res["frames_compared"] = max((v["frames"] for kk, v in pairs_c.items() if "ref" not in kk), default=0)
    if "ref" in roles:
        res["vs_ref"] = {r: pairs_c["%s~ref" % r]["first"] for r in peers if "%s~ref" % r in pairs_c}
    if split:
        res["first"] = min(v["first"] for v in split)
        bad = [v for v in split if v["first"] == res["first"]][0]
        res["parts"] = bad["parts"]
        if "ref" in roles and hashes.get("ref"):
            res["wrong"] = [r for r in peers if res["vs_ref"].get(r) is not None]
        res["inputs"] = input_diff(out, peers, p)
        res["fields"] = report_fields(out, peers)
    elif disagree:
        fr = [min(d["frames"]) for d in disagree if "frames" in d]
        res["first"] = min(fr) if fr else None
        res["parts"] = ["drop frame" if fr else "term"]
    return res


def input_diff(out, peers, p):
    """The first frame and port whose final pad (buttons and A's analog;
    the pad log has no sticks) differs between the consoles: each player's
    own console has the truth for its port."""
    pads = {r: final_pads(os.path.join(out, r, "gdl.log")) for r in peers}
    first = None
    for port, owner in enumerate(peers):
        truth = pads[owner]
        for r in peers:
            if r == owner:
                continue
            for (f, pt), v in pads[r].items():
                if pt != port or f > p["frames"] - 60:
                    continue
                t = truth.get((f, pt))
                if t and t[:2] != v[:2] and (first is None or (f, port) < (first["frame"], first["port"])):
                    first = {"frame": f, "port": port, "player": port + 1, "console": r, "used": list(v),
                             "real": list(t)}
    return first


def report_fields(out, peers):
    """The desync reports (GDL_NET_DESYNC=log still writes them): the first
    fields that differ between the host's and each joiner's."""
    res = {}
    files = {}
    for r in peers:
        u = os.path.join(out, r, "user")
        for root, _, names in os.walk(u):
            for nm in names:
                m = re.match(r"desync-(\d+)-(host|join)\.txt$", nm)
                if m:
                    files.setdefault(r, []).append((int(m.group(1)), os.path.join(root, nm)))
    if "host" not in files:
        return None
    hf = dict(files["host"])
    for r, lst in files.items():
        if r == "host":
            continue
        for f, path in sorted(lst):
            if f in hf:
                res["%s@%d" % (r, f)] = dump_fields(hf[f], path)
                break
    return res or None


def run_sim(a, out, p, slots, dump=None):
    """One process: ports 1..players-1 remote under GDL_ROLLBACK_SIM, against
    the same pads without rollback."""
    n = p["players"]
    rng = random.Random(p["pad_seed"])
    os.makedirs(os.path.join(out, "pads"), exist_ok=True)
    lines = []
    for i in range(n):
        for f, items in player_pad(random.Random(rng.getrandbits(31) + i), i, p["frames"]):
            lines.append((f, i, items))
    pad = os.path.join(out, "pads", "all.txt")
    with open(pad, "w", newline="\n") as fh:
        fh.write("# netstress seed %d: %d players, one console\n" % (p["seed"], n))
        for f, port, items in sorted(lines, key=lambda x: (x[0], x[1])):
            fh.write("%d %d %s\n" % (f, port, items))
    procs = []
    k = slots.take(2)
    try:
        t0 = time.time()
        for tag in ("ref", "sim"):
            d = os.path.join(out, tag)
            e = base_env(a, d, p["frames"], p)
            e.update({"GDL_FIXED_CLOCK": "1", "GDL_WAITS_FREE": "1", "GDL_PAD_SCRIPT": pad,
                      "GDL_INTERPOLATE": "0"})
            if tag == "sim":
                e["GDL_ROLLBACK_SIM"] = "%d:%d" % (p["sim_latency"], p["sim_jitter"])
                e["GDL_ROLLBACK_WINDOW"] = str(p["window"])
            if dump:
                e["GDL_STATEHASH_DUMP"] = "%d:%d" % (dump, dump)
            procs.append((tag, launch(a.exe, d, e)))
        codes = wait_all(procs, t0 + a.timeout)
    finally:
        slots.give(k)
    res = {"codes": codes, "wall": round(time.time() - t0, 1)}
    t = read(os.path.join(out, "sim", "gdl.log"))
    mm = re.search(r"rollback: (\d+) rollbacks \((\d+) frames replayed\), (\d+) mispredicted", t)
    res["rollbacks"] = {"sim": [int(x) for x in mm.groups()]} if mm else {}
    res["cant_go_back"] = t.count("can't go back before")
    res["crashed"] = [r for r in ("ref", "sim") if crashed(codes[r], read(os.path.join(out, r, "gdl.log")))]
    res["hung"] = [r for r in ("ref", "sim") if codes[r] == "timeout"]
    ha = final_hashes(os.path.join(out, "ref", "statehash.txt"))
    hb = final_hashes(os.path.join(out, "sim", "statehash.txt"))
    c = compare(ha, hb, (max(hb) - 8) if hb else 0)
    res["pairs"] = {"ref~sim": c}
    res["frames_compared"] = c["frames"]
    res["split"] = c["first"] is not None
    if res["split"]:
        res["first"], res["parts"], res["wrong"] = c["first"], c["parts"], ["sim"]
        if dump:
            res["fields"] = {"sim@%d" % dump: dump_fields(os.path.join(out, "ref", "statehash.txt.dump"),
                                                          os.path.join(out, "sim", "statehash.txt.dump"))}
    return res


def run_trial(a, p, slots, out):
    if os.path.isdir(out):
        shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "trial.json"), "w") as fh:
        json.dump(p, fh, indent=1)
    if p.get("online") and not os.path.isfile(a.relay):
        p["online"] = 0
        p["online_skipped"] = "no relay build at %s (cd server; go build -o <path> .)" % a.relay
    res = run_lan(a, out, p, slots) if p["kind"] == "lan" else run_sim(a, out, p, slots)
    if p["kind"] == "sim" and res.get("split"):
        # Deterministic: run it again with the fields dumped at the frame.
        r2 = run_sim(a, os.path.join(out, "dump"), p, slots, dump=res["first"])
        res["fields"] = r2.get("fields")
    # A console that left, or whose host ended the game, may exit with its
    # own code; a crash or a hang is never all right.
    res["bad"] = bool(res["split"] or res.get("crashed") or res.get("hung") or res.get("stall")
                      or res.get("unplanned_drops"))
    res["ok"] = not res.get("error") and not res["bad"] and res.get("frames_compared", 0) > 300
    with open(os.path.join(out, "result.json"), "w") as fh:
        json.dump(res, fh, indent=1)
    return res


def remote_first(p, res):
    """The first part apart is a player whose pads the wrong console only
    predicts (another console's, or a sim port 1-3)."""
    parts = res.get("parts") or []
    players = [int(x[1]) for x in parts if re.match(r"p\d$", x)]
    if not players:
        return False
    if p["kind"] == "sim":
        return any(x > 0 for x in players)
    roles = res["cmds"]["roles"]
    wrong = res.get("wrong") or roles
    own = {roles.index(r) for r in wrong if r in roles}
    return any(x not in own for x in players) or not own


def known_class(p, res):
    """The known bug, by its signature, not triaged: the rollback jitter
    bug (a "can't go back before frame N" line, a remote player first)."""
    if not res.get("split") or res.get("crashed") or res.get("hung"):
        return None
    if res.get("cant_go_back") and remote_first(p, res):
        return "KNOWN-JITTER", ["a can't-go-back line, a remote player first"]
    # The presence bug (a split after a player dropped out, no such line)
    # was fixed by #288: a split after a drop is NEW now (classify notes it).
    return None


def classify(p, res, tri):
    """LIKELY-KNOWN: the rollback-jitter bug's signature (it needs jitter, it
    goes away at the same fixed delay, and a remote player's state goes
    first); else NEW."""
    gone = {v for v, r in tri.items() if r.get("ran") and not r.get("bad")}
    still = {v for v, r in tri.items() if r.get("ran") and r.get("bad")}
    minimal = [v for v in ("nonet", "players2", "clean", "jitter0", "noevents") if v in still]
    drops = list((res.get("drops") or {}).values())
    after_drop = ["after a player dropped out at frame %d" % min(drops)] if (
        drops and res.get("first") is not None and res["first"] >= min(drops) - 5) else []
    if not res.get("split") and (res.get("stall") or res.get("unplanned_drops")):
        return "STALL" if res.get("stall") else "DROPPED", [
            "waits longer than 6 s past the cuts on %s; players dropped with no event %s; longest waits %s" % (
                res.get("stall"), res.get("unplanned_drops"), res.get("longest_wait"))], minimal
    if res.get("crashed") or res.get("hung"):
        return ("CRASH" if res.get("crashed") else "HANG"), [
            "%s: %s" % ("crashed" if res.get("crashed") else "hung", ", ".join(res.get("crashed") or res["hung"]))], minimal
    jitter = (p["kind"] == "sim" and p["sim_jitter"] > 0) or any(
        ln and (ln["jitter"] > 0 or ln.get("wifi")) for ln in p.get("links", []))
    why = []
    if not jitter:
        why.append("no jitter in the trial")
    if "jitter0" in still:
        why.append("still splits with jitter 0")
    if "jitter0" not in gone:
        why.append("jitter 0 not shown to clear it")
    if not remote_first(p, res):
        why.append("the first part apart is not a remote player (%s)" % ", ".join(res.get("parts") or []))
    if why and res.get("cant_go_back") and remote_first(p, res):
        # The known bug's own line ("can't go back before frame N: ; the
        # consoles will come apart") with a remote player first: the same
        # mechanism, though this trial didn't need badnet's jitter for it.
        return "LIKELY-KNOWN", why + ["but its can't-go-back line and a remote player first match"], minimal
    return ("LIKELY-KNOWN" if not why else "NEW"), why + after_drop, minimal


def triage(a, p, res, slots, out):
    tri = {}
    jitter = (p["kind"] == "sim" and p["sim_jitter"] > 0) or any(
        ln and (ln["jitter"] > 0 or ln.get("wifi")) for ln in p.get("links", []))
    lossy = any(isinstance(ln, dict) and (ln["loss"] or ln["dup"] or ln["reorder"])
                for ln in p.get("links", []) + list((p.get("pairs") or {}).values()))
    todo = []
    if p["kind"] == "lan":
        todo.append("again")
    if jitter:
        todo.append("jitter0")
    if lossy:
        todo.append("clean")
    if p["players"] > 2:
        todo.append("players2")
    if p.get("events"):
        todo.append("noevents")
    todo.append("nonet")
    for v in todo:
        q = apply_variant(p, v)
        d = os.path.join(out, "triage", v)
        r = run_trial(a, q, slots, d)
        tri[v] = {"ran": not r.get("error") and r.get("frames_compared", 0) > 300, "split": r["split"],
                  "bad": r["bad"], "crashed": r.get("crashed"), "hung": r.get("hung"),
                  "first": r.get("first"), "parts": r.get("parts"), "error": r.get("error")}
        if not r["bad"]:
            shutil.rmtree(d, ignore_errors=True)  # keep only the runs that still split
    return tri


def write_repro(out, p, res):
    lines = ["# netstress seed %d" % p["seed"], "",
             "Rerun: `python tools/scripts/netstress.py --seed %d%s`" % (
                 p["seed"], " --control" if p.get("control") else ""), "",
             "- kind %s, %d players, level %s (GDL_START_WAVE=%s), %d frames, no damage %d" % (
                 p["kind"], p["players"], p["level"], p["wave"], p["frames"], p["no_damage"])]
    if p["kind"] == "sim":
        lines.append("- GDL_ROLLBACK_SIM=%d:%d, window %d" % (p["sim_latency"], p["sim_jitter"], p["window"]))
    else:
        lines.append("- paced %d, windows %s, delay %s" % (p["pace"], p["windows"], res.get("delay")))
        for j, ln in enumerate(p["links"]):
            lines.append("- link host-join%d: %s" % (j + 1, "direct" if ln is None else json.dumps(ln)))
        for key, ln in sorted((p.get("pairs") or {}).items()):
            lines.append("- link join%s-join%s: %s" % (key[0], key[1], "direct" if ln is None else json.dumps(ln)))
        if p.get("online"):
            lines.append("- online through a local gdl-relay; server links host %s, joiners as above; paths %s" % (
                json.dumps(p.get("host_link")), p.get("paths")))
        lines.append("- mesh %s (protocol %s); events %s; drops %s%s" % (
            p.get("mesh"), res.get("protocol"), p.get("events") or "none", res.get("drops") or "none",
            "; migration lines %s" % res["migration"] if res.get("migration") else ""))
    if res.get("crashed") or res.get("hung"):
        lines.append("- crashed: %s; hung: %s (exit codes %s)" % (res.get("crashed"), res.get("hung"), res["codes"]))
    lines += ["", "First split at frame %s; parts %s; consoles off the reference: %s" % (
        res.get("first"), ", ".join(res.get("parts") or []), res.get("wrong")), ""]
    if res.get("inputs"):
        i = res["inputs"]
        lines.append("First input that differs: frame %d, player %d, on %s: used %s, real %s" % (
            i["frame"], i["player"], i["console"], i["used"], i["real"]))
    if res.get("fields"):
        lines.append("")
        lines.append("First fields apart:")
        for k, v in res["fields"].items():
            lines.append("- %s" % k)
            for x, y in (v or [])[:12]:
                lines.append("    %s\n    %s" % (x, y))
    if res.get("triage"):
        lines += ["", "Triage (%s): %s" % (res.get("class"), "; ".join(res.get("why") or ["matches"])), ""]
        for v, r in res["triage"].items():
            lines.append("- %s (%s): %s" % (v, VARIANTS[v], "error" if not r["ran"] else
                                           "crashed %s" % r["crashed"] if r.get("crashed") else
                                           "hung %s" % r["hung"] if r.get("hung") else
                                           "splits at %s (%s)" % (r["first"], ", ".join(r["parts"] or []))
                                           if r["split"] else "matches"))
    lines += ["", "Each console's folder holds env.json (its exact settings), gdl.log, statehash.txt and "
              "user/ (desync reports); badnet*.log and the badnet command lines are in result.json."]
    with open(os.path.join(out, "repro.md"), "w", newline="\n") as fh:
        fh.write("\n".join(lines) + "\n")


def one(a, seed, slots, lock, results):
    p = trial_params(seed, kind=a.kind, control=a.control)
    if a.trial:
        with open(a.trial) as fh:
            p = json.load(fh)  # a saved trial exactly (its seed's draws may have changed since)
        p.pop("variant", None)
    for kv in a.set or []:
        k, v = kv.split("=", 1)
        try:
            p[k] = json.loads(v)
        except ValueError:
            p[k] = v
    out = os.path.join(a.out, str(seed))
    t0 = time.time()
    res = run_trial(a, p, slots, out)
    known = known_class(p, res)
    if known:
        res["class"], res["why"] = known
    elif res["bad"] and not a.no_triage:
        res["triage"] = triage(a, p, res, slots, out)
        res["class"], res["why"], res["minimal"] = classify(p, res, res["triage"])
    elif res["bad"]:
        res["class"] = "CRASH" if res.get("crashed") else "HANG" if res.get("hung") else "UNTRIAGED"
    row = {"seed": seed, "kind": p["kind"], "players": p["players"], "level": p["level"], "frames": p["frames"],
           "control": p.get("control", False), "ok": res["ok"], "split": res["split"], "bad": res["bad"],
           "crashed": res.get("crashed"), "hung": res.get("hung"), "first": res.get("first"),
           "parts": res.get("parts"), "wrong": res.get("wrong"), "class": res.get("class"),
           "minimal": res.get("minimal"), "codes": res["codes"], "error": res.get("error"),
           "frames_compared": res.get("frames_compared"), "wall": round(time.time() - t0, 1),
           "cant_go_back": res.get("cant_go_back"), "rollbacks": res.get("rollbacks"),
           # The consoles agree with each other but not with the reference.
           "ref_first": min((v for v in (res.get("vs_ref") or {}).values() if v is not None), default=None)}
    if p["kind"] == "sim":
        row["sim"] = "%d:%d w%d" % (p["sim_latency"], p["sim_jitter"], p["window"])
    else:
        row["net"] = {"pace": p["pace"], "windows": p["windows"], "delay": res.get("delay"),
                      "links": p["links"], "pairs": p.get("pairs"), "mesh": p.get("mesh"),
                      "events": p.get("events"), "drops": res.get("drops"), "protocol": res.get("protocol"),
                      "online": p.get("online"), "paths": p.get("paths"), "best": p.get("best"),
                      "terms": res.get("terms"), "handover": res.get("handover"), "replaced": res.get("replaced"),
                      "migration": bool(res.get("migration")), "desync_lines": res.get("desync_lines")}
    keep = res["bad"] or not res["ok"] or a.keep
    if keep:
        with open(os.path.join(out, "result.json"), "w") as fh:
            json.dump(res, fh, indent=1)
        if res["bad"]:
            write_repro(out, p, res)
    else:
        shutil.rmtree(out, ignore_errors=True)
    with lock:
        results.append(row)
        if a.results:
            with open(a.results, "a") as fh:
                fh.write(json.dumps(row) + "\n")
        tag = ("SPLIT %s at %s (%s) %s" % (row["class"], row["first"], ",".join(row["parts"] or []),
                                           "minimal " + ",".join(row["minimal"] or []) if row["minimal"] else "")
               if row["split"] else "%s %s" % (row["class"], row["crashed"] or row["hung"]) if row["bad"]
               else "ok" if row["ok"] else "FAILED %s %s" % (row["codes"], row["error"] or ""))
        print("netstress: seed %d %s %dp %s %d frames: %s (%.0f s)" % (
            seed, p["kind"] + ("-online" if p.get("online") else "") + ("-control" if p.get("control") else ""), p["players"], p["level"], p["frames"],
            tag, row["wall"]), flush=True)
    return row


SMOKE = [(101, "lan"), (102, "sim"), (103, "lan")]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__)
    ap.add_argument("--seed", type=int, action="append", help="run this trial (repeatable)")
    ap.add_argument("--trials", type=int, default=0, help="a campaign of this many seeds from --first")
    ap.add_argument("--first", type=int, default=1)
    ap.add_argument("--hours", type=float, default=0, help="start no new trial after this long")
    ap.add_argument("--kind", choices=("lan", "sim"), default=None, help="only this kind")
    ap.add_argument("--control", action="store_true", help="LAN sessions with no network sim at all")
    ap.add_argument("--smoke", action="store_true", help="three fixed short trials (frames cut to 1,600)")
    ap.add_argument("--jobs", type=int, default=max(2, (os.cpu_count() or 6) // 3),
                    help="game processes at once over all trials (default a third of the cores)")
    ap.add_argument("--trial", metavar="TRIAL_JSON", help="run a saved trial.json as it is (with --seed for the folder)")
    ap.add_argument("--set", action="append", metavar="KEY=VALUE",
                    help="override one of the trial's settings (trial.json's keys; JSON values), for narrowing")
    ap.add_argument("--env", action="append", metavar="GDL_X=V",
                    help="one more setting for every console and the reference (e.g. GDL_STATEHASH_DUMP=A:B)")
    ap.add_argument("--no-triage", action="store_true")
    ap.add_argument("--no-ref", action="store_true")
    ap.add_argument("--keep", action="store_true", help="keep the folders of trials that match")
    ap.add_argument("--timeout", type=int, default=600, help="seconds for one run")
    ap.add_argument("--out", default=os.path.join(WT, "scratch", "netstress"))
    ap.add_argument("--exe", default=os.path.join(WT, "build", "pc64", "RelWithDebInfo", "gdl.exe"))
    ap.add_argument("--relay", default=os.path.join(WT, "scratch", "gdl-relay.exe"),
                    help="gdl-relay for the online trials (server/; without it they run as LAN)")
    ap.add_argument("--disc", default=os.environ.get("GDL_DISC_DIR", r"C:\repos\gdl-port\assets\disc"))
    a = ap.parse_args()
    a.out, a.exe, a.disc, a.relay = (os.path.abspath(x) for x in (a.out, a.exe, a.disc, a.relay))
    os.makedirs(a.out, exist_ok=True)
    a.results = os.path.join(a.out, "results.jsonl")
    if not os.path.isfile(a.exe):
        sys.exit("netstress: no game build at %s (docs/pc64.md)" % a.exe)
    seeds = list(a.seed or [])
    if a.trials:
        seeds += list(range(a.first, a.first + a.trials))
    if a.smoke:
        a.no_triage = True
        a.results = os.path.join(a.out, "smoke.jsonl")
        if os.path.exists(a.results):
            os.remove(a.results)
    if not seeds and not a.smoke:
        ap.error("--seed, --trials or --smoke")
    slots = Slots(a.jobs)
    lock = threading.Lock()
    results = []
    t0 = time.time()
    threads = []
    todo = [(s, None) for s in seeds] if not a.smoke else SMOKE
    pending = list(todo)

    def worker():
        while True:
            with lock:
                if not pending or (a.hours and time.time() - t0 > a.hours * 3600):
                    return
                s, kind = pending.pop(0)
            b = a
            if a.smoke:
                b = argparse.Namespace(**vars(a))
                b.kind, b.set = kind, (a.set or []) + ["frames=1600"]
            try:
                one(b, s, slots, lock, results)
            except Exception as ex:  # a harness bug: note it, go on
                import traceback
                traceback.print_exc()
                with lock:
                    results.append({"seed": s, "ok": False, "split": False, "error": repr(ex)})

    # Enough trials in flight to keep the slots busy (a trial waits for its
    # consoles' slots).
    for _ in range(min(len(todo), max(1, a.jobs // 2))):
        th = threading.Thread(target=worker, daemon=True)
        th.start()
        threads.append(th)
    for th in threads:
        th.join()
    split = [r for r in results if r.get("bad")]
    failed = [r for r in results if not r.get("bad") and not r["ok"]]
    print("netstress: %d trials in %.0f s: %d matched, %d split (%s), %d failed" % (
        len(results), time.time() - t0, len(results) - len(split) - len(failed), len(split),
        ", ".join("%s %d" % (c, sum(1 for r in split if (r.get("class") or "?") == c))
                  for c in sorted({r.get("class") or "?" for r in split})) or "none", len(failed)), flush=True)
    return 1 if split or failed else 0


if __name__ == "__main__":
    sys.exit(main())
