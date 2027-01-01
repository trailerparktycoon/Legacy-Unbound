#!/usr/bin/env python3
"""A week of the online server in a few lines, from its hourly counts.

    python server/deploy/relay_summary.py            # the last 7 days
    python server/deploy/relay_summary.py --days 30
    python server/deploy/relay_summary.py --file hourly.log   # a copy, not the VM

Reads /var/lib/gdl-relay/hourly.log (and .1) and the health check's
restarts from the VM over SSH (vmenv.py), or from --file. Counts only, as
the files are: no addresses or codes.
"""
import argparse
import datetime
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vmenv  # noqa: E402

# Regular files only, and at most 16 MB (years of lines): the relay writes
# them, so what is there is its word.
FETCH = ("sudo sh -c 'for f in hourly.log.1 hourly.log; do f=/var/lib/gdl-relay/$f; "
         "if [ -f $f ] && [ ! -L $f ]; then head -c 16777216 $f; fi; done; "
         "echo ===; cat /var/lib/gdl-relay-health/restarts.log 2>/dev/null; true'")


def parse_t(s):
    return datetime.datetime.strptime(s, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=datetime.timezone.utc)


def summary(lines, restarts, days, now):
    since = now - datetime.timedelta(days=days)
    hours = []
    for line in lines:
        try:
            h = json.loads(line)
            if parse_t(h["t"]) >= since:
                hours.append(h)
        except (ValueError, KeyError):
            continue
    out = ["gdl-relay, %s to %s (UTC)" % (since.strftime("%Y-%m-%d %H:%M"), now.strftime("%Y-%m-%d %H:%M"))]
    if not hours:
        out.append("no hourly lines in that time")
        return out
    tot = lambda k: sum(h.get(k, 0) for h in hours)  # noqa: E731
    peak = max(hours, key=lambda h: h.get("peak_players", 0))
    busy = [h for h in hours if h.get("peak_players", 0) > 0]
    out.append("hours recorded: %d of %d (a gap is the server down or restarted: lines count from each start)"
               % (len(hours), days * 24))
    out.append("rooms made %d, joins %d; most at once: %d players in %d rooms (%s)" % (
        tot("rooms_made"), tot("joins"), peak.get("peak_players", 0), peak.get("peak_rooms", 0), peak["t"]))
    out.append("hours with anyone playing: %d" % len(busy))
    d, r = sum(h.get("links_direct", 0) for h in busy), sum(h.get("links_relayed", 0) for h in busy)
    out.append("links seen at the hour: %d direct, %d relayed%s; %d without a direct path, %d reconnects, "
               "%d removed by their host" % (d, r, " (%d%% relayed)" % (100 * r // (d + r)) if d + r else "",
                                             tot("punch_failed"), tot("reconnects"), tot("removed")))
    out.append("relayed %.2f GB; this month %.1f GB (cap in the unit: 9000)" % (
        tot("relayed_mb") / 1000, hours[-1].get("month_gb", 0)))
    for key, what in (("refused", "refused (ERRORs by reason)"), ("dropped", "packets dropped")):
        agg = {}
        for h in hours:
            for k, v in (h.get(key) or {}).items():
                agg[k] = agg.get(k, 0) + v
        out.append("%s: %s" % (what, ", ".join("%s %d" % kv for kv in sorted(agg.items(), key=lambda kv: -kv[1]))
                                 or "none"))
    rs = [t for t in restarts if t.strip() and parse_t(t.strip()) >= since]
    out.append("health-check restarts: %d%s" % (len(rs), (" (last %s)" % rs[-1].strip()) if rs else ""))
    out.append("up %.1f days at the last line" % (hours[-1].get("uptime_s", 0) / 86400))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    vmenv.add_args(ap)
    ap.add_argument("--days", type=int, default=7)
    ap.add_argument("--file", help="read this hourly.log instead of the VM's")
    a = ap.parse_args()
    if a.file:
        lines, restarts = open(a.file).read().splitlines(), []
    else:
        vm = vmenv.VM(a)
        r = subprocess.run(vm.ssh(FETCH), capture_output=True, text=True, timeout=300)
        if r.returncode != 0:
            sys.exit("relay_summary: %s" % vm.redact(r.stderr.strip())[-300:])
        stats, _, rest = r.stdout.partition("===")
        lines, restarts = stats.splitlines(), rest.splitlines()
    out = "\n".join(summary(lines, restarts, a.days, datetime.datetime.now(datetime.timezone.utc)))
    print(vm.redact(out) if not a.file else out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
