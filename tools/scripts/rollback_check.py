"""Compare a rollback run's state hashes with a run without rollback.

    python tools/scripts/rollback_check.py ref/statehash.txt rollback/statehash.txt [--upto N] [--skip-last N]

A rollback run logs a frame again each time it replays it; the last line
for a frame is the state it ended up with. Every frame both logs have must
match (up to N if given; --skip-last leaves out a run's last N frames, whose
remote pads were still predicted when it stopped). Exits 1 on a difference,
naming the first.
"""
import sys


def last_lines(path):
    out = {}
    for ln in open(path, errors="replace"):
        if ln[:1].isdigit():
            f, rest = ln.split(" ", 1)
            out[int(f)] = rest.strip()
    return out


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    upto = int(sys.argv[sys.argv.index("--upto") + 1]) if "--upto" in sys.argv else None
    skip = int(sys.argv[sys.argv.index("--skip-last") + 1]) if "--skip-last" in sys.argv else 0
    args = [a for a in args if not a.isdigit()]
    if len(args) < 2:
        sys.exit(__doc__)
    a, b = last_lines(args[0]), last_lines(args[1])
    end = max(b) - skip if b else 0
    frames = sorted(f for f in a if f in b and f <= end and (upto is None or f <= upto))
    bad = [f for f in frames if a[f] != b[f]]
    print("rollback_check: %d frames compared, %d differ" % (len(frames), len(bad)))
    if bad:
        f = bad[0]
        print("rollback_check: first at frame %d:\n  ref      %s\n  rollback %s" % (f, a[f], b[f]))
        sys.exit(1)


if __name__ == "__main__":
    main()
