"""Headless checks of the lobby and the session's end (docs/netplay.md,
"Leaving" and "Rejoining"), with pc64 consoles on one PC, on a LAN or
through a gdl-relay on this machine.

    python tools/scripts/lobbyrun.py hostleave [--online]
    python tools/scripts/lobbyrun.py rejoin [--online]
    python tools/scripts/lobbyrun.py kick [--online]
    python tools/scripts/lobbyrun.py ready [--online]
    python tools/scripts/lobbyrun.py movies [--online]
    python tools/scripts/lobbyrun.py settings [--online]
    python tools/scripts/lobbyrun.py room [--online]
    python tools/scripts/lobbyrun.py migroom --online

hostleave: a host and a joiner play, without the mesh (GDL_NET_MESH=0, so
no host migration); the host ends the game at frame 1,500. The joiner goes
back to its start screen (the game starts again) and hosts a new game
there; a third console joins it, and that second session's host, joiner
and a one-console reference must MATCH.

rejoin: a host and a joiner play; the joiner's link is cut until the host
drops it. The joiner goes back to its start screen and joins again by the
same code (or address) while the host is mid-game: the host says the game
has started. The host goes back to its lobby (the room kept), the joiner
joins again, and the second session (6,000 frames) must MATCH.

kick: a host and two joiners in the lobby; the host removes player 3. Player
3 is told and tries to join again: refused. The host starts with player 2.

ready: a host with GDL_NET_PLAYERS=2 and a joiner that marks itself ready
only after 4 s: the start waits for it.

movies: GDL_MOVIES=1 on the host and unset on the joiner, then the other
way round; the session takes the host's, and host and joiner MATCH.

settings: a setting that changes the game (net_sim.h) on the joiner only,
then on the host only: the joiner is refused, the message naming it.

migroom (online): host migration and the room kept (docs/online.md, "Host
migration"). A host and two joiners play; the host leaves at frame 1,200,
player 2 takes its place (the server's host place moves to place 1), player
3 leaves at 1,700, and player 2, alone, leaves at 2,200: back to its lobby
with the same room code. A third console joins it by that code (it gets a
place other than the host's, 0 among them) and that second session's
consoles MATCH each other.

room: the room's settings (docs/netplay.md, "Room settings"). A host with
Hard and shots that hurt: both consoles take them, MATCH each other and
differ from a one-console reference on the game's own options. A host for
two: the second joiner is turned away as full. A closed host: a joiner is
turned away as closed. Online also a listed room: a joiner with
GDL_NET_ROOM=any (quick join) finds it in the public list and plays.

Consoles started again at their start screen write on in the same log
(GDL_RESTARTED); GDL_NET_THEN says what each next run does. Output goes to
scratch/lobby/<scenario>[-online]/.
"""
import argparse
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import netports  # noqa: E402

# No console window for any child on Windows (the runs are headless; a
# console app started from a windowless parent would open one).
if os.name == "nt":
    _popen_init = subprocess.Popen.__init__

    def _no_window(self, *args, **kwargs):
        kwargs.setdefault("creationflags", 0x08000000)  # CREATE_NO_WINDOW
        _popen_init(self, *args, **kwargs)

    subprocess.Popen.__init__ = _no_window

WT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCR = os.path.join(WT, "tools", "scripts")
HOST_PAD = os.path.join(SCR, "four_players_pad.txt")
JOIN_PAD = os.path.join(SCR, "net_join_pad.txt")


RUNS = []


