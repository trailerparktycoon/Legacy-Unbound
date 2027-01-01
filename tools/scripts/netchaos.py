#!/usr/bin/env python3
"""Online chaos test: seeded sessions with players joining mid-game, crashing,
coming back, chatting and coming apart, over bad links (docs/netplay.md,
"Chaos test").

netstress.py hunts desyncs in sessions whose players all start together,
with resyncs off. This one plays sessions as players meet them: resyncs and
the live copy on, the delay from the pings and raised when it must be, and
everything about a session drawn from one seed:

- 2 to 4 players at the start, and players joining the game under way while
  a seat is free, one or two of them, at any point;
- a console that crashes (killed without a word), the host's too, and online
  a joiner that comes back to its seat from the same user folder;
- a console that leaves, or goes silent for a blip or for seconds;
- a game state spoiled on purpose on any console (GDL_CANON_SPOIL), with or
  without resync checkpoints: a resync or a live copy must put it right; in
  some, the copy fails and every console must regroup and play again;
- quick chat from everyone, all through the session;
- online through a local gdl-relay (never the public one) or on a LAN, each
  link with its own delay, jitter, loss, duplicates and reordering.

    python3 tools/scripts/netchaos.py --exe <gdl> --relay <gdl-relay> --disc <disc> --seed 17
    python3 tools/scripts/netchaos.py ... --trials 100 --first 1 --minutes 30

What counts as a bug: a crash or a hang; a desync nobody caused; a spoiled
game not mended; consoles whose final state hashes differ; a player who can't
join or come back; a player dropped with nothing happening to it; a wait far
longer than the trial's cuts explain; a console that lost the connection with
nothing happening to it; a phrase shown twice; a regroup nobody asked for, or
one that doesn't reach its second game.

At the end it names the globals that pool words read as places inside of and
the live copy took for data (GDL_CANON_INTERIOR), with the trials each came up
in: one that comes back in many is a pointer canon.c's interior_ok must know.

Output as netstress.py's: scratch/netchaos/<seed>/ for each bad trial
(trial.json, result.json, pads, logs, hashes), a line per trial in
scratch/netchaos/results.jsonl. The network and the machine's timing differ
from run to run, so a seed repeats the plan, not every packet: run a bad one
again a few times (--repeat).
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
import netstress as ns  # noqa: E402

PHRASES = ("Need food!", "Over here", "Wait for me", "Ready", "Good game")
TIMEOUT = 20      # [net] timeout's default, seconds
TIMEOUT_KILL = 6  # in trials where a console crashes, so the drop comes soon
MEND = 900        # frames a spoiled game may take to be back in step
LOBBY = "back to the lobby: the game starts again"
AGAIN = "starting again to join through the new one"


def in_lobby(text):
    """The console's game ended and it started again into its lobby. A
    newcomer whose host went also starts again, but to join
    (docs/netplay-joining.md): it plays on."""
    return text.count(LOBBY) > text.count(AGAIN)


def others_left(p, frame):
    """The first players but the host whom nothing happens to until just
    after `frame`."""
    return sum(1 for i in range(1, p["starters"])
               if not any(ev["who"] == i and ev["at"] <= frame + 300 for ev in p["events"]))


def link(rng, most):
    if rng.random() < 0.15:
        return None
    ln = {"delay": round(rng.uniform(0, most), 1)}
    ln["jitter"] = 0.0 if rng.random() < 0.3 else round(rng.uniform(1, min(30, 5 + ln["delay"])), 1)
    ln["loss"] = 0.0 if rng.random() < 0.4 else round(rng.uniform(0.2, 6), 1)
    ln["dup"] = 0.0 if rng.random() < 0.6 else round(rng.uniform(0.2, 3), 1)
    ln["reorder"] = 0.0 if rng.random() < 0.6 else round(rng.uniform(0.5, 5), 1)
    ln["wifi"] = rng.random() < 0.15
    return ln


def trial_params(seed):
    """Everything about a trial, from its seed."""
    rng = random.Random("netchaos %d" % seed)
    level, wave = rng.choice(ns.LEVELS)
    starters = rng.choice((2, 2, 2, 3, 3, 4))
    late = min(4 - starters, rng.choice((0, 1, 1, 2)))
    n = starters + late
    frames = rng.randrange(3000, 5201)
    online = rng.random() < 0.55
    p = {"seed": seed, "pad_seed": rng.getrandbits(31), "level": level, "wave": "0x%x" % wave, "frames": frames,
         "no_damage": int(rng.random() < 0.6), "starters": starters, "players": n, "online": int(online),
         "windows": [rng.choice((2, 4, 4)) for _ in range(n)],
         "links": [link(rng, 45 if online else 80) for _ in range(n)]}
    if not online:
        p["links"][0] = None  # on a LAN the links are the joiners' to the host
    p["paths"] = [rng.choice(("direct", "direct", "relay", "droppunch")) for _ in range(n)]
    p["late_at"] = sorted(rng.randrange(300, frames - 1500) for _ in range(late))
    p["timeout"] = TIMEOUT
    p["events"] = []
    first = ns.PLAY0 + 200
    # Regroup trials keep to that: the consoles that start a second game
    # must be the ones that were in the first.
    p["regroup"] = int(not late and rng.random() < 0.25)
    if p["regroup"]:
        who = rng.randrange(1, starters)
        p["spoil"] = {"who": who, "frames": [rng.randrange(first, frames - 1000)], "ck": 0}
    else:
        p["spoil"] = None
        if rng.random() < 0.35:
            who = rng.randrange(starters)
            at = rng.randrange(first, frames - MEND)
            p["spoil"] = {"who": who, "frames": [at], "ck": int(rng.random() < 0.5)}
        for _ in range(rng.choice((0, 0, 1, 1, 2))):
            who = 0 if rng.random() < 0.3 else rng.randrange(n)
            if any(ev["who"] == who for ev in p["events"]):
                continue
            lo = first if who < starters else p["late_at"][who - starters] + 600
            if lo >= frames - 700:
                continue
            ev = {"who": who, "at": rng.randrange(lo, frames - 600)}
            ev["what"] = rng.choice(("leave", "cut", "cut", "kill", "kill"))
            if ev["what"] == "cut":
                ev["ms"] = rng.choice((rng.randrange(200, 1800), rng.randrange(2000, 2900), rng.randrange(3100, 5500)))
            if ev["what"] == "kill":
                p["timeout"] = TIMEOUT_KILL
                # Its seat waits five minutes for it, online, while the
                # host that dropped it is there.
                if online and who and ev["at"] < frames - 1500:
                    ev["back_s"] = round(rng.uniform(0.5, 8), 1)
            p["events"].append(ev)
    gone = next((ev for ev in p["events"] if ev["who"] == 0 and ev["what"] != "cut"), None)
    if gone and late and not online:
        # On a LAN a newcomer finds the first host only, and two joiners who
        # each reach the host through a proxy don't learn the other's address
        # once the game runs. So the host goes after everyone is in, and
        # only the last to join has a link of its own.
        gone["at"] = max(gone["at"], p["late_at"][-1] + 900)
        if gone["at"] > frames - 600:
            p["events"].remove(gone)
        else:
            p["links"][:-1] = [None] * (n - 1)
    p["chat"] = []
    for i in range(n):
        at = first if i < starters else p["late_at"][i - starters] + 700
        said = []
        while at < frames - 200 and len(said) < 8 and rng.random() < 0.8:
            said.append([at, rng.randrange(5)])
            at += rng.randrange(60, 900)
        p["chat"].append(said)
    return p


def late_pad(rng, start, end):
    """A player joining mid-game doesn't know its first frame: START and A
    every few seconds (into the game, through the class and the name), then
    play as anyone's."""
    out, f = [], start
    while f < min(end, start + 1500):
        for k, b in enumerate(("START", "A", "UP", "RIGHT", "A", "A", "A")):
            out += [(f + 30 * k, b), (f + 30 * k + 6, "NONE")]
        f += 240 + rng.randrange(60)
    play = [x for x in ns.player_pad(rng, 1, end) if x[0] >= ns.PLAY0]
    return out + [x for x in play if x[0] > f]


