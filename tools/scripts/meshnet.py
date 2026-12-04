#!/usr/bin/env python3
"""A bad network for a whole LAN session, every link its own (netstress.py,
docs/netplay.md "Stress test").

badnet.py sits on one link (the joiners and the host). This one stands
for the network of a session of a host and N joiners: joiner i sends to
127.0.0.1:BASE+i as if it were the host, and its packets reach the host
from a socket of their own (the address the host hears for it, and puts
in its roster for the mesh). Packets for joiner i that come to that
socket from another joiner j (the mesh's joiner-to-joiner pads) go on to
i from a socket standing for j, so each joiner sees each other joiner at
an address of its own and its answers come back the same way. Every
direction of every link (host-i, i-j) has its own delay, jitter, loss,
duplicates and reordering, all seeded, or is blocked (nothing gets
through: a pair that can't reach each other, which falls back to the
host's merged pads).

    python tools/scripts/meshnet.py --host 127.0.0.1:61000 --base 61001 --joiners 3 \\
        --link "h1=40,5,1,0,0" --link "12=20,0,0,0,0" --link "23=block" --seed 7 --stats net.json

A --link KEY=SPEC: KEY h<i> for the host and joiner i, <i><j> for joiners
i and j (both directions); SPEC delay_ms,jitter_ms,loss%,dup%,reorder% or
"block". Links not given are straight (no delay).
"""
import argparse
import heapq
import json
import random
import select
import socket
import sys
import time


class Link:
    def __init__(self, spec, rng):
        self.block = spec == "block"
        v = [0.0] * 5 if self.block or not spec else [float(x) for x in spec.split(",")]
        self.delay, self.jitter, self.loss, self.dup, self.reorder = (v + [0.0] * 5)[:5]
        self.rng = rng
        self.n = {"got": 0, "sent": 0, "lost": 0, "dup": 0, "reordered": 0, "blocked": 0}

    def dues(self, now):
        """When the copies of a datagram taken now arrive (none: dropped)."""
        self.n["got"] += 1
        if self.block:
            self.n["blocked"] += 1
            return []
        if self.rng.random() * 100 < self.loss:
            self.n["lost"] += 1
            return []
        copies = 2 if self.rng.random() * 100 < self.dup else 1
        if copies == 2:
            self.n["dup"] += 1
        out = []
        for _ in range(copies):
            d = self.delay + (self.rng.uniform(-self.jitter, self.jitter) if self.jitter else 0.0)
            if self.rng.random() * 100 < self.reorder:
                d += 40.0
                self.n["reordered"] += 1
            out.append(now + max(0.0, d) / 1000.0)
        return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__)
    ap.add_argument("--host", required=True, help="host:port of the real host")
    ap.add_argument("--base", type=int, required=True, help="joiner i sends to 127.0.0.1:BASE+i-1")
    ap.add_argument("--joiners", type=int, required=True)
    ap.add_argument("--link", action="append", default=[])
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--stats", default=None)
    a = ap.parse_args()
    if sys.platform == "win32":
        import ctypes
        ctypes.windll.winmm.timeBeginPeriod(1)
    hh, hp = a.host.rsplit(":", 1)
    host = (hh, int(hp))
    n = a.joiners
    rng = random.Random(a.seed)
    specs = dict(kv.split("=", 1) for kv in a.link)
    links = {}
    for i in range(1, n + 1):
        s = specs.get("h%d" % i, "")
        links[(0, i)] = Link(s, random.Random(rng.getrandbits(32)))
        links[(i, 0)] = Link(s, random.Random(rng.getrandbits(32)))
        for j in range(1, n + 1):
            if i != j:
                s = specs.get("%d%d" % (min(i, j), max(i, j)), "")
                links[(i, j)] = Link(s, random.Random(rng.getrandbits(32)))

    def udp(port=0):
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.bind(("127.0.0.1", port))
        s.setblocking(False)
        return s

    listen = {i: udp(a.base + i - 1) for i in range(1, n + 1)}   # joiner i -> "the host"
    up = {i: udp() for i in range(1, n + 1)}                      # joiner i as the host sees it
    pair = {(j, i): udp() for i in range(1, n + 1) for j in range(1, n + 1) if i != j}  # j as i sees it
    console = {}   # joiner i's real address
    role = {}      # a socket -> what it is
    for i, s in listen.items():
        role[s] = ("listen", i)
    for i, s in up.items():
        role[s] = ("up", i)
    for k, s in pair.items():
        role[s] = ("pair",) + k
    queue, seq = [], 0

    def put(link, data, sock, dest):
        nonlocal seq
        for due in links[link].dues(time.perf_counter()):
            seq += 1
            heapq.heappush(queue, (due, seq, link, sock, dest, data))

    last = time.perf_counter()
    print("meshnet: host %s:%d, %d joiners on %d..%d, %s" % (host + (n, a.base, a.base + n - 1, specs)),
          flush=True)
    try:
        while True:
            now = time.perf_counter()
            while queue and queue[0][0] <= now:
                _, _, link, sock, dest, data = heapq.heappop(queue)
                try:
                    sock.sendto(data, dest)
                    links[link].n["sent"] += 1
                except OSError:
                    pass
            wait = 0.05 if not queue else max(0.0, queue[0][0] - time.perf_counter())
            if sys.platform == "win32" and queue and wait < 0.02:
                time.sleep(min(wait, 0.0005))
                wait = 0.0
            try:
                ready, _, _ = select.select(list(role), [], [], wait)
            except OSError:
                continue
            for s in ready:
                while True:
                    try:
                        data, src = s.recvfrom(65536)
                    except (BlockingIOError, InterruptedError):
                        break
                    except OSError:
                        break
                    r = role[s]
                    if r[0] == "listen":
                        i = r[1]
                        console[i] = src
                        put((i, 0), data, up[i], host)
                    elif r[0] == "up":
                        i = r[1]
                        if src == host:
                            if i in console:
                                put((0, i), data, listen[i], console[i])
                        else:
                            j = next((k for k, v in console.items() if v == src), None)
                            if j and j != i and i in console:
                                put((j, i), data, pair[(j, i)], console[i])
                    else:
                        _, j, i = r  # the socket stands for j to i: i is answering j
                        if console.get(i) == src and j in console:
                            put((i, j), data, pair[(i, j)], console[j])
            if time.perf_counter() - last >= 1.0:
                last = time.perf_counter()
                if a.stats:
                    with open(a.stats, "w") as fh:
                        json.dump({"%d-%d" % k: v.n for k, v in links.items()}, fh, indent=1)
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
