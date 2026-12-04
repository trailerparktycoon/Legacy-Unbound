#!/usr/bin/env python3
"""A bad network between LAN play machines, for tests (docs/netplay.md).

A UDP proxy: consoles send to --listen as if it were the host, and each
one's packets go on to --to (the host) from a port of its own, so the host
sees one address per console. Both ways, every datagram can be held back
(latency and jitter), dropped (loss and timed outages), sent twice or held
longer than the ones after it (reordered). --rebind moves a console to a
new port at the given times, as a router's NAT can; the host should
follow it.

  python tools/scripts/badnet.py --listen 127.0.0.1:47475 --to 127.0.0.1:47474 \\
      --rtt 100 --jitter 10 --loss 5 --dup 1 --reorder 2 --outage 30:3

Times for --outage and --rebind are seconds from the first packet. The
counts (and the largest datagram seen each way) are printed every 10 s and
at the end, and written to --stats every second.
"""
import argparse
import bisect
import heapq
import json
import random
import select
import socket
import sys
import time


def addr(text):
    host, _, port = text.rpartition(":")
    if not host or not port.isdigit():
        raise argparse.ArgumentTypeError("want host:port, got %r" % text)
    return host, int(port)


def span(text):
    try:
        start, length = (float(x) for x in text.split(":"))
    except ValueError:
        raise argparse.ArgumentTypeError("want START:LENGTH in seconds, got %r" % text)
    return start, length


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__)
    ap.add_argument("--listen", type=addr, required=True, help="host:port the consoles send to")
    ap.add_argument("--to", type=addr, required=True, help="host:port of the real host")
    ap.add_argument("--rtt", type=float, default=0.0, help="round trip added, ms (half each way)")
    ap.add_argument("--rtt-step", type=span, action="append", default=[], metavar="T:MS",
                    help="from T seconds after the first datagram on, the round trip is MS (repeatable)")
    ap.add_argument("--delay", type=float, default=None, help="one-way latency, ms (instead of --rtt)")
    ap.add_argument("--jitter", type=float, default=0.0, help="each datagram's latency varies by up to +-ms")
    ap.add_argument("--loss", type=float, default=0.0, help="percent of datagrams dropped, each way")
    ap.add_argument("--dup", type=float, default=0.0, help="percent sent twice")
    ap.add_argument("--reorder", type=float, default=0.0, help="percent held back so later ones pass them")
    ap.add_argument("--reorder-ms", type=float, default=40.0, help="how much longer those are held, ms")
    ap.add_argument("--outage", type=span, action="append", default=[],
                    help="START:LENGTH s with nothing getting through either way (repeatable)")
    ap.add_argument("--rebind", type=float, action="append", default=[],
                    help="at this second each console's packets come from a new port (repeatable)")
    ap.add_argument("--wifi", action="store_true",
                    help="Wi-Fi-like latency on top of --rtt: spikes, bursts and stalls, in order (see below)")
    ap.add_argument("--spike-pct", type=float, default=15.0, help="--wifi: percent of datagrams 5-40 ms late")
    ap.add_argument("--burst-every", type=float, default=6.0, help="--wifi: mean seconds between busy bursts")
    ap.add_argument("--stall-every", type=float, default=15.0, help="--wifi: mean seconds between stalls (0: none)")
    ap.add_argument("--stall-ms", type=span, default=(100.0, 200.0), help="--wifi: LO:HI stall length, ms")
    ap.add_argument("--calm", type=float, default=0.0,
                    help="--wifi: none of it for this many seconds from the first packet (a quiet lobby)")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--duration", type=float, default=0.0, help="stop after this many seconds (0: never)")
    ap.add_argument("--stats", default=None, help="file the counts go to, as JSON, every second")
    a = ap.parse_args()

    if sys.platform == "win32":
        # select() waits in the system timer's steps, 15.6 ms unless asked
        # for 1 ms: that alone added about 30 ms to a round trip.
        import ctypes
        ctypes.windll.winmm.timeBeginPeriod(1)
    one_way = (a.rtt / 2.0 if a.delay is None else a.delay) / 1000.0
    rng = random.Random(a.seed)
    lsock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    lsock.bind(a.listen)
    lsock.setblocking(False)
    up_host = a.listen[0] if a.listen[0] not in ("0.0.0.0", "") else ""

    clients = {}   # console address -> its socket toward the host
    back = {}      # that socket -> console address
    queue = []     # (due, seq, console, destination, data, direction)
    seq = 0
    first = None
    rebinds = sorted(a.rebind)
    stats = {d: {"got": 0, "sent": 0, "lost": 0, "outage": 0, "dup": 0, "reordered": 0, "bytes": 0, "largest": 0}
             for d in ("to_host", "to_console")}
    started = time.perf_counter()
    last_stats = last_print = started

    def upstream(console):
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.bind((up_host, 0))
        s.setblocking(False)
        clients[console] = s
        back[s] = console
        return s

    def in_outage(t):
        return any(st <= t < st + ln for st, ln in a.outage)

    # --wifi: the busy bursts and stalls are drawn up front from the seed (s
    # from the first packet), so runs of different builds meet the same ones.
    wrng = random.Random(a.seed * 7919 + 1)
    bursts, stalls = [], []
    if a.wifi:
        t = 0.0
        while t < 7200:
            t += wrng.expovariate(1.0 / a.burst_every)
            bursts.append((t, wrng.uniform(0.3, 1.0)))
        t = 0.0
        while a.stall_every and t < 7200:
            t += wrng.expovariate(1.0 / a.stall_every)
            stalls.append((t, wrng.uniform(*a.stall_ms) / 1000.0))
    last_due = {"to_host": 0.0, "to_console": 0.0}
    wifi_stats = {"spikes": 0, "in_burst": 0, "stalled": 0}

    def wifi_due(t, now, d, direction):
        """When a datagram taken at t (s from the first packet) arrives: a
        spike or a busy burst adds latency, a stall holds everything until
        it ends (then it all comes at once), and nothing passes another."""
        def inside(spans, t):
            k = bisect.bisect_right(spans, (t, float("inf"))) - 1
            return spans[k] if k >= 0 and spans[k][0] <= t < spans[k][0] + spans[k][1] else None

        extra = wrng.uniform(0.0, 3.0)
        if inside(bursts, t):
            extra += wrng.uniform(10.0, 40.0)
            wifi_stats["in_burst"] += 1
        elif wrng.random() * 100 < a.spike_pct:
            extra += wrng.uniform(5.0, 40.0)
            wifi_stats["spikes"] += 1
        due = now + d + extra / 1000.0
        s = inside(stalls, t)
        if s:
            due = max(due, now + (s[0] + s[1] - t) + 0.0005)
            wifi_stats["stalled"] += 1
        due = max(due, last_due[direction])
        last_due[direction] = due
        return due

    def write_stats(final=False):
        snap = {"elapsed_s": round(time.perf_counter() - started, 1), "consoles": len(clients),
                "settings": {"one_way_ms": one_way * 1000, "jitter_ms": a.jitter, "loss_pct": a.loss,
                             "dup_pct": a.dup, "reorder_pct": a.reorder, "outages": a.outage,
                             "rebinds": a.rebind, "wifi": a.wifi},
                **stats}
        if a.wifi:
            snap["wifi"] = dict(wifi_stats, stalls_so_far=sum(1 for s in stalls if s[0] < snap["elapsed_s"]))
        if a.stats:
            with open(a.stats, "w") as f:
                json.dump(snap, f, indent=1)
        if final or time.perf_counter() - last_print >= 10:
            line = " | ".join("%s: got %d sent %d lost %d outage %d dup %d reordered %d largest %d B" % (
                d, s["got"], s["sent"], s["lost"], s["outage"], s["dup"], s["reordered"], s["largest"])
                for d, s in stats.items())
            print("badnet: %.0f s: %s" % (snap["elapsed_s"], line), flush=True)
            return True
        return False

    def take(data, console, dest, direction):
        nonlocal seq
        st = stats[direction]
        st["got"] += 1
        st["bytes"] += len(data)
        st["largest"] = max(st["largest"], len(data))
        t = time.perf_counter() - first
        if in_outage(t):
            st["outage"] += 1
            return
        if rng.random() * 100 < a.loss:
            st["lost"] += 1
            return
        copies = 2 if rng.random() * 100 < a.dup else 1
        if copies == 2:
            st["dup"] += 1
        for _ in range(copies):
            ow = one_way
            for st_t, st_ms in sorted(a.rtt_step):
                if t >= st_t:
                    ow = st_ms / 2000.0
            d = ow + (rng.uniform(-a.jitter, a.jitter) / 1000.0 if a.jitter else 0.0)
            if rng.random() * 100 < a.reorder:
                d += a.reorder_ms / 1000.0
                st["reordered"] += 1
            seq += 1
            now = time.perf_counter()
            if a.wifi and t >= a.calm:
                due = wifi_due(t, now, max(0.0, d), direction)
            elif a.wifi:  # in order, as Wi-Fi delivers
                due = max(now + max(0.0, d), last_due[direction])
                last_due[direction] = due
            else:
                due = now + max(0.0, d)
            heapq.heappush(queue, (due, seq, console, dest, data, direction))

    print("badnet: %s:%d -> %s:%d, %.0f ms each way, jitter %.0f ms, loss %.1f%%, dup %.1f%%, reorder %.1f%%%s%s"
          % (a.listen + a.to + (one_way * 1000, a.jitter, a.loss, a.dup, a.reorder)
             + (", outages " + ", ".join("%g s for %g s" % o for o in a.outage) if a.outage else "",)
             + (", rebind at " + ", ".join("%g s" % r for r in a.rebind) if a.rebind else "",)), flush=True)
    if a.wifi:
        print("badnet: Wi-Fi: %.0f%% spikes of 5-40 ms, busy bursts (+10-40 ms) every %g s, stalls of %g-%g ms "
              "every %g s; first stalls at %s s" % (a.spike_pct, a.burst_every, a.stall_ms[0], a.stall_ms[1],
                                                    a.stall_every, ", ".join("%.1f" % s[0] for s in stalls[:5])),
              flush=True)
    try:
        while True:
            now = time.perf_counter()
            if a.duration and now - started >= a.duration:
                break
            if first is not None and rebinds and now - first >= rebinds[0]:
                rebinds.pop(0)
                for console, s in list(clients.items()):
                    del back[s]
                    s.close()
                    n = upstream(console)
                    print("badnet: %.1f s: %s:%d now reaches the host from port %d" % (
                        now - first, console[0], console[1], n.getsockname()[1]), flush=True)
            while queue and queue[0][0] <= now:
                _, _, console, dst, data, dirn = heapq.heappop(queue)
                # Toward the host from the console's port as it is now (a
                # rebind moves the ones still queued too).
                so = clients.get(console) if dirn == "to_host" else lsock
                if so is None:
                    continue
                try:
                    so.sendto(data, dst)
                    stats[dirn]["sent"] += 1
                except OSError:
                    pass  # an unreachable console
            wait = 0.05
            if queue:
                wait = min(wait, max(0.0, queue[0][0] - time.perf_counter()))
            socks = [lsock] + list(back)
            if sys.platform == "win32" and queue and wait < 0.02:
                # Windows' select() oversleeps short waits by up to a timer
                # step; time.sleep() has the fine timer (Python 3.11+).
                time.sleep(min(wait, 0.0005))
                wait = 0.0
            try:
                ready, _, _ = select.select(socks, [], [], wait)
            except OSError:
                continue
            for s in ready:
                while True:
                    try:
                        data, src = s.recvfrom(65536)
                    except (BlockingIOError, InterruptedError):
                        break
                    except OSError:
                        break  # Windows reports an ICMP "port unreachable" here
                    if first is None:
                        first = time.perf_counter()
                    if s is lsock:
                        if src not in clients:
                            upstream(src)
                        take(data, src, a.to, "to_host")
                    elif s in back:
                        take(data, back[s], back[s], "to_console")
            now = time.perf_counter()
            if now - last_stats >= 1.0:
                if write_stats():
                    last_print = now
                last_stats = now
    except KeyboardInterrupt:
        pass
    write_stats(final=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