class Run:
    def __init__(self, a, name):
        self.a = a
        self.out = os.path.join(WT, "scratch", "lobby", name + ("-online" if a.online else ""))
        os.makedirs(self.out, exist_ok=True)
        self.helpers = []
        RUNS.append(self)
        self.procs = {}
        self.server = "127.0.0.1:%d" % a.port
        if a.online:
            self.helpers.append(subprocess.Popen(
                [a.relay, "-listen", self.server, "-log-every", "5s"] + a.relay_args.split(),
                stdout=open(os.path.join(self.out, "relay.log"), "w"), stderr=subprocess.STDOUT))
            time.sleep(0.5)

    def dir(self, role):
        d = os.path.join(self.out, role)
        os.makedirs(os.path.join(d, "user"), exist_ok=True)
        for f in os.listdir(d):
            if f.endswith((".txt", ".log", ".ppm")):
                os.remove(os.path.join(d, f))
        return d

    def env(self, role, d, **kv):
        e = dict(os.environ)
        for k in [k for k in e if k.startswith("GDL_")]:
            del e[k]
        e.update({
            "GDL_HEADLESS": "1", "SDL_AUDIODRIVER": "dummy", "GDL_DISC_DIR": self.a.disc,
            "GDL_USER_DIR": os.path.join(d, "user"), "GDL_STUBS": "continue",
            "GDL_STATEHASH": os.path.join(d, "statehash1.txt"), "GDL_FRAMES": str(self.a.frames),
            "GDL_LOG": os.path.join(d, "gdl.log"), "GDL_NET_PACE": "0", "GDL_NET_BIND": "127.0.0.1",
            "GDL_NET_TEST_ID": self.a.test_id,
        })
        if self.a.online:
            e["GDL_NET_SERVER"] = self.server
        e.update({k: str(v) for k, v in kv.items()})
        return e

    def start(self, role, d, e):
        self.procs[role] = subprocess.Popen([self.a.exe], cwd=d, env=e)
        return self.procs[role]

    def log(self, role):
        try:
            return open(os.path.join(self.out, role, "gdl.log"), errors="replace").read()
        except OSError:
            return ""

    def wait_for(self, role, pattern, count=1, timeout=120):
        """The count'th match of pattern in role's log (all its runs)."""
        t0 = time.time()
        while time.time() - t0 < timeout:
            m = list(re.finditer(pattern, self.log(role)))
            if len(m) >= count:
                return m[count - 1]
            time.sleep(0.2)
        raise SystemExit("%s: no %r (#%d) in %d s" % (role, pattern, count, timeout))

    def stop_restarted(self):
        """Consoles started again (a host back in its lobby waits there for
        good) are no child of this script: stop those still running, by the
        process ids their logs give, at the end and on a failure."""
        for role in os.listdir(self.out):
            for pid in re.findall(r"started again as process (\d+)", self.log(role)):
                subprocess.run(["taskkill", "/F", "/PID", pid, "/FI", "IMAGENAME eq gdl.exe"],
                               capture_output=True)

    def finish(self):
        for p in self.procs.values():
            try:
                p.wait(timeout=600)
            except subprocess.TimeoutExpired:
                p.kill()
        self.stop_restarted()
        for p in self.helpers:
            p.terminate()
            try:
                p.wait(timeout=10)
            except subprocess.TimeoutExpired:
                p.kill()

    def ref(self, delay, pads, frames):
        d = self.dir("ref")
        pad = os.path.join(self.out, "ref_pad.txt")
        with open(pad, "w") as f:
            subprocess.run([sys.executable, os.path.join(SCR, "net_ref_pad.py"), "--delay", str(delay)] + pads,
                           stdout=f, check=True)
        e = self.env("ref", d, GDL_FRAME_US=34000, GDL_PAD_SCRIPT=pad, GDL_FRAMES=frames)
        e.pop("GDL_NET_PACE")
        subprocess.run([self.a.exe], cwd=d, env=e, timeout=600)
        return os.path.join(d, "statehash1.txt")

    def compare(self, files):
        ok = True
        names = list(files)
        for i, x in enumerate(names):
            for y in names[i + 1:]:
                r = subprocess.run([sys.executable, os.path.join(SCR, "statehash_diff.py"), files[x], files[y]],
                                   capture_output=True, text=True)
                lines = (r.stdout + r.stderr).strip().splitlines()
                print("  %s vs %s: %s" % (x, y, lines[-1] if lines else r.returncode))
                ok &= r.returncode == 0
        for n, f in files.items():
            try:
                print("  %s: %d lines" % (n, sum(1 for _ in open(f))))
            except OSError:
                print("  %s: no file" % n)
                ok = False
        return ok

    def net_lines(self, roles, keys):
        k = re.compile(keys)
        for r in roles:
            print("--- %s" % r)
            for line in self.log(r).splitlines():
                if line.startswith("gdl: net:") and k.search(line):
                    print("  " + line[10:])


def host_mode(a):
    return "host-online" if a.online else "host"