def last_frame(path):
    try:
        with open(path, "rb") as fh:
            fh.seek(0, 2)
            fh.seek(max(0, fh.tell() - 400))
            rows = fh.read().split(b"\n")
        return int(rows[-2].split(b" ", 1)[0])
    except (OSError, IndexError, ValueError):
        return 0


class Session:
    """One trial's consoles, network and timeline."""

    def __init__(self, a, p, out):
        self.a, self.p, self.out = a, p, out
        self.helpers, self.runs = [], []
        self.room = None
        self.done = []  # what the timeline did: (seconds, frame, what)
        self.t0 = time.time()

    def helper(self, args, log):
        with open(os.path.join(self.out, log), "w") as fh:
            self.helpers.append(subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=fh,
                                                 stderr=subprocess.STDOUT, creationflags=ns.NOWIN))

    def network(self):
        for _ in range(5):
            self.open_network()
            if not self.port_taken():
                return
            for h in self.helpers:
                h.terminate()
                h.wait()
            self.helpers = []

    def open_network(self):
        p, n = self.p, self.p["players"]
        self.base = netports.free_udp_base(n + 1, ns.PORT_LO, ns.PORT_HI)
        self.tid = netports.test_id()
        if p["online"]:
            self.helper([self.a.relay, "-listen", "127.0.0.1:%d" % self.base, "-log-every", "5s"]
                        # The server keeps a place for the address that had
                        # it, and here every console has the same one: a
                        # newcomer would always be given the last leaver's,
                        # which the game under way turns it away from. So
                        # none is kept, unless a player is to come back.
                        + ([] if any("back_s" in ev for ev in p["events"]) else ["-rejoin-for", "0s"]), "relay.log")
        self.at = []
        for i, ln in enumerate(p["links"]):
            if ln is None:
                self.at.append(self.base)
                continue
            self.at.append(self.base + 1 + i)
            self.helper([sys.executable, os.path.join(SCR, "badnet.py"), "--listen", "127.0.0.1:%d" % self.at[i],
                         "--to", "127.0.0.1:%d" % self.base, "--stats", os.path.join(self.out, "badnet%d.json" % i)]
                        + ns.badnet_args(ln, p["seed"] * 10 + i), "badnet%d.log" % i)
        time.sleep(0.5)

    def start(self, i, again=False):
        p = self.p
        role = ("host" if i == 0 else "join%d" % i) + ("-back" if again else "")
        d = os.path.join(self.out, role)
        e = ns.base_env(self.a, d, p["frames"], p)
        if again:  # the same profile: its rejoin token is in the user folder
            e["GDL_USER_DIR"] = os.path.join(self.out, "join%d" % i, "user")
        e.pop("GDL_NET_RESYNC", None)
        e["GDL_CANON_INTERIOR"] = "1"
        e.update({"GDL_NET_BIND": "127.0.0.1", "GDL_NET_TEST_ID": self.tid, "GDL_NET_PACE": "1",
                  "GDL_NET_TIMEOUT": str(p["timeout"]), "GDL_ROLLBACK_WINDOW": str(p["windows"][i]),
                  "GDL_PAD_SCRIPT": os.path.join(self.out, "pads", "p%d%s.txt" % (i + 1, "-back" if again else "")),
                  "GDL_NET_LOG_OUT": os.path.join(d, "session.gdll")})
        if p["chat"][i]:
            e["GDL_NET_CHAT_AT"] = ",".join("%d:%d" % tuple(x) for x in p["chat"][i])
        sp = p["spoil"]
        if sp and not again:
            if sp["who"] == i:
                # Not GDL_NET_SPOIL: its armour is often put back by the game
                # the next frame, and nothing is left to mend.
                e["GDL_CANON_SPOIL"] = str(sp["frames"][0])
                if p["regroup"]:
                    e["GDL_NET_COPY_FAIL"] = "1"
            if not sp["ck"]:
                e["GDL_ROLLBACK_CK"] = "0"
        if p["regroup"]:
            e["GDL_NET_THEN"] = "-;GDL_FRAMES=600;GDL_STATEHASH=%s%s" % (
                os.path.join(d, "statehash2.txt"), ";GDL_NET_PLAYERS=%d" % p["starters"] if i == 0 else "")
        for ev in p["events"]:
            if ev["who"] == i and not again:
                if ev["what"] == "leave":
                    e["GDL_NET_LEAVE_AT"] = str(ev["at"])
                elif ev["what"] == "cut":
                    e["GDL_NET_CUT"] = "%d:%d" % (ev["at"], ev["ms"])
        if p["online"]:
            path = p["paths"][i]
            e.update({"GDL_NET_RELAY_ONLY": str(int(path == "relay")),
                      "GDL_NET_DROP_PUNCH": str(int(path == "droppunch")),
                      "GDL_NET_SERVER": "127.0.0.1:%d" % self.at[i], "GDL_NET": "join-online" if i else "host-online"})
            if i:
                e["GDL_NET_ROOM"] = self.room or "XXXXXX"
        elif i:
            e.update({"GDL_NET": "join", "GDL_NET_ADDRESS": "127.0.0.1:%d" % self.at[i]})
        else:
            e.update({"GDL_NET": "host", "GDL_NET_PORT": str(self.base)})
        if i == 0:
            e["GDL_NET_PLAYERS"] = str(p["starters"])
        self.runs.append({"role": role, "i": i, "proc": ns.launch(self.a.exe, d, e), "code": None, "dir": d})
        return role

    def port_taken(self):
        """The server or a link's badnet.py found its port in use."""
        return any("ddress already in use" in ns.read(os.path.join(self.out, f))
                   for f in os.listdir(self.out) if f == "relay.log" or f.startswith("badnet"))

    def log(self, role):
        return ns.read(os.path.join(self.out, role, "gdl.log"))

    def until(self, cond, secs):
        end = time.time() + secs
        while time.time() < end:
            r = cond()
            if r:
                return r
            time.sleep(0.1)
        return None

    def note(self, what):
        self.done.append([round(time.time() - self.t0, 1), self.frame(), what])

    def frame(self):
        return max([last_frame(os.path.join(r["dir"], "statehash.txt")) for r in self.runs
                    if r["code"] is None and not r["role"].endswith("-back") and r["i"] < self.p["starters"]] + [0])

    def play(self):
        """The starters, then the timeline, until every console ended."""
        p = self.p
        self.network()
        self.start(0)
        if p["online"]:
            m = self.until(lambda: re.search(r"room code ([A-Z0-9]{6})", self.log("host")), 40)
            self.room = m and m.group(1)
        else:
            time.sleep(0.3)
        for i in range(1, p["starters"]):
            self.start(i)
            self.until(lambda: len(re.findall(r"player \d+ joined", self.log("host"))) >= i, 30)
        todo = [(f, "late", p["starters"] + k, None) for k, f in enumerate(p["late_at"])]
        todo += [(ev["at"], "kill", ev["who"], ev.get("back_s")) for ev in p["events"] if ev["what"] == "kill"]
        todo.sort(key=lambda x: x[0])
        backs = []  # (player, seconds after its drop)
        end = time.time() + self.a.timeout
        while time.time() < end:
            for r in self.runs:
                if r["code"] is None:
                    r["code"] = r["proc"].poll()
                if r["code"] is None and not p["regroup"] and in_lobby(self.log(r["role"])):
                    # Its game ended and it waits for players: nobody comes.
                    r["code"] = "lobby"
                    r["proc"].kill()
                    r["proc"].wait()
            if not todo and not backs and all(r["code"] is not None for r in self.runs):
                break
            if not any(r["code"] is None for r in self.runs):
                break  # everyone is gone before the timeline's end
            f = self.frame()
            while todo and f >= todo[0][0]:
                at, what, i, back = todo.pop(0)
                if what == "late":
                    self.note("join%d joins" % i)
                    self.start(i)
                    continue
                r = next((r for r in self.runs if r["i"] == i), None)
                if r and r["proc"].poll() is None:
                    self.note("%s killed" % r["role"])
                    r["proc"].kill()
                    r["proc"].wait()
                    r["code"] = "killed"
                    if back is not None:
                        backs.append([i, back, None])
            for b in list(backs):
                if b[2] is None:
                    if re.search(r"player %d [^\n]*(?:dropped|out from)" % (b[0] + 1),
                                 "\n".join(self.log(r["role"]) for r in self.runs)):
                        b[2] = time.time() + b[1]
                elif time.time() >= b[2]:
                    backs.remove(b)
                    self.note("join%d comes back" % b[0])
                    self.start(b[0], again=True)
            time.sleep(0.1)
        for r in self.runs:
            if r["code"] is None:
                r["code"] = "timeout"
                r["last"] = last_frame(os.path.join(r["dir"], "statehash.txt"))
                r["proc"].kill()
                r["proc"].wait()
        if p["regroup"]:
            roles = [r["role"] for r in self.runs]
            self.until(lambda: all(self.log(x).count("session stats") >= 2 for x in roles), 150)

    def stop(self):
        for r in self.runs:
            if r["proc"].poll() is None:
                r["proc"].kill()
        # The runs these consoles started of themselves (netstress.py,
        # wait_all_restarts), by the PIDs they logged.
        for r in self.runs:
            for pid in ns.RESTARTED.findall(self.log(r["role"])):
                try:
                    if os.name == "nt":
                        subprocess.run(["taskkill", "/F", "/T", "/PID", pid], stdout=subprocess.DEVNULL,
                                       stderr=subprocess.DEVNULL, creationflags=ns.NOWIN)
                    else:
                        os.kill(int(pid), 9)
                except OSError:
                    pass
        for h in self.helpers:
            h.terminate()
            try:
                h.wait(timeout=10)
            except subprocess.TimeoutExpired:
                h.kill()


