"""The heavy-job lock for tools/ci.py and the scripts that take it. The
public repository runs one job at a time by hand, so the lock does nothing."""

import contextlib
import sys


def hold(name, priority=None):
    return contextlib.nullcontext()


if __name__ == "__main__":
    if sys.argv[1:] == ["--self-test"]:
        print("heavy_lock self-test: PASS")
    elif sys.argv[1:2] == ["run"] and "--" in sys.argv:
        import subprocess
        sys.exit(subprocess.call(sys.argv[sys.argv.index("--") + 1:]))
    else:
        print("heavy_lock: nothing to hold in the public repository")