def join_env(run, a, port, code=None):
    if a.online:
        return {"GDL_NET": "join-online", "GDL_NET_ROOM": code}
    return {"GDL_NET": "join", "GDL_NET_ADDRESS": "127.0.0.1:%d" % port}


def code_of(run, role, n=1, timeout=60):
    if not run.a.online:
        return None
    return run.wait_for(role, r"room code ([A-Z0-9]{6})", n, timeout).group(1)


KEYS = (r"back to the start screen|shown:|started again|ends the game|left|dropped|session is over|"
        r"delay \d+ frames|rejoin|removed|ready|has started|lobby|frame limit|game starts")


def hostleave(a):
    run = Run(a, "hostleave")
    p1 = a.port + 10
    p2 = a.port + 11
    hd, jd, kd = run.dir("host"), run.dir("join"), run.dir("third")
    run.start("host", hd, run.env("host", hd, GDL_NET=host_mode(a), GDL_NET_PORT=p1, GDL_NET_PLAYERS=2,
                                  GDL_PAD_SCRIPT=HOST_PAD, GDL_NET_LEAVE_AT=1500, GDL_NET_MESH=0))
    code = code_of(run, "host")
    then = "%s;GDL_NET_PLAYERS=2;GDL_NET_PORT=%d;GDL_PAD_SCRIPT=%s;GDL_STATEHASH=%s" % (
        host_mode(a), p2, HOST_PAD, os.path.join(jd, "statehash2.txt"))
    run.start("join", jd, run.env("join", jd, GDL_PAD_SCRIPT=JOIN_PAD, GDL_NET_THEN=then, GDL_NET_MESH=0,
                                  GDL_NET_END_SHOT=os.path.join(jd, "ended.ppm"), **join_env(run, a, p1, code)))
    run.wait_for("join", r"started again as process")
    code2 = code_of(run, "join", 1, 90)
    if not a.online:
        run.wait_for("join", r"hosting on", 1, 90)
    run.start("third", kd, run.env("third", kd, GDL_PAD_SCRIPT=JOIN_PAD, **join_env(run, a, p2, code2)))
    run.procs["third"].wait(timeout=600)
    run.wait_for("join", r"frame limit", 1, 120)
    run.finish()
    log = run.log("join")
    delay = int(re.findall(r"net: delay (\d+) frames", log)[-1])
    print("second session: delay %d; room %s then %s" % (delay, code, code2))
    ok = run.compare({"join (new host)": os.path.join(jd, "statehash2.txt"),
                      "third": os.path.join(kd, "statehash1.txt"),
                      "ref": run.ref(delay, [HOST_PAD, JOIN_PAD], a.frames)})
    run.net_lines(["host", "join", "third"], KEYS)
    return ok


def rejoin(a):
    run = Run(a, "rejoin")
    p1 = a.port + 20
    hd, jd, j2d = run.dir("host"), run.dir("join"), run.dir("join2")
    # The host plays paced, so it is still mid-game when the dropped joiner
    # comes back; it ends the game at frame 4,000 (2 min) and goes back to its lobby.
    run.start("host", hd, run.env("host", hd, GDL_NET=host_mode(a), GDL_NET_PORT=p1, GDL_NET_PLAYERS=2,
                                  GDL_NET_PACE=1, GDL_PAD_SCRIPT=HOST_PAD, GDL_NET_LEAVE_AT=4000,
                                  GDL_NET_THEN="-;GDL_NET_PLAYERS=2;GDL_NET_PACE=0;GDL_STATEHASH=%s" %
                                  os.path.join(hd, "statehash2.txt")))
    code = code_of(run, "host")
    again = join_env(run, a, p1, code)
    then = ";".join([again["GDL_NET"]] + ["%s=%s" % kv for kv in again.items() if kv[0] != "GDL_NET"] +
                    ["GDL_STATEHASH=" + os.path.join(jd, "statehash2.txt"),
                     "GDL_NET_SHOT=" + os.path.join(jd, "refused.ppm")])
    # Cut off for 25 s at frame 1,500: the host drops it at its 20 s
    # timeout; its own is 60 s, so it hears the host's "dropped" when the
    # cut ends, goes back to its start screen and joins again at once:
    # the host is still mid-game.
    run.start("join", jd, run.env("join", jd, GDL_PAD_SCRIPT=JOIN_PAD, GDL_NET_CUT="1500:25000",
                                  GDL_NET_TIMEOUT=60, GDL_NET_THEN=then,
                                  GDL_NET_END_SHOT=os.path.join(jd, "ended.ppm"), **again))
    run.wait_for("join", r"has already started|mid-game", 1, 180)
    run.procs["join"].wait(timeout=60)
    # The host back in its lobby (the same room online): join again.
    run.wait_for("host", r"back in room" if a.online else r"hosting on", 1 if a.online else 2, 240)
    run.start("join2", j2d, run.env("join2", j2d, GDL_PAD_SCRIPT=JOIN_PAD, **join_env(run, a, p1, code)))
    run.procs["join2"].wait(timeout=600)
    run.wait_for("host", r"frame limit", 1, 120)
    run.finish()
    log = run.log("host")
    delay = int(re.findall(r"net: delay (\d+) frames", log)[-1])
    print("second session: delay %d; room %s" % (delay, code))
    ok = run.compare({"host (back in its lobby)": os.path.join(hd, "statehash2.txt"),
                      "join2": os.path.join(j2d, "statehash1.txt"),
                      "ref": run.ref(delay, [HOST_PAD, JOIN_PAD], a.frames)})
    j2 = run.log("join2")
    ok &= "this console is player 2" in j2
    run.net_lines(["host", "join", "join2"], KEYS + r"|player 2|room|kept|place|nothing heard")
    return ok