def judge(p, s):
    """The trial's bugs, as [kind, text], and what happened."""
    bugs, info = [], {"timeline": s.done}
    roles = [r["role"] for r in s.runs]
    # A watchdog's report ends with the log's last lines again.
    logs = {x: s.log(x).split("gdl: watchdog: no new frame")[0] for x in roles}
    code = {r["role"]: r["code"] for r in s.runs}
    idx = {r["role"]: r["i"] for r in s.runs}
    info["codes"] = code
    if any(netports.refused_by_test_id(t) for t in logs.values()):
        return [["ERROR", "a joiner reached another test run's host"]], info
    if "starting with %d player" % p["starters"] not in logs["host"]:
        return [["START", "the session didn't start with %d players" % p["starters"]]], info
    ev = {e["who"]: e for e in p["events"]}
    host_gone = min([e["at"] for e in p["events"] if e["who"] == 0 and
                     (e["what"] != "cut" or e["ms"] > 2500)] + [10 ** 9])

    for x in roles:
        if ns.crashed(code[x], logs[x]) and code[x] != "killed":
            m = re.search(r"[^\n]*crash[^\n]*", logs[x])
            bugs.append(["CRASH", "%s (exit %s) %s" % (x, code[x], m.group(0)[:200] if m else "")])
        elif code[x] == 73:
            net = [ln for ln in logs[x].splitlines() if "gdl: net:" in ln][-3:]
            bugs.append(["FROZEN", "%s made no frame for 60 s (the watchdog): %s" % (x, " | ".join(net))])
        elif code[x] == "timeout":
            last = next(r.get("last") for r in s.runs if r["role"] == x)
            net = [ln for ln in logs[x].splitlines() if "gdl: net:" in ln][-3:]
            bugs.append(["HANG", "%s at frame %s: %s" % (x, last, " | ".join(net))])

    # A console the others went on without, though nothing happened to it.
    lasts = {x: last_frame(os.path.join(s.out, x, "statehash.txt")) for x in roles}
    for x in roles:
        if idx[x] in ev or x.endswith("-back") or "Connection lost; the session is over" not in logs[x]:
            continue
        on = [y for y in roles if lasts[y] > lasts[x] + 300 and code[y] != "killed"]
        if on:
            bugs.append(["LOST", "%s lost the session at frame %d; %s went on" % (x, lasts[x], ", ".join(on))])

    # Desyncs: only a spoil may cause one, and it must be mended.
    spoiled = sorted(p["spoil"]["frames"]) if p["spoil"] else []
    alltext = "\n".join(logs.values())
    done_spoils = [int(x) for x in re.findall(r"GDL_CANON_SPOIL: frame (\d+)'s state spoiled", alltext)]
    desyncs = sorted({int(x) for x in re.findall(r"DESYNC at frame (\d+)", alltext)})
    mended = sorted({int(x) for x in re.findall(r"back in step \(state hash at frame (\d+) matches", alltext)})
    copies = sorted({int(x) for x in re.findall(r"frame (\d+): the copy is done", alltext)})
    info.update(spoiled=done_spoils, desyncs=desyncs, mended=mended, copies=copies)
    odd = [f for f in desyncs if not done_spoils or f < done_spoils[0]]
    if odd:
        who = sorted(set(re.findall(r"DESYNC at frame %d: (player \d)" % odd[0], alltext)))
        bugs.append(["DESYNC", "at frame %d (%s), nothing spoiled before it; mended %s, copies %s" % (
            odd[0], ", ".join(who), mended, copies)])
    regrouped = "every console goes back to the host's lobby to start again" in alltext
    if regrouped and not p["regroup"]:
        m = re.search(r"net: ([^\n]*): every console goes back", alltext)
        bugs.append(["REGROUP", m.group(1) if m else "?"])
    if p["regroup"] and done_spoils and desyncs:
        if not regrouped:
            bugs.append(["NO-REGROUP", "the copy failed on purpose, but nobody regrouped"])
        for x in roles:
            if logs[x].count("session stats") < 2:
                bugs.append(["NO-REGROUP", "%s didn't end a second game" % x])
        h2 = {x: ns.final_hashes(os.path.join(s.out, x, "statehash2.txt")) for x in roles}
        for x in roles[1:]:
            c = ns.compare(h2["host"], h2[x], 540)
            if c["first"] is not None:
                bugs.append(["SPLIT", "the second game: host and %s differ from frame %d" % (x, c["first"])])

    # Drops, as each console saw them.
    seen = {}
    for x, t in logs.items():
        t, _, second = t.partition(LOBBY)  # the game after a regroup
        for pl, _, f in ns.DROP.findall(second) if p["regroup"] else []:
            if int(f) < 540:  # of its 600; then they end one by one
                bugs.append(["DROPPED", "the second game: %s saw player %s out at frame %s" % (x, pl, f)])
        for pl, _, f in ns.DROP.findall(t) + [(q, "", y) for q, y in ns.OUT_AT.findall(t)]:
            seen.setdefault(int(pl), {}).setdefault(int(f), []).append(x)
    drops = {pl: min(fs) for pl, fs in seen.items() if min(fs) < p["frames"] - 120}
    info["drops"] = drops
    for pl, fs in seen.items():
        early = [f for f in fs if f < p["frames"] - 120]
        if len(early) > (2 if (pl - 1) in ev and ev[pl - 1].get("back_s") is not None else 1):
            bugs.append(["DROP-FRAMES", "player %d dropped at different frames: %s" % (pl, {f: fs[f] for f in early})])
        if early and (pl - 1) not in ev:
            bugs.append(["DROPPED", "player %d dropped at frame %d with nothing happening to it" % (pl, min(early))])

    # Joining and coming back.
    joins = {}
    for r in s.runs:
        x = r["role"]
        if r["i"] < p["starters"] and not x.endswith("-back"):
            continue
        t = logs[x]
        # The last of each: a newcomer whose host went has joined twice.
        live = re.findall(r"caught up at frame (\d+): playing live", t)
        from_ = re.findall(r"pads count from frame (\d+)", t)
        joins[x] = {"from": int(from_[-1]) if from_ else None, "live": int(live[-1]) if live else None}
        if x.endswith("-back"):
            other = "returns with the session's saved character history" not in logs["host"]
            joins[x]["own_seat"] = not other
        if live or code[x] == "killed":
            continue
        at = next((f for _, f, w in s.done if w.startswith(x.replace("-back", "") + (
            " comes back" if x.endswith("-back") else " joins"))), 0)
        joins[x]["asked"] = at
        why = re.findall(r"gdl: net: ([^\n]*)", t)
        during = at <= host_gone <= at + 400  # its host went while it was joining: it joins again by itself
        if (host_gone if during else at) + 1200 > p["frames"]:
            joins[x]["note"] = "too near the end to say"
        elif at >= host_gone - 60 and (not p["online"] or x.endswith("-back")):
            joins[x]["note"] = "the host it knew is gone: refused, as documented"
        elif during and others_left(p, host_gone) < 2:
            joins[x]["note"] = "the host went while it was joining, and too few were left to go on"
        else:
            bugs.append(["JOIN", "%s asked at frame %d and never played live: %s" % (x, at, " | ".join(why[-3:]))])
        joins[x]["alone"] = True
    info["joins"] = joins

    # Long waits.
    cut = max([e.get("ms", 0) for e in p["events"]] + [0])
    if any(e["what"] == "kill" for e in p["events"]):
        cut += p["timeout"] * 1000
    longest = {}
    for x, t in logs.items():
        m = re.search(r"session stats \(\w+\):.*?longest (\d+) ms\);", t)
        if m:
            longest[x] = int(m.group(1))
    info["longest_wait"] = longest
    over = {x: ms for x, ms in longest.items() if ms > 6000 + cut}
    if over:
        bugs.append(["STALL", "waits of %s ms, the trial's own explain %d" % (over, cut)])

    # Chat: shown at most as often as said, and on every console present.
    missed = 0
    for i, said in enumerate(p["chat"]):
        for ph in range(5):
            n = sum(1 for _, q in said if q == ph)
            for x in roles:
                k = logs[x].count("quick chat: player %d: %s" % (i + 1, PHRASES[ph]))
                missed += max(0, n - k)
                if k > n and not any(r.endswith("-back") and idx[r] == i for r in roles):
                    bugs.append(["CHAT", "%s showed player %d's \"%s\" %d times, said %d" % (
                        x, i + 1, PHRASES[ph], k, n)])
    info["chat_missed"] = missed

    # The final hashes of every two consoles, but where a spoiled game was
    # being mended, and only as long as each was in the session.
    hashes = {x: ns.final_hashes(os.path.join(s.out, x, "statehash.txt")) for x in roles}
    skip = []
    for f in done_spoils:
        back = [m for m in mended + copies if m > f]
        if back:
            skip.append((f - 1, max(m for m in back if m <= back[0] + 200 or m <= max(back)) + 12))
        elif not desyncs:
            # Undone (a rollback past it), or nobody noticed: then the
            # hashes after this say so.
            skip.append((f - 1, f + 150))
            info["spoil_unseen"] = f
        elif not p["regroup"]:
            last = max((max(h) for h in hashes.values() if h), default=0)
            skip.append((f - 1, 10 ** 9))
            alone = len([x for x in roles if hashes[x] and max(hashes[x]) > f + MEND]) < 2
            if last > f + MEND and not alone:
                bugs.append(["NOT-MENDED", "spoiled at %d, desyncs %s, nothing back in step by %d" % (
                    f, desyncs, last)])
    first = None
    compared = 0
    for a in range(len(roles)):
        for b in range(a + 1, len(roles)):
            x, y = roles[a], roles[b]
            hx, hy = hashes[x], hashes[y]
            if any(joins.get(r, {}).get("alone") for r in (x, y)):
                continue  # refused, it played on by itself
            if not hx or not hy:
                continue
            upto = min(max(hx), max(hy), p["frames"]) - 60
            for r in (x, y):
                pl = idx[r] + 1
                if pl in drops and not r.endswith("-back"):
                    upto = min(upto, drops[pl] - 10)
            keep = [f for f in hx if f in hy and f <= upto and not any(lo <= f <= hi for lo, hi in skip)]
            compared = max(compared, len(keep))
            bad = sorted(f for f in keep if hx[f] != hy[f])
            if bad and (first is None or bad[0] < first[0]):
                parts = [ns.PARTS[k] for k in range(1, len(ns.PARTS)) if hx[bad[0]][k] != hy[bad[0]][k]]
                first = (bad[0], x, y, parts, len(bad))
    info["frames_compared"] = compared
    if first and not p["regroup"]:
        bugs.append(["SPLIT", "%s and %s differ from frame %d (%s), %d frames" % (
            first[1], first[2], first[0], ", ".join(first[3]), first[4])])
    if p["regroup"] and first and first[0] < (done_spoils or [0])[0] - 1:  # the spoil shows a frame early
        bugs.append(["SPLIT", "%s and %s differ from frame %d (%s)" % (first[1], first[2], first[0], first[3])])
    info["hosts"] = {x: [int(a or b) for a, b in ns.NEW_HOST.findall(t)] for x, t in logs.items()
                     if ns.NEW_HOST.search(t)}
    info["delays"] = re.findall(r"delay (?:goes to|is now) (\d+) frames", logs["host"])
    return bugs, info


