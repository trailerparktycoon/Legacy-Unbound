#!/usr/bin/env python3
"""What the players of a LAN session are told when someone keeps everyone
waiting, leaves, loses the connection or comes mid-game (net_who.h): real
sessions of net.c between processes on this machine (test_net_who.c), no game
files.

    python net_who.py <the net_who test program> [case ...]

Exit 0 when every console said what it should in every case.
"""
import os
import re
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), *[".."] * 5, "tools", "scripts"))
import netports  # noqa: E402


class Session:
    def __init__(self, exe, folder, port):
        self.exe, self.folder, self.port, self.procs = exe, folder, port, []
        self.id = netports.test_id()

    def start(self, role, players, **more):
        n = len(self.procs) + 1
        env = {k: v for k, v in os.environ.items() if not k.startswith(("GDL_", "WHO_"))}
        env.update(GDL_HEADLESS="1", GDL_FIXED_CLOCK="1", SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy",
                   GDL_USER_DIR=self.folder, GDL_CONFIG=os.path.join(self.folder, "gdl%d.ini" % n),
                   GDL_NET=role, GDL_NET_BIND="127.0.0.1", GDL_NET_PORT=str(self.port),
                   GDL_NET_ADDRESS="127.0.0.1:%d" % self.port, GDL_NET_PLAYERS=str(players), GDL_NET_READY="1",
                   GDL_NET_PACE="0", GDL_NET_TIMEOUT="4", GDL_NET_TEST_ID=self.id)
        env.update({k: str(v) for k, v in more.items()})
        with open(self.path(n), "w") as log:
            self.procs.append(subprocess.Popen([self.exe], env=env, stdout=log, stderr=subprocess.STDOUT))

    def path(self, n):
        return os.path.join(self.folder, "console%d.txt" % n)

    def log(self, n):
        with open(self.path(n), errors="replace") as f:
            return f.read()

    def wait(self, n, pattern, secs):
        """Waits until console n's output has pattern; whether it did."""
        end = time.time() + secs
        while not re.search(pattern, self.log(n), re.M):
            if time.time() > end:
                return False
            time.sleep(0.05)
        return True

    def said(self, n):
        """What console n showed, in order: [text, ...], a text that stayed
        up while its second line changed once."""
        all_ = re.findall(r"^who: [\d.]+ (?:shows )?((?:Waiting|The host|player).*?)(?:\|.*)?$", self.log(n), re.M)
        return [t for i, t in enumerate(all_) if i == 0 or all_[i - 1] != t]

    def stop(self):
        for p in self.procs:
            if p.poll() is None:
                p.kill()
            p.wait()


