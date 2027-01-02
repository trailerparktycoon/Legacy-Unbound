"""Ports and an ID for one local netplay test run (netrun.py, lobbyrun.py).

Runs from several worktrees share the PC: each picks free UDP ports on
127.0.0.1 and an ID of its own (GDL_NET_TEST_ID, a sim setting in
src/platform/xdk/xapi/net_sim.c), so a joiner that reaches another run's
host is refused by name instead of playing in the wrong game.
"""
import os
import random
import socket


# Below the ports a system hands out by itself (Linux from 32768, the Mac and
# Windows from 49152), or another program may get one before the game opens it.
LO, HI = 15000, 32768


def free_udp_base(span, lo=LO, hi=HI, tries=200):
    """A port p with p .. p + span - 1 all free for UDP on 127.0.0.1."""
    rng = random.SystemRandom()  # two picks at the same moment differ
    for _ in range(tries):
        base = rng.randrange(lo, hi - span, span)
        socks = []
        try:
            for p in range(base, base + span):
                s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                socks.append(s)
                s.bind(("127.0.0.1", p))
            return base
        except OSError:
            continue
        finally:
            for s in socks:
                s.close()
    raise SystemExit("netports: no free UDP ports on 127.0.0.1")


def test_id():
    """Letters and digits only (the sim settings' format)."""
    return "%x%06x" % (os.getpid(), random.getrandbits(24))


def refused_by_test_id(log_text):
    """The joiner's log says the host is another run's."""
    return "GDL_NET_TEST_ID" in log_text