def run_trial(a, p, slots, out):
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(os.path.join(out, "pads"))
    with open(os.path.join(out, "trial.json"), "w") as fh:
        json.dump(p, fh, indent=1)
    rng = random.Random(p["pad_seed"])
    for i in range(p["players"]):
        r = random.Random(rng.getrandbits(31) + i)
        what = "netchaos seed %d: player %d's pads" % (p["seed"], i + 1)
        if i < p["starters"]:
            pad = ns.player_pad(r, i, p["frames"])
        else:
            pad = late_pad(r, p["late_at"][i - p["starters"]], p["frames"])
        ns.write_script(os.path.join(out, "pads", "p%d.txt" % (i + 1)), pad, 0, what)
        for ev in p["events"]:
            if ev["who"] == i and ev.get("back_s") is not None:
                ns.write_script(os.path.join(out, "pads", "p%d-back.txt" % (i + 1)),
                                late_pad(r, ev["at"], p["frames"]), 0, what + ", back")
    k = slots.take(p["players"])
    s = Session(a, p, out)
    try:
        s.play()
        if "can't open a UDP socket" in s.log("host"):  # another run took the port meanwhile
            s.stop()
            for r in s.runs:  # its state hashes would read as the new run's frames
                shutil.rmtree(r["dir"], ignore_errors=True)
            s = Session(a, p, out)
            s.play()
    finally:
        s.stop()
        slots.give(k)
    bugs, info = judge(p, s)
    info["refused"] = sorted(set(re.findall(r"canon: interior refused (\S+?)\+0x", "\n".join(
        s.log(r["role"]) for r in s.runs))))
    res = {"bugs": bugs, "info": info, "wall": round(time.time() - s.t0, 1)}
    with open(os.path.join(out, "result.json"), "w") as fh:
        json.dump(res, fh, indent=1)
    return res