def migroom(a):
    if not a.online:
        raise SystemExit("migroom is online only (--online)")
    run = Run(a, "migroom")
    hd, jd, j2d, kd = run.dir("host"), run.dir("join"), run.dir("join2"), run.dir("third")
    run.start("host", hd, run.env("host", hd, GDL_NET=host_mode(a), GDL_NET_PLAYERS=3, GDL_PAD_SCRIPT=HOST_PAD,
                                  GDL_NET_LEAVE_AT=1200))
    code = code_of(run, "host")
    # Player 2: takes the host's place, alone after player 3 leaves; leaves
    # at 2,200 and comes back to its lobby with the room kept.
    run.start("join", jd, run.env("join", jd, GDL_PAD_SCRIPT=JOIN_PAD, GDL_NET_LEAVE_AT=2200,
                                  GDL_NET_THEN="-;GDL_NET_PLAYERS=2;GDL_STATEHASH=%s" %
                                  os.path.join(jd, "statehash2.txt"), **join_env(run, a, None, code)))
    time.sleep(0.5)
    run.start("join2", j2d, run.env("join2", j2d, GDL_PAD_SCRIPT=JOIN_PAD, GDL_NET_LEAVE_AT=1700,
                                    **join_env(run, a, None, code)))
    run.wait_for("join", r"server moved the room's host", 1, 240)
    run.wait_for("join", r"back in room", 1, 240)
    run.start("third", kd, run.env("third", kd, GDL_PAD_SCRIPT=JOIN_PAD, **join_env(run, a, None, code)))
    run.procs["third"].wait(timeout=600)
    run.wait_for("join", r"frame limit", 1, 120)
    run.finish()
    ok = run.compare({"player 2 (back in its lobby)": os.path.join(jd, "statehash2.txt"),
                      "third": os.path.join(kd, "statehash1.txt")})
    third = run.log("third")
    ok &= "in room" in third and "the game starts" in third
    run.net_lines(["host", "join", "join2", "third"], KEYS + r"|host now|room|kept|place|claim")
    return ok


