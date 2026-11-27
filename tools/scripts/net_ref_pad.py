"""The one-console pad script a netplay session's pads amount to.

Each console of a session plays its own port-0 script line at frame N on
frame N + delay, on its game port (docs/netplay.md). This writes the same
pads as one script, so a run of it with GDL_FRAME_US=34000 is the
reference the session's state hashes must match:

    python tools/scripts/net_ref_pad.py --delay 2 host.txt joiner.txt > ref.txt

The first script is port 0 (the host), the next ones ports 1, 2, 3 in the
order the joiners came in.
"""
import argparse
import sys


def events(path):
    """(frame, rest of line) for each line of a script's port 0."""
    out, frame = [], 0
    for raw in open(path, encoding="utf-8"):
        line = raw.split("#", 1)[0].split()
        if len(line) < 3:
            continue
        f, port, items = line[0], line[1], line[2:]
        frame = frame + int(f[1:]) if f.startswith("+") else int(f)
        if port == "0":
            out.append((frame, items))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--delay", type=int, default=2)
    ap.add_argument("scripts", nargs="+")
    a = ap.parse_args()
    lines = []
    for port, path in enumerate(a.scripts):
        lines.append((0, port, -1, ["NONE"]))
        for i, (f, items) in enumerate(events(path)):
            # The pad at frame N (N >= 1) is played at N + delay; frames
            # 0..delay have no buttons.
            lines.append((max(f, 1) + a.delay, port, i, items))
    lines.sort(key=lambda l: (l[0], l[1], l[2]))
    w = sys.stdout
    w.write("# netplay reference: delay %d, %s\n" % (a.delay, ", ".join(a.scripts)))
    for f, port, _, items in lines:
        w.write("%d %d %s\n" % (f, port, " ".join(items)))


if __name__ == "__main__":
    main()
