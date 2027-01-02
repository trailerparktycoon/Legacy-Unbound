#!/usr/bin/env python3
"""Joining, leaving and coming back mid-game, whole sessions of the game's
own network and save code with a small game in place of the real one
(src/platform/xdk/xapi/tests/test_session.c), so no game files are needed.

    python tools/scripts/net_rejoin.py --exe build/host/src/platform/xdk/xapi/xapi_session [--relay gdl-relay]

Each case starts consoles as processes on this machine, stops some and
starts others, and passes when every console still in played the same game
(its state at every 10th frame), no console's disk holds another player's
character, and each has its own player's last saves. Cases over the
internet play go through a local gdl-relay and are left out without
--relay. Output in scratch/runs/net_rejoin/<case>/.
Exit 0 when every case passes.
"""
import argparse
import os
import re
import shutil
import signal
import subprocess
import sys
import time

SCR = os.path.dirname(os.path.abspath(__file__))
WT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
import netports  # noqa: E402


class Stop(Exception):
    """A step didn't happen: the case can't go on."""


class Case:
    """One session: its consoles by name, each with its own folder."""

    def __init__(self, a, name, online):
        self.a, self.name, self.online, self.frames = a, name, online, a.frames
        self.out = os.path.join(a.out, name)
        shutil.rmtree(self.out, ignore_errors=True)
        os.makedirs(self.out)
        self.old = set()  # consoles that run --other in this case
        self.port = netports.free_udp_base(2)
        self.procs, self.fails, self.code = {}, [], None
        self.relay = None
        if online:
            log = open(os.path.join(self.out, "relay.log"), "w")
            self.relay = subprocess.Popen([a.relay, "-listen", "127.0.0.1:%d" % (self.port + 1),
                                           "-members-per-ip", "0", "-packets-per-ip", "0"] + a.relay_args,
                                          stdout=log, stderr=subprocess.STDOUT)

    def dir(self, who):
        return os.path.join(self.out, who)

    def log(self, who, every=False):
        """who's log since it last started; every: all its runs'."""
        try:
            with open(os.path.join(self.dir(who), "log.txt"), errors="replace") as f:
                text = f.read()
        except OSError:
            return ""
        return text if every else text[text.rfind("==== "):]

    def start(self, who, role, name=None, run=0, **extra):
        """Starts console `who`: role host or join, or the settings a game
        that starts itself again was given."""
        d = self.dir(who)
        os.makedirs(d, exist_ok=True)
        env = {k: v for k, v in os.environ.items() if not k.startswith(("GDL_", "SESSION_"))}
        env.update(GDL_HEADLESS="1", GDL_FIXED_CLOCK="1", SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy",
                   GDL_USER_DIR=os.path.join(d, "user"), GDL_CONFIG=os.path.join(d, "gdl.ini"),
                   GDL_NET_BIND="127.0.0.1", GDL_NET_PACE="0", GDL_NET_READY="1", GDL_NET_TIMEOUT="8",
                   SESSION_NAME=(name or who).upper(), SESSION_FRAMES=str(self.frames),
                   SESSION_STATES=os.path.join(d, "states%s.txt" % (run or "")))
        os.makedirs(env["GDL_USER_DIR"], exist_ok=True)
        if self.online:
            env.update(GDL_NET=role if "-" in role else role + "-online", GDL_NET_SERVER="127.0.0.1:%d" % (self.port + 1),
                       GDL_NET_PORT="0")
            if role == "join":
                env["GDL_NET_ROOM"] = self.code
        else:
            env.update(GDL_NET=role, GDL_NET_PORT=str(self.port),
                       GDL_NET_ADDRESS="127.0.0.1:%d" % self.port)
        env.update({k: str(v) for k, v in extra.items()})
        log = open(os.path.join(d, "log.txt"), "a")
        log.write("==== %s: %s\n" % (who, " ".join("%s=%s" % (k, env[k]) for k in sorted(env)
                                                    if k.startswith(("GDL_NET", "SESSION")))))
        log.flush()
        self.procs[who] = subprocess.Popen([self.a.other if who in self.a.other_is or who in self.old else self.a.exe], env=env, stdout=log, stderr=subprocess.STDOUT)

    def wait(self, who, pattern, secs=60, count=1):
        """Waits for the count-th match of pattern in who's log."""
        end = time.time() + secs
        while time.time() < end:
            m = re.findall(pattern, self.log(who), re.M)
            if len(m) >= count:
                return m[count - 1]
            if self.procs[who].poll() is not None and len(re.findall(pattern, self.log(who), re.M)) < count:
                self.fail("%s ended (%s) before \"%s\"" % (who, self.procs[who].returncode, pattern))
                raise Stop
            time.sleep(0.02)
        self.fail("%s: no \"%s\" in %d s" % (who, pattern, secs))
        raise Stop

    def fail(self, what):
        self.fails.append(what)
        print("  %s: FAIL %s" % (self.name, what))

    def begin(self, players, leave={}, host={}, clock={}, every={}):
        """The host and joiners `players`, all in when the game starts; who
        leaves it at which frame; settings for the host; whose clock runs at
        how many percent; settings for every console."""
        self.start(players[0], "host", GDL_NET_PLAYERS=len(players), GDL_NET_LEAVE_AT=leave.get(players[0], 0),
                   **every, **host)
        if self.online:
            self.code = self.wait(players[0], r"room code ([A-Z0-9]{6})")
        else:
            self.wait(players[0], r"(hosting|waiting for|port)", 10)
        for p in players[1:]:
            self.start(p, "join", GDL_NET_LEAVE_AT=leave.get(p, 0), SESSION_CLOCK=clock.get(p, 100), **every)
            self.wait(p, r"in: this console is player (\d)")
        for p in players:
            self.wait(p, r"session: frame 0: player 1 starts")

    def frame(self, who):
        """The last frame who wrote its state at."""
        m = re.findall(r"^(\d+) ", self.states(who), re.M)
        return int(m[-1]) if m else -1

    def states(self, who, run=0):
        try:
            with open(os.path.join(self.dir(who), "states%s.txt" % (run or ""))) as f:
                return f.read()
        except OSError:
            return ""

    def quit(self, who):
        """who's process ends on its own (a leave) within a few seconds."""
        try:
            self.procs[who].wait(20)
        except subprocess.TimeoutExpired:
            self.fail("%s didn't stop" % who)
            self.procs[who].kill()

    def kill(self, who):
        self.procs[who].kill()
        self.procs[who].wait()

    def again(self, who, run):
        """who's game ends saying what its next run does: starts that run, as
        the game itself does (net_title.c)."""
        n = self.wait(who, r"session: over at frame \d+, code \d+, next (\S+)", 40)
        self.quit(who)
        if n == "-":
            self.fail("%s went back to its start screen" % who)
            raise Stop
        mode, *rest = n.split(";")
        self.start(who, mode, run=run, **dict(x.split("=", 1) for x in rest))

    def finish(self, stay, runs={}):
        """Waits for the consoles in `stay`, then compares."""
        for p in stay:
            # As long as it goes on: Windows plays the frames slower.
            size, since = -1, time.time()
            while self.procs[p].poll() is None and time.time() - since < 40:
                now = os.path.getsize(os.path.join(self.dir(p), "log.txt"))
                if now != size:
                    size, since = now, time.time()
                time.sleep(0.2)
            if self.procs[p].poll() is None:
                self.fail("%s never finished" % p)
                self.procs[p].kill()
                self.procs[p].wait()
            if "session: played %d frames" % self.frames not in self.log(p):
                self.fail("%s didn't play to the end (code %s)" % (p, self.procs[p].returncode))
        want = None
        for p in stay:
            run = runs.get(p, 0)
            st = dict(re.findall(r"^(\d+) ([0-9a-f]{16})$", self.states(p, run), re.M))
            if want is None:
                want, first = st, p
                continue
            both = sorted(set(want) & set(st), key=int)
            bad = [f for f in both if want[f] != st[f]]
            if len(both) < self.frames // 10:
                self.fail("%s and %s have only %d states in common" % (first, p, len(both)))
            if bad:
                self.fail("%s's game differs from %s's from frame %s on" % (p, first, bad[0]))
        for p in os.listdir(self.out):
            log = self.log(p, every=True)
            for bad in sorted(set(re.findall(r"(?m)^.*(?:disk BAD|DESYNC|CHECK|Sanitizer|history forked|didn't go in).*$", log))):
                self.fail("%s: %s" % (p, bad.strip()))

    def end(self):
        for p in self.procs.values():
            if p.poll() is None:
                p.kill()
                p.wait()
        if self.relay:
            self.relay.kill()
            self.relay.wait()
        print("%-24s %s" % (self.name, "FAIL" if self.fails else "PASS"))
        return not self.fails


