#!/usr/bin/env python3
"""Online seat reclaim, end to end through a local gdl-relay: a host and one
joiner, the joiner's game killed mid-game (the host drops it on its
timeout), then:

1. another profile (its own GDL_USER_DIR, so no token) from the same
   machine asks for the seat first: refused (the server gives it player
   2's place, and the host's direct path for that place leads to it);
2. the original profile comes back: it reclaims player 2's seat and
   catches up, its link no longer the refused console's;
3. that player leaves on purpose (its frames run out, a T_BYE) and comes
   back again: as a new player with the characters it saved, at the place
   the server gives it. It doesn't take the seat back as in 2: that window
   closed when the seat was taken back and stays closed after a leave.

    python tools/scripts/net_reclaim.py --exe build/ci-mac/gdl --relay scratch/gdl-relay

--late: the same for a player who first joined the game under way (player
3; player 2 stays in all along).

Output in scratch/runs/reclaim/ (host/, join/, other/, back/, again/).
Exit 0 when all three hold.
"""
import argparse
import os
import re
import subprocess
import sys
import time

SCR = os.path.dirname(os.path.abspath(__file__))
WT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
import netports  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", default=os.path.join(WT, "build", "ci-mac", "gdl"))
    ap.add_argument("--relay", default=os.path.join(WT, "scratch", "gdl-relay"))
    ap.add_argument("--disc", default=os.environ.get("GDL_DISC_DIR", os.path.join(WT, "assets", "disc")))
    ap.add_argument("--frames", type=int, default=8000)  # the last wait's 180 s and more
    ap.add_argument("--no-other", action="store_true", help="skip step 1 (another profile)")
    ap.add_argument("--late", action="store_true",
                    help="the player who drops and returns is one who first joined mid-game (player 3)")
    ap.add_argument("--extra", default="", metavar="K=V,...", help="for every console (e.g. GDL_ROLLBACK=0)")
    a = ap.parse_args()
    out = os.path.join(WT, "scratch", "runs", "reclaim")
    os.makedirs(out, exist_ok=True)
    port = netports.free_udp_base(2)
    run_id = netports.test_id()
    server = "127.0.0.1:%d" % port
    procs, failed = [], []
    who, mine = ("player 3", "player3") if a.late else ("player 2", "player2")

    def log_of(role):
        try:
            return open(os.path.join(out, role, "gdl.log"), errors="replace").read()
        except OSError:
            return ""

    def wait_for(role, pattern, secs, moves=None):
        """moves: a console whose replay may take its time on a busy machine:
        the secs start over whenever its state hashes grow, 180 s in all."""
        start_t, size = time.time(), 0
        end = start_t + secs
        while time.time() < min(end, start_t + 180):
            m = re.search(pattern, log_of(role))
            if m:
                return m
            path = os.path.join(out, moves or role, "statehash.txt")
            if moves and os.path.exists(path) and os.path.getsize(path) > size:
                size, end = os.path.getsize(path), time.time() + secs
            time.sleep(0.25)
        return None

    def start(role, user, extra):
        d = os.path.join(out, role)
        os.makedirs(os.path.join(out, user, "user"), exist_ok=True)
        os.makedirs(d, exist_ok=True)
        for f in ("gdl.log", "statehash.txt"):
            if os.path.exists(os.path.join(d, f)):
                os.remove(os.path.join(d, f))
        e = dict(os.environ)
        e.update({"GDL_HEADLESS": "1", "SDL_AUDIODRIVER": "dummy", "GDL_DISC_DIR": a.disc,
                  "GDL_USER_DIR": os.path.join(out, user, "user"), "GDL_STUBS": "continue",
                  "GDL_LOG": os.path.join(d, "gdl.log"), "GDL_NET_TEST_ID": run_id,
                  "GDL_NET_BIND": "127.0.0.1", "GDL_NET_SERVER": server, "GDL_NET_TIMEOUT": "6",
                  "GDL_STATEHASH": os.path.join(d, "statehash.txt")})
        e.update(extra)
        for kv in filter(None, a.extra.split(",")):
            k, v = kv.split("=", 1)
            e[k] = v
        p = subprocess.Popen([a.exe], cwd=d, env=e)
        procs.append(p)
        return p

    def check(cond, what):
        print(("ok    " if cond else "FAIL  ") + what, flush=True)
        if not cond:
            failed.append(what)

    relay = subprocess.Popen([a.relay, "-listen", server, "-log-every", "5s"],
                             stdout=open(os.path.join(out, "relay.log"), "w"), stderr=subprocess.STDOUT)
    try:
        start("host", "host", {"GDL_NET": "host-online", "GDL_NET_PLAYERS": "2", "GDL_FRAMES": str(a.frames),
                               "GDL_PAD_SCRIPT": os.path.join(SCR, "four_players_pad.txt")})
        m = wait_for("host", r"room code ([A-Z0-9]{6})", 30)
        check(m is not None, "the host has a room code")
        if not m:
            return 1
        room = {"GDL_NET": "join-online", "GDL_NET_ROOM": m.group(1),
                "GDL_PAD_SCRIPT": os.path.join(SCR, "net_join_pad.txt")}
        if a.late:
            start("stay", "stay", dict(room, GDL_FRAMES=str(a.frames)))
            check(wait_for("host", r"starting with 2 players", 60) is not None, "the session starts with 2 players")
            time.sleep(5)
        join = start("join", mine, dict(room, GDL_FRAMES=str(a.frames)))
        if a.late:
            check(wait_for("host", r"player 3 is in the game", 40) is not None, "player 3 joins it under way")
        else:
            check(wait_for("host", r"starting with 2 players", 60) is not None, "the session starts with 2 players")
        time.sleep(15)
        join.kill()  # gone without a word (SIGKILL, TerminateProcess on Windows): the host's timeout drops it
        check(wait_for("host", who + r" [^\n]*dropped: nothing heard", 30) is not None,
              "the host drops %s on its timeout" % who)

        if not a.no_other:
            other = start("other", "someone-else", dict(room, GDL_FRAMES="600"))
            time.sleep(15)
            other.kill()
            check(not re.search(who + r" returns", log_of("host")), "another profile can't take %s's seat" % who)

        start("back", mine, dict(room, GDL_FRAMES="2400"))  # catch-up counts from frame 0
        check(wait_for("host", who + r" returns with the session's saved character history", 40) is not None,
              "the original profile reclaims %s's seat" % who)
        check(wait_for("host", who + r" joins at frame \d+", 40) is not None, "  and plays from a set frame")
        check(wait_for("host", who + r" [^\n]*left", 120) is not None, "  then leaves on purpose")

        start("again", mine, dict(room, GDL_FRAMES=str(a.frames)))
        check(wait_for("host", who + r" [^\n]*left[\s\S]*(player \d) brings \d+ characters[\s\S]*\1 is in the game", 30,
                       moves="again") is not None, "after a leave the same profile comes back as a new player")
        check(len(re.findall(who + r" returns", log_of("host"))) == 1, "  not by taking the seat back again")
        check(not re.search(r"DESYNC|came apart", log_of("host")), "no console's game differs")
    finally:
        for p in procs:
            if p.poll() is None:
                p.kill()
        relay.terminate()
    print("net_reclaim: " + ("PASS" if not failed else "FAIL (%d)" % len(failed)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