def kick(a):
    run = Run(a, "kick")
    p1 = a.port + 30
    hd, jd, kd = run.dir("host"), run.dir("join"), run.dir("third")
    # GDL_NET_KICK=3: the host removes player 3 2 s after it is in. Player 2
    # is ready only after 6 s, so the start (3 players wanted, then 2 once
    # one is removed) waits for the removal.
    run.start("host", hd, run.env("host", hd, GDL_NET=host_mode(a), GDL_NET_PORT=p1, GDL_NET_PLAYERS=3,
                                  GDL_PAD_SCRIPT=HOST_PAD, GDL_NET_KICK=3))
    code = code_of(run, "host")
    run.start("join", jd, run.env("join", jd, GDL_PAD_SCRIPT=JOIN_PAD, GDL_NET_READY=6000,
                                  **join_env(run, a, p1, code)))
    run.wait_for("host", r"player 2 joined", 1, 60)
    again = join_env(run, a, p1, code)
    then = ";".join([again["GDL_NET"]] + ["%s=%s" % kv for kv in again.items() if kv[0] != "GDL_NET"] +
                    ["GDL_FRAMES=300", "GDL_NET_SHOT=" + os.path.join(kd, "refused.ppm")])
    run.start("third", kd, run.env("third", kd, GDL_PAD_SCRIPT=JOIN_PAD, GDL_NET_THEN=then,
                                   GDL_NET_END_SHOT=os.path.join(kd, "removed.ppm"), **again))
    run.wait_for("third", r"removed this console from (its lobby|this game before)|removed this console from that room",
                 2, 120)
    run.procs["third"].wait(timeout=120)
    run.wait_for("host", r"frame limit", 1, 300)
    run.finish()
    log = run.log("host")
    delay = int(re.findall(r"net: delay (\d+) frames", log)[-1])
    ok = "starting with 2 players" in log and "player 3 removed by the host" in log
    print("removed and started with 2: %s; delay %d" % (ok, delay))
    ok &= run.compare({"host": os.path.join(hd, "statehash1.txt"), "join": os.path.join(jd, "statehash1.txt"),
                       "ref": run.ref(delay, [HOST_PAD, JOIN_PAD], a.frames)})
    run.net_lines(["host", "join", "third"], KEYS + r"|player 3|refused|server")
    return ok


def ready(a):
    run = Run(a, "ready")
    p1 = a.port + 40
    hd, jd = run.dir("host"), run.dir("join")
    run.start("host", hd, run.env("host", hd, GDL_NET=host_mode(a), GDL_NET_PORT=p1, GDL_NET_PLAYERS=2,
                                  GDL_PAD_SCRIPT=HOST_PAD))
    code = code_of(run, "host")
    run.start("join", jd, run.env("join", jd, GDL_PAD_SCRIPT=JOIN_PAD, GDL_NET_READY=4000,
                                  **join_env(run, a, p1, code)))
    joined = run.wait_for("host", r"player 2 joined", 1, 60)
    t_join = time.time()
    run.wait_for("host", r"waiting for player 2 to be ready", 1, 30)
    run.wait_for("host", r"player 2 is ready", 1, 30)
    t_ready = time.time() - t_join
    run.wait_for("host", r"starting with 2 players", 1, 30)
    run.wait_for("host", r"frame limit", 1, 300)
    run.finish()
    log = run.log("host")
    order = log.find("waiting for player 2 to be ready") < log.find("player 2 is ready") < log.find(
        "starting with 2 players")
    print("joined, waited, ready after %.1f s, then started: %s (%s)" % (t_ready, order, joined.group(0)))
    delay = int(re.findall(r"net: delay (\d+) frames", log)[-1])
    ok = order and t_ready >= 3.0
    ok &= run.compare({"host": os.path.join(hd, "statehash1.txt"), "join": os.path.join(jd, "statehash1.txt"),
                       "ref": run.ref(delay, [HOST_PAD, JOIN_PAD], a.frames)})
    run.net_lines(["host", "join"], KEYS)
    return ok


def movies(a):
    """Movies on one console and not the other, both ways round: the
    session takes the host's (net_sim.h), so both consoles run the same
    frames. A movie's own end is timed by its sound, not by frames, so the
    one-console reference isn't the same game: host and joiner are
    compared."""
    ok = True
    for name, host_movies, join_movies in (("host-on", "1", None), ("join-on", None, "1")):
        run = Run(a, "movies-" + name)
        p1 = a.port + (50 if name == "host-on" else 51)
        hd, jd = run.dir("host"), run.dir("join")
        he = run.env("host", hd, GDL_NET=host_mode(a), GDL_NET_PORT=p1, GDL_NET_PLAYERS=2, GDL_PAD_SCRIPT=HOST_PAD)
        je_extra = {}
        if host_movies:
            he["GDL_MOVIES"] = host_movies
        if join_movies:
            je_extra["GDL_MOVIES"] = join_movies
        run.start("host", hd, he)
        code = code_of(run, "host")
        run.start("join", jd, run.env("join", jd, GDL_PAD_SCRIPT=JOIN_PAD, **dict(join_env(run, a, p1, code),
                                                                                    **je_extra)))
        run.wait_for("host", r"frame limit", 1, 600)
        run.finish()
        print("%s: the session's sim settings %s" % (
            name, re.findall(r"sim settings \(the session's, from the host\): (\S+)", run.log("join"))))
        ok &= run.compare({"host": os.path.join(hd, "statehash1.txt"), "join": os.path.join(jd, "statehash1.txt")})
        run.net_lines(["host", "join"], r"sim settings|movie")
    return ok