STARTS = r"session: frame (\d+): player %d starts, saves [0-9A-F]+, this console's"


def seat_reused(c):
    """Player 4 leaves; another console takes its seat, leaves too, and a
    third takes it. The third plays both the others' frames again. (With no
    other seat free: a server prefers one no one has had.)"""
    c.begin(["anna", "bob", "fay"])
    c.start("cid", "join", GDL_NET_LEAVE_AT=700)
    c.wait("cid", STARTS % 4)
    c.wait("anna", r"session: frame \d+: player 4 is out")
    c.start("dot", "join", GDL_NET_LEAVE_AT=1500)
    c.wait("dot", STARTS % 4)
    c.wait("anna", r"session: frame \d+: player 4 is out", count=2)
    c.start("eve", "join")
    c.wait("eve", STARTS % 4)
    c.finish(["anna", "bob", "fay", "eve"])


def four_played(c):
    """All four places played from the start: one player leaves and comes
    back as itself, with the characters it saved, then another leaves for
    good and a new console takes its place."""
    c.begin(["anna", "bob", "cid", "dot"], leave={"bob": 500, "cid": 1300})
    c.wait("anna", r"session: frame \d+: player 2 is out")
    c.quit("bob")
    c.start("bob", "join", run=1)
    c.wait("bob", STARTS % 2)
    c.wait("anna", r"session: frame \d+: player 3 is out")
    c.start("eve", "join")
    c.wait("eve", STARTS % 3)
    c.finish(["anna", "bob", "dot", "eve"], {"bob": 1})