# Each case: how each console starts, in order (the host first), and what
# each one says. None: not asked. A console whose "late" is set starts once
# the others play.
CASES = {
    # A player whose console stands still for a while: the host and the other
    # joiner both say which one.
    "stuck": ([{}, {}, {"WHO_STUCK": "200:1500"}],
              [["Waiting for player 3"], ["Waiting for player 3"], None]),
    # The same with no mesh: a joiner can't tell which, only that it isn't
    # the host.
    "stuck-lockstep": ([{"GDL_ROLLBACK": 0}, {"GDL_ROLLBACK": 0}, {"GDL_ROLLBACK": 0, "WHO_STUCK": "200:1500"}],
                       [["Waiting for player 3"], ["Waiting for another player"], None]),
    # The same in a menu, on the select screen or in a load, where rollback
    # waits at the frame's end (gdl_net_wait_final).
    "stuck-menu": ([{"WHO_MENU": 1}, {"WHO_MENU": 1}, {"WHO_MENU": 1, "WHO_STUCK": "200:1500"}],
                   [["Waiting for player 3"], ["Waiting for player 3"], None]),
    "host-stuck-menu": ([{"WHO_MENU": 1, "WHO_STUCK": "200:1500"}, {"WHO_MENU": 1}, {"WHO_MENU": 1}],
                        [None, ["Waiting for the host"], ["Waiting for the host"]]),
    "gone-menu": ([{"WHO_MENU": 1}, {"WHO_MENU": 1}, {"WHO_MENU": 1, "WHO_GONE": 200}],
                  [["Waiting for player 3", "player 3 lost the connection"],
                   ["Waiting for player 3", "player 3 lost the connection"], None]),
    # The host's own console stands still.
    "host-stuck": ([{"WHO_STUCK": "200:1500"}, {}, {}],
                   [None, ["Waiting for the host"], ["Waiting for the host"]]),
    # Two players: nobody but the host to wait for.
    "two": ([{"WHO_STUCK": "200:1500"}, {}], [None, ["Waiting for the host"]]),
    "leaves": ([{}, {}, {"GDL_NET_LEAVE_AT": 200}],
               [["player 3 left the game"], ["player 3 left the game"], []]),
    "gone": ([{}, {}, {"WHO_GONE": 200}],
             [["Waiting for player 3", "player 3 lost the connection"],
              ["Waiting for player 3", "player 3 lost the connection"], None]),
    "host-leaves": ([{"GDL_NET_LEAVE_AT": 200}, {}, {}],
                    [[], ["player 1 left the game"], ["player 1 left the game"]]),
    "host-gone": ([{"WHO_GONE": 200}, {}, {}],
                  [[], ["player 1 lost the connection"], ["player 1 lost the connection"]]),
    # On a busy machine the others may wait a moment for its first pads.
    "joins": ([{}, {}, {"late": True}],
              [["player 3 joined the game"], ["player 3 joined the game"], []]),
    # They do, and both say for whom.
    "joins-slowly": ([{}, {}, {"late": True, "WHO_LIVE": 2500}],
                     [["Waiting for player 3", "player 3 joined the game"],
                      ["Waiting for player 3", "player 3 joined the game"], None]),
}


def run(exe, name, port):
    consoles, want = CASES[name]
    fails = []
    with tempfile.TemporaryDirectory(prefix="gdl-net-who-") as folder:
        s = Session(exe, folder, port)
        now = [c for c in consoles if not c.get("late")]
        try:
            for i, c in enumerate(consoles):
                if c.get("late") and not s.wait(1, r"^who: [\d.]+ frame 100$", 20):
                    fails.append("the game didn't start")
                s.start("host" if i == 0 else "join", len(now), **{k: v for k, v in c.items() if k != "late"})
                # One at a time: the players' numbers are the order they come
                # in, and a new program's first start can take longer than any
                # short wait here (macOS checks it first).
                if not c.get("late") and i + 1 < len(now):
                    came = "player %d joined from" % (i + 1) if i else "hosting on"
                    if not s.wait(1, "^gdl: net: " + came, 20):
                        fails.append("console %d didn't get in" % (i + 1))
            for n, w in enumerate(want, 1):
                if w and not s.wait(n, "^who: .*" + re.escape(w[-1]), 40):
                    fails.append("console %d never said \"%s\"" % (n, w[-1]))
            time.sleep(0.5)
        finally:
            s.stop()
        for n, w in enumerate(want, 1):
            # Choosing a new host has its own notices, as before.
            got = [t for t in s.said(n) if not name.startswith("host-") or name.startswith("host-stuck") or
                   t.startswith("player")]
            if name == "joins" and got[:1] == ["Waiting for player 3"]:
                got = got[1:]
            # The game goes on once a player is out (test_net_frames.c checks
            # that it does at once): a console held up by a busy machine after
            # that may say so, and it isn't asked here.
            if name in ("gone", "gone-menu") and w:
                got = got[:len(w)]
            if w is not None and got != w:
                fails.append("console %d said %s, not %s" % (n, got, w))
        if fails:
            for n in range(1, len(consoles) + 1):
                print("---- %s, console %d\n%s" % (name, n, "\n".join(re.findall(r".*this console is player.*", s.log(n)) +
                                                                      [s.log(n)[-3000:]])))
    print("net_who %s: %s" % (name, "FAIL: " + "; ".join(fails) if fails else "ok"))
    return not fails


def main():
    exe, names = sys.argv[1], sys.argv[2:] or list(CASES)
    base = netports.free_udp_base(len(names))
    with ThreadPoolExecutor(3) as pool:
        return 0 if all(list(pool.map(lambda i: run(exe, names[i], base + i), range(len(names))))) else 1


if __name__ == "__main__":
    sys.exit(main())