def plan(p):
    """A trial in a few words."""
    w = ["%dp" % p["starters"] + ("+%d late" % (p["players"] - p["starters"]) if p["late_at"] else ""),
         p["level"], "online" if p["online"] else "lan", "%d frames" % p["frames"]]
    w += ["%s player %d at %d%s" % (e["what"], e["who"] + 1, e["at"], " and back" if "back_s" in e else
                                    " for %d ms" % e["ms"] if "ms" in e else "") for e in p["events"]]
    if p["spoil"]:
        w.append("%s player %d at %s%s" % ("regroup after" if p["regroup"] else "spoil", p["spoil"]["who"] + 1,
                                           p["spoil"]["frames"], "" if p["spoil"]["ck"] else " no checkpoints"))
    return ", ".join(w)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__)
    ap.add_argument("--seed", type=int, action="append", help="run this trial (repeatable)")
    ap.add_argument("--repeat", type=int, default=1, help="each --seed and --trial this many times")
    ap.add_argument("--trials", type=int, default=0, help="this many seeds from --first")
    ap.add_argument("--first", type=int, default=1)
    ap.add_argument("--minutes", type=float, default=0, help="start no new trial after this long")
    ap.add_argument("--trial", action="append", default=[], metavar="TRIAL_JSON",
                    help="run a saved trial.json as it is (a seed's draws change as this grows)")
    ap.add_argument("--set", action="append", metavar="KEY=JSON", help="override one of the trial's settings")
    ap.add_argument("--env", action="append", metavar="GDL_X=V", help="one more setting for every console")
    ap.add_argument("--jobs", type=int, default=max(4, (os.cpu_count() or 8) // 2),
                    help="game processes at once over all trials (default half the cores)")
    ap.add_argument("--timeout", type=int, default=480, help="seconds for one trial")
    ap.add_argument("--keep", action="store_true", help="keep the folders of clean trials too")
    ap.add_argument("--plan", action="store_true", help="print the trials, run nothing")
    ap.add_argument("--out", default=os.path.join(WT, "scratch", "netchaos"))
    ap.add_argument("--exe", default=os.path.join(WT, "build", "mac", "gdl"))
    ap.add_argument("--relay", default=os.path.join(WT, "scratch", "gdl-relay"))
    ap.add_argument("--disc", default=os.environ.get("GDL_DISC_DIR", os.path.join(WT, "assets", "disc")))
    a = ap.parse_args()
    a.out, a.exe, a.relay, a.disc = (os.path.abspath(x) for x in (a.out, a.exe, a.relay, a.disc))
    todo = [(s, k) for s in a.seed or [] for k in range(a.repeat)]
    todo += [(s, 0) for s in range(a.first, a.first + a.trials)]
    saved = {}
    for path in a.trial:
        with open(path) as fh:
            t = json.load(fh)
        saved[t["seed"]] = t
        todo += [(t["seed"], k) for k in range(a.repeat)]
    if not todo:
        ap.error("--seed, --trials or --trial")
    if a.plan:
        for s, _ in todo:
            print("seed %d: %s" % (s, plan(saved.get(s) or trial_params(s))))
        return 0
    for what, path in (("game build", a.exe), ("gdl-relay", a.relay)):
        if not os.path.isfile(path):
            sys.exit("netchaos: no %s at %s" % (what, path))
    if sys.platform == "darwin":
        os.environ.setdefault("SDL_VIDEODRIVER", "offscreen")
    os.makedirs(a.out, exist_ok=True)
    slots, lock, rows, t0 = ns.Slots(a.jobs), threading.Lock(), [], time.time()
    pending = list(todo)

    def worker():
        while True:
            with lock:
                if not pending or (a.minutes and time.time() - t0 > a.minutes * 60):
                    return
                seed, k = pending.pop(0)
            p = json.loads(json.dumps(saved[seed])) if seed in saved else trial_params(seed)
            for kv in a.set or []:
                key, v = kv.split("=", 1)
                p[key] = json.loads(v)
            out = os.path.join(a.out, "%d" % seed + ("-%d" % k if k else ""))
            try:
                res = run_trial(a, p, slots, out)
            except Exception as ex:  # a harness bug: note it, go on
                import traceback
                traceback.print_exc()
                res = {"bugs": [["ERROR", repr(ex)]], "info": {}, "wall": 0}
            if not res["bugs"] and not a.keep:
                shutil.rmtree(out, ignore_errors=True)
            with lock:
                rows.append(res)
                with open(os.path.join(a.out, "results.jsonl"), "a") as fh:
                    fh.write(json.dumps(dict(res, seed=seed, plan=plan(p))) + "\n")
                print("netchaos: seed %d (%s): %s (%.0f s)" % (
                    seed, plan(p), "; ".join("%s %s" % tuple(b) for b in res["bugs"]) or "ok", res["wall"]),
                    flush=True)

    threads = [threading.Thread(target=worker, daemon=True) for _ in range(min(len(todo), max(1, a.jobs // 2)))]
    for th in threads:
        th.start()
    for th in threads:
        th.join()
    bad = [r for r in rows if r["bugs"]]
    kinds = sorted({b[0] for r in bad for b in r["bugs"]})
    print("netchaos: %d trials in %.0f s: %d clean, %d with bugs (%s)" % (
        len(rows), time.time() - t0, len(rows) - len(bad), len(bad),
        ", ".join("%s %d" % (k, sum(any(b[0] == k for b in r["bugs"]) for r in bad)) for k in kinds) or "none"),
        flush=True)
    seen = {}
    for r in rows:
        for name in r["info"].get("refused", []):
            seen[name] = seen.get(name, 0) + 1
    if seen:
        print("netchaos: pool words inside a global, copied as data: " + ", ".join(
            "%s (%d trials)" % x for x in sorted(seen.items(), key=lambda x: -x[1])[:20]), flush=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