def others_first(c):
    """The other joiner leaves, then the host, and the last joiner plays on
    alone: its log still says once how the other joiner's pads came."""
    c.begin(["anna", "bob", "cid"], leave={"bob": 890, "anna": 900})
    c.finish(["cid"])
    said = re.findall(r"mesh: player 2: \d+ packets heard.*came before the merged pads for (\d+) frames", c.log("cid"))
    if len(said) != 1 or int(said[0]) < 600:
        c.fail("cid says %s of player 2's pads (once, 600 frames or more, wanted)" % (said or "nothing"))


def dropped(c):
    """Four places played and one console crashes. On a LAN it comes back
    as a new player. Online its place is kept for it: another console hears
    so, and it takes the place back with its game's history. Then the same
    again for a player who joined mid-game, in a place another one had."""
    c.begin(["anna", "bob", "cid", "dot"], leave={"cid": 500})
    c.wait("anna", r"session: frame \d+: player 3 is out")
    c.start("eve", "join")
    c.wait("eve", STARTS % 3)
    for who, seat in (("bob", 2), ("eve", 3)):
        time.sleep(0.5)
        c.kill(who)
        c.wait("anna", r"player %d dropped: nothing heard" % seat)
        if c.online:
            c.start("fay", "join")
            c.wait("fay", r"the only place left in the game is kept for a player")
            c.quit("fay")
        c.start(who, "join", run=1)
        c.wait(who, STARTS % seat)
        if c.online:
            c.wait("anna", r"player %d returns with the session's saved character history" % seat)
    c.finish(["anna", "bob", "dot", "eve"], {"bob": 1, "eve": 1})


def host_gone(stage, leave=False):
    """The host goes while a fourth player joins, with the join at `stage`
    (GDL_NET_LATE_END): the two others go on, and the newcomer gets in
    through the new host by itself. Its game starts again for that once it
    has started (3); with its first frame set (4) or played (5) the new host
    takes it over as it is."""
    def run(c):
        c.begin(["anna", "bob", "cid"], host=dict(GDL_NET_LATE_END="%d%s" % (stage, ":leave" if leave else "")))
        while c.frame("anna") < 600:
            time.sleep(0.05)
        c.start("dot", "join")
        c.wait("bob", r"this console \(player 2\) is the host now")
        runs = {}
        if stage == 3:
            c.again("dot", 1)
            runs["dot"] = 1
        if stage == 4:
            c.wait("bob", r"player 4 was joining when the host went")
        c.wait("dot", STARTS % 4, 40)
        c.finish(["bob", "cid", "dot"], runs)
    return run