SETTINGS = (("GDL_START_WAVE", "0x203"), ("GDL_NO_DAMAGE", "1"), ("GDL_VIDEO_STANDARD", "3"))


def settings(a):
    """A joiner with another value of a setting that changes the game
    (net_sim.h) is refused, the page naming it; each setting, on the joiner
    and then on the host."""
    ok = True
    for env, val in SETTINGS:
        for where in ("join", "host"):
            run = Run(a, "settings-%s-%s" % (env[4:].lower(), where))
            p1 = a.port + 60
            hd, jd = run.dir("host"), run.dir("join")
            he = run.env("host", hd, GDL_NET=host_mode(a), GDL_NET_PORT=p1, GDL_NET_PLAYERS=2,
                         GDL_PAD_SCRIPT=HOST_PAD, GDL_FRAMES=300)
            je = run.env("join", jd, GDL_PAD_SCRIPT=JOIN_PAD, GDL_FRAMES=300,
                         GDL_NET_SHOT=os.path.join(jd, "refused.ppm"), **join_env(run, a, p1, None))
            (je if where == "join" else he)[env] = val
            run.start("host", hd, he)
            code = code_of(run, "host")
            if code:
                je["GDL_NET_ROOM"] = code
            run.start("join", jd, je)
            m = run.wait_for("join", r"the host has (\S+), this console (\S+): the game would differ", 1, 60)
            run.procs["join"].wait(timeout=60)
            run.procs["host"].kill()
            run.finish()
            saved = os.path.exists(os.path.join(jd, "refused.ppm"))
            good = env in m.group(1) and env in m.group(2) and saved
            print("%s=%s on the %s: %s (%s, %s); page saved: %s" % (env, val, where, "refused" if good else "WRONG",
                                                                   m.group(1), m.group(2), saved))
            ok &= good
    return ok