def host_back(how, went_on):
    """The host isn't gone, only silent while a fourth player joins: its
    whole console stands still long enough to be replaced (hang), or only
    its link to the newcomer does (mute). The newcomer gets in all the same,
    through whoever is the host then."""
    def run(c):
        c.frames = max(c.frames, 6000)
        c.begin(["anna", "bob", "cid"], host=dict(GDL_NET_LATE_END="3:" + how, GDL_NET_TIMEOUT=20))
        while c.frame("anna") < 600:
            time.sleep(0.05)
        c.start("dot", "join", GDL_NET_TIMEOUT=20)
        c.again("dot", 1)
        c.wait("dot", STARTS % 4, 40)
        c.finish(["bob", "cid", "dot"] + ["anna"] * (not went_on), {"dot": 1})
    return run


def host_crash_other(c):
    """The host and the console joining crash together; a third console
    then joins through the new host, in the seat meant for the other: its
    own characters play, not those that had already gone out."""
    c.begin(["anna", "bob", "cid"], host=dict(GDL_NET_LATE_END=3))
    while c.frame("anna") < 600:
        time.sleep(0.05)
    c.start("dot", "join")
    c.procs["anna"].wait(40)
    at = [c.wait("dot", r"player %d is at ([0-9.]+:\d+)" % k) for k in (2, 3)]
    c.kill("dot")
    c.wait("bob", r"this console \(player 2\) is the host now")
    c.start("eve", "join", GDL_NET_REJOIN=",".join(["1"] + at), SESSION_CHARS=5)
    c.wait("eve", STARTS % 4, 40)
    c.finish(["bob", "cid", "eve"])


def old_host_back(leave):
    """The host leaves or crashes and the others play on; then it joins
    again as a new player, in a place of the others' that is free, and
    another console gets its own. Then the game is full."""
    def run(c):
        c.begin(["anna", "bob", "cid"], leave={"anna": 500} if leave else {})
        at = c.wait("anna", r"player 2 joined from ([0-9.]+:\d+)") if not c.online else None
        extra = {} if c.online else dict(GDL_NET_ADDRESS=at)
        if leave:
            c.quit("anna")
        else:
            while c.frame("anna") < 500:
                time.sleep(0.05)
            c.kill("anna")
        c.wait("bob", r"this console \(player 2\) is the host now")
        if c.online:
            c.wait("bob", r"the server moved the room's host to this console")
        c.start("anna", "join", run=1, **extra)
        c.wait("anna", STARTS % 4)
        c.start("dot", "join", **extra)
        c.wait("dot", STARTS % 1)
        c.start("eve", "join", **extra)
        c.wait("eve", r"the host is full|no free place|room is full")
        c.finish(["bob", "cid", "anna", "dot"], {"anna": 1})
    return run


def host_goes(c, who, next_host, leave):
    """The host `who` ends (a leave set with GDL_NET_LEAVE_AT, or a crash);
    what a console joining then needs to find the next one on a LAN."""
    n = {"bob": 2, "anna": 1}[next_host]
    c.quit(who) if leave else c.kill(who)
    c.wait(next_host, r"this console \(player %d\) is the host now" % n)
    if c.online:
        c.wait(next_host, r"the server moved the room's host to this console")


def first_seat(leave):
    """Four players, and the host leaves or crashes: it comes back in its own
    place, the only free one, as player 1 and not the host. Then the new host
    goes too: player 1, the lowest, is the host again, and the one who went
    comes back to a game with the first place's two players in its log."""
    def run(c):
        c.frames = max(c.frames, 5000)
        c.begin(["anna", "bob", "cid", "dot"], leave={"anna": 500, "bob": 2600} if leave else {})
        extra = {} if c.online else dict(GDL_NET_ADDRESS=c.wait("anna", r"player 2 joined from ([0-9.]+:\d+)"))
        while not leave and c.frame("anna") < 500:
            time.sleep(0.05)
        host_goes(c, "anna", "bob", leave)
        c.start("anna", "join", run=1, **extra)
        c.wait("anna", STARTS % 1)
        if not c.online:
            extra = dict(GDL_NET_ADDRESS=c.wait("bob", r"player 1 \(joining\) now sends from ([0-9.]+:\d+)|([0-9.]+:\d+) joins the game under way as player 1")[1])
        while not leave and c.frame("bob") < 2600:
            time.sleep(0.05)
        host_goes(c, "bob", "anna", leave)
        c.start("bob", "join", run=1, **extra)
        c.wait("bob", STARTS % 2)
        c.finish(["anna", "cid", "dot", "bob"], {"anna": 1, "bob": 1})
    return run


def first_seat_reused(c):
    """Player 1's place has a second player, who leaves, then a third; the
    last one to join plays all three's frames again."""
    c.frames = max(c.frames, 5000)
    c.begin(["anna", "bob", "cid", "dot"], leave={"anna": 500, "dot": 2800})
    extra = {} if c.online else dict(GDL_NET_ADDRESS=c.wait("anna", r"player 2 joined from ([0-9.]+:\d+)"))
    host_goes(c, "anna", "bob", True)
    c.start("eve", "join", GDL_NET_LEAVE_AT=1700, **extra)
    c.wait("eve", STARTS % 1)
    c.quit("eve")
    c.start("fay", "join", SESSION_CHARS=5, **extra)
    c.wait("fay", STARTS % 1)
    c.wait("bob", r"session: frame \d+: player 4 is out")
    c.start("gus", "join", **extra)
    c.wait("gus", STARTS % 4)
    c.finish(["bob", "cid", "fay", "gus"])


def first_seat_old(who):
    """One console runs the other build (--other, without the first place for
    others): a player in the game, or the one joining. Player 1's place stays
    closed, as in that build. Without it there the place is given, and then
    the other build can't come in any more."""
    def run(c):
        c.old = {who}
        c.frames = max(c.frames, 6000)
        c.begin(["anna", "bob", "cid", "dot"], leave={"anna": 500, "dot": 3000})
        extra = {} if c.online else dict(GDL_NET_ADDRESS=c.wait("anna", r"player 2 joined from ([0-9.]+:\d+)"))
        host_goes(c, "anna", "bob", True)
        c.start("eve", "join", **extra)
        c.wait("eve", r"the host is full")
        c.quit("eve")
        if who != "cid":
            c.start("fay", "join", **extra)
            c.wait("fay", STARTS % 1)
            c.wait("bob", r"session: frame \d+: player 4 is out")
            c.start("eve", "join", run=1, **extra)
            c.wait("eve", r"the host has another build")
            c.finish(["bob", "cid", "fay"])
        elif c.online:
            # The server keeps the place it gave for five minutes, by address:
            # every console's here.
            c.finish(["bob", "cid"])
        else:
            c.wait("bob", r"session: frame \d+: player 4 is out")
            c.start("eve", "join", run=1, **extra)
            c.wait("eve", STARTS % 4)
            c.finish(["bob", "cid", "eve"], {"eve": 1})
    return run


def votes(c):
    """The host crashes in a relayed game of four, where the joiners hear
    nothing of each other before the vote. Player 4 notices first. It waits
    for the others' votes: only player 2, the lowest, claims the place."""
    c.begin(["anna", "bob", "cid", "dot"], clock={"dot": 105}, every=dict(GDL_NET_RELAY_ONLY=1))
    while c.frame("anna") < 300:
        time.sleep(0.05)
    c.kill("anna")
    c.wait("bob", r"this console \(player 2\) is the host now")
    for p in ("cid", "dot"):
        if "claiming the host's place" in c.log(p):
            c.fail("%s claimed the host's place before the others' votes were in" % p)
    c.finish(["bob", "cid", "dot"])


def alone(c):
    """The host crashes with one other player in the game: that one goes on
    alone after the timeout, and someone new can join."""
    c.begin(["anna", "bob"], every=dict(GDL_NET_TIMEOUT=12))
    at = c.wait("anna", r"player 2 joined from ([0-9.]+:\d+)") if not c.online else None
    while c.frame("anna") < 500:
        time.sleep(0.05)
    c.kill("anna")
    c.wait("bob", r"this console \(player 2\) is the host now")
    if c.online:
        c.wait("bob", r"the server moved the room's host to this console")
    c.start("dot", "join", **({} if c.online else dict(GDL_NET_ADDRESS=at)))
    c.wait("dot", STARTS % 3)
    c.finish(["bob", "dot"])