def room(a):
    ok = True
    # Hard (2), shots hurt (2): the session's options on both consoles.
    run = Run(a, "room-options")
    p1 = a.port + 62
    hd, jd = run.dir("host"), run.dir("join")
    run.start("host", hd, run.env("host", hd, GDL_NET=host_mode(a), GDL_NET_PORT=p1, GDL_NET_PLAYERS=2,
                                  GDL_PAD_SCRIPT=HOST_PAD, GDL_NET_ROOM_SET="0,0,4,2,2,1,2,3"))
    code = code_of(run, "host")
    run.start("join", jd, run.env("join", jd, GDL_PAD_SCRIPT=JOIN_PAD, **join_env(run, a, p1, code)))
    run.wait_for("host", r"frame limit", 1, 600)
    run.finish()
    took = all("the session's options: difficulty 2, multiplayer mode 2" in run.log(r) for r in ("host", "join"))
    print("options: both consoles took difficulty 2, multiplayer mode 2: %s" % took)
    ok &= took
    ok &= run.compare({"host": os.path.join(hd, "statehash1.txt"), "join": os.path.join(jd, "statehash1.txt")})
    delay = int(re.findall(r"net: delay (\d+) frames", run.log("host"))[-1])
    r = subprocess.run([sys.executable, os.path.join(SCR, "statehash_diff.py"), os.path.join(hd, "statehash1.txt"),
                        run.ref(delay, [HOST_PAD, JOIN_PAD], a.frames)], capture_output=True, text=True)
    differs = r.returncode != 0
    print("options: the session differs from the game's own options (Medium, Normal): %s" % differs)
    ok &= differs
    run.net_lines(["host", "join"], r"room settings|options|room name")

    # Two at most, then closed.
    for name, rs, want in (("full", "0,0,2,1,0,0,0,0", r"is full|room is full"),
                           ("closed", "0,1,4,1,0,0,0,0", r"closed (its game|that room) to new players")):
        run = Run(a, "room-" + name)
        p1 = a.port + (63 if name == "full" else 64)
        hd, jd, kd = run.dir("host"), run.dir("join"), run.dir("third")
        run.start("host", hd, run.env("host", hd, GDL_NET=host_mode(a), GDL_NET_PORT=p1, GDL_NET_PLAYERS=3,
                                      GDL_PAD_SCRIPT=HOST_PAD, GDL_FRAMES=300, GDL_NET_ROOM_SET=rs))
        code = code_of(run, "host")
        if name == "full":
            run.start("join", jd, run.env("join", jd, GDL_PAD_SCRIPT=JOIN_PAD, GDL_FRAMES=300,
                                          **join_env(run, a, p1, code)))
            run.wait_for("host", r"player 2 joined", 1, 60)
        run.start("third", kd, run.env("third", kd, GDL_PAD_SCRIPT=JOIN_PAD, GDL_FRAMES=300,
                                       GDL_NET_SHOT=os.path.join(kd, "refused.ppm"), **join_env(run, a, p1, code)))
        m = run.wait_for("third", want, 1, 60)
        run.procs["third"].wait(timeout=60)
        for p in run.procs.values():
            p.kill()
        run.finish()
        saved = os.path.exists(os.path.join(kd, "refused.ppm"))
        print("%s: turned away (%s); page saved: %s" % (name, m.group(0), saved))
        ok &= saved

    if a.online:
        # Listed: quick join finds it.
        run = Run(a, "room-find")
        hd, jd = run.dir("host"), run.dir("join")
        run.start("host", hd, run.env("host", hd, GDL_NET="host-online", GDL_NET_PLAYERS=2, GDL_PAD_SCRIPT=HOST_PAD,
                                      GDL_FRAMES=600, GDL_NET_ROOM_SET="1,0,4,1,0,7,8,9"))
        code = code_of(run, "host")
        run.wait_for("host", r"room name", 1, 30)
        time.sleep(1.5)  # the settings reach the server
        run.start("join", jd, run.env("join", jd, GDL_PAD_SCRIPT=JOIN_PAD, GDL_FRAMES=600, GDL_NET="join-online",
                                      GDL_NET_ROOM="any"))
        m = run.wait_for("join", r"quick join: the open public room ([A-Z0-9]{6})", 1, 60)
        run.wait_for("host", r"frame limit", 1, 300)
        run.finish()
        found = m.group(1) == code
        print("find: quick join picked %s, the host's room %s: %s" % (m.group(1), code, found))
        ok &= found and run.compare({"host": os.path.join(hd, "statehash1.txt"),
                                     "join": os.path.join(jd, "statehash1.txt")})
        run.net_lines(["host", "join"], r"quick join|room|finding")
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("scenario", choices=["hostleave", "rejoin", "kick", "ready", "movies", "settings", "room",
                                         "migroom"])
    ap.add_argument("--online", action="store_true")
    ap.add_argument("--frames", type=int, default=6000)
    ap.add_argument("--port", type=int, default=0,
                    help="the relay's port; LAN hosts use port + 10 and up; 0 (the default): free ones picked "
                         "for this run")
    ap.add_argument("--exe", default=os.path.join(WT, "build", "pc64", "RelWithDebInfo", "gdl.exe"))
    ap.add_argument("--relay", default=os.path.join(WT, "scratch", "gdl-relay.exe"))
    ap.add_argument("--relay-args", default="")
    ap.add_argument("--disc", default=os.environ.get("GDL_DISC_DIR", r"C:\repos\gdl-port\assets\disc"))
    a = ap.parse_args()
    if not a.port:
        a.port = netports.free_udp_base(70)
    a.test_id = netports.test_id()
    print("lobbyrun: ports from %d, test id %s" % (a.port, a.test_id), flush=True)
    try:
        ok = globals()[a.scenario](a)
    finally:
        for r in RUNS:
            r.stop_restarted()
            for p in list(r.procs.values()) + r.helpers:
                if p.poll() is None:
                    p.kill()
    print("PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