def alone_joining(c):
    """The same while a third console is getting the game: it joins again
    by itself, through the player who is left."""
    c.frames = max(c.frames, 5000)
    c.begin(["anna", "bob"], host=dict(GDL_NET_LATE_END=3), every=dict(GDL_NET_TIMEOUT=12))
    while c.frame("anna") < 600:
        time.sleep(0.05)
    c.start("dot", "join", GDL_NET_TIMEOUT=12)
    c.wait("bob", r"this console \(player 2\) is the host now")
    c.again("dot", 1)
    c.wait("dot", STARTS % 3, 40)
    c.finish(["bob", "dot"], {"dot": 1})


def alone_cut(who):
    """No crash: one of the two loses its network for longer than the
    timeout. On a LAN each goes on with its own game, and neither ends the
    other's when the network is back. Online the one the server still hears
    has the room, and the other's session is over."""
    def run(c):
        other = "bob" if who == "anna" else "anna"
        # Long enough that both still play when the network is back.
        c.frames = max(c.frames, 9000)
        cut = dict(GDL_NET_CUT="500:16000", GDL_NET_TIMEOUT=12)
        c.start("anna", "host", GDL_NET_PLAYERS=2, **(cut if who == "anna" else dict(GDL_NET_TIMEOUT=12)))
        if c.online:
            c.code = c.wait("anna", r"room code ([A-Z0-9]{6})")
        else:
            c.wait("anna", r"(hosting|waiting for|port)", 10)
        c.start("bob", "join", **(cut if who == "bob" else dict(GDL_NET_TIMEOUT=12)))
        c.wait("anna", r"player 2 dropped: nothing heard")
        if who == "anna" or not c.online:
            c.wait("bob", r"this console \(player 2\) is the host now")
        if c.online:
            c.wait(who, r'session: shows "Connection lost"', 40)
        for p in [other] if c.online else ["anna", "bob"]:
            c.finish([p])
    return run


def alone_sleeps(c):
    """The host's whole console sleeps past the timeout (a Switch asleep, an
    Android game behind HOME), wakes, and finds the game gone on without it:
    online its session is over, on a LAN it plays on alone."""
    c.frames = max(c.frames, 9000)
    c.begin(["anna", "bob"], every=dict(GDL_NET_TIMEOUT=12))
    while c.frame("anna") < 500:
        time.sleep(0.05)
    c.procs["anna"].send_signal(signal.SIGSTOP)
    try:
        c.wait("bob", r"this console \(player 2\) is the host now")
        time.sleep(3)
    finally:
        c.procs["anna"].send_signal(signal.SIGCONT)
    if c.online:
        c.wait("anna", r'session: shows "Connection lost"', 40)
    for p in ["bob"] if c.online else ["anna", "bob"]:
        c.finish([p])


def place_reused(c):
    """Another player gets player 3's place, and then the host crashes: the
    two newest, who found each other mid-game, go on with the third. Each
    needs to hear the others' votes straight or through the server."""
    c.begin(["anna", "bob", "cid", "dot"], leave={"cid": 500})
    c.wait("anna", r"session: frame \d+: player 3 is out")
    c.start("eve", "join")
    c.wait("eve", STARTS % 3)
    at = c.frame("anna")
    while c.frame("anna") < at + 300:
        time.sleep(0.05)
    c.kill("anna")
    c.wait("bob", r"this console \(player 2\) is the host now")
    c.finish(["bob", "dot", "eve"])


def first_seat_woken(before):
    """The host's console sleeps and is replaced, and wakes before or after
    another player has its place, still sending from its old address. Then
    the new host crashes: the players left, the new player 1 with them, hear
    each other and go on."""
    def run(c):
        c.frames = max(c.frames, 6000)
        c.begin(["anna", "bob", "cid", "dot"])
        extra = {} if c.online else dict(GDL_NET_ADDRESS=c.wait("anna", r"player 2 joined from ([0-9.]+:\d+)"))
        while c.frame("anna") < 500:
            time.sleep(0.05)
        c.procs["anna"].send_signal(signal.SIGSTOP)
        try:
            c.wait("bob", r"this console \(player 2\) is the host now")
            if c.online:
                c.wait("bob", r"the server moved the room's host to this console")
            if not before:
                c.start("eve", "join", **extra)
                c.wait("eve", STARTS % 1)
        finally:
            c.procs["anna"].send_signal(signal.SIGCONT)
        c.wait("anna", r'session: shows "')
        if before:
            c.start("eve", "join", **extra)
            c.wait("eve", STARTS % 1)
        at = c.frame("bob")
        while c.frame("bob") < at + 300:
            time.sleep(0.05)
        c.kill("bob")
        c.wait("eve", r"this console \(player 1\) is the host now")
        c.finish(["cid", "dot", "eve"])
    return run


CASES = [("seat_reused", seat_reused, False), ("four_played", four_played, False), ("dropped", dropped, False),
         ("others_first", others_first, False), ("others_first_online", others_first, True),
         ("seat_reused_online", seat_reused, True), ("four_played_online", four_played, True),
         ("dropped_online", dropped, True)]
CASES += [("host_%s_%d%s" % ("left" if leave else "crash", stage, "_online" if online else ""), host_gone(stage, leave), online)
          for online in (False, True) for leave in (False, True) for stage in (1, 2, 3, 4, 5)]
CASES += [("host_hangs", host_back("hang", True), False), ("host_hangs_online", host_back("hang", True), True),
          ("link_silent", host_back("mute", False), False), ("link_silent_online", host_back("mute", False), True),
          ("host_crash_other", host_crash_other, False)]
CASES += [("old_host_%s_back%s" % ("left" if leave else "crash", "_online" if online else ""), old_host_back(leave), online)
          for online in (False, True) for leave in (False, True)]
CASES += [("votes_online", votes, True), ("place_reused", place_reused, False), ("place_reused_online", place_reused, True)]
if hasattr(signal, "SIGSTOP"):  # not on Windows
    CASES += [("alone_sleeps", alone_sleeps, False), ("alone_sleeps_online", alone_sleeps, True)]
    CASES += [("first_seat_woken_%s%s" % ("before" if b else "after", "_online" if online else ""), first_seat_woken(b), online)
              for online in (False, True) for b in (True, False)]
CASES += [(name + ("_online" if online else ""), run, online) for online in (False, True)
          for name, run in (("alone", alone), ("alone_joining", alone_joining), ("alone_host_cut", alone_cut("anna")),
                            ("alone_joiner_cut", alone_cut("bob")), ("first_seat_left", first_seat(True)),
                            ("first_seat_crash", first_seat(False)), ("first_seat_reused", first_seat_reused),
                            ("first_seat_old_in", first_seat_old("cid")), ("first_seat_old_joins", first_seat_old("eve")))]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--other", help="another build's xapi_session, with the same net id (two versions in one game)")
    ap.add_argument("--other-is", default="", help="... the consoles that run it: anna,bob")
    ap.add_argument("--relay", help="a gdl-relay for this machine (server/, go build)")
    ap.add_argument("--relay-args", default="", help="more arguments for it")
    ap.add_argument("--frames", type=int, default=3000)
    ap.add_argument("--out", default=os.path.join(WT, "scratch", "runs", "net_rejoin"))
    ap.add_argument("cases", nargs="*", help="only these")
    a = ap.parse_args()
    a.exe, a.relay_args = os.path.abspath(a.exe), a.relay_args.split()
    a.other, a.other_is = a.other and os.path.abspath(a.other), a.other_is.split(",") if a.other else []
    a.relay = a.relay and os.path.abspath(a.relay)
    bad = 0
    for name, run, online in CASES:
        if (a.cases and name not in a.cases) or (online and not a.relay) or \
                ("_old_" in name and not a.other):
            continue
        c = Case(a, name, online)
        try:
            run(c)
        except Stop:
            pass
        except BaseException as e:  # no PASS for a case that didn't run
            c.fail("%s: %s" % (type(e).__name__, e))
            raise
        finally:
            bad += not c.end()
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
