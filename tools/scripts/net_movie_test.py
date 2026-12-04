"""Movies in a LAN session (docs/movies.md, "In LAN and online games").

Two headless pc64 peers on localhost through netrun.py:

  skip     both play the movies; the host's pad script presses START at
           frame 200, during the Midway logo: the movie must end on the
           same frame on both.
  barrier  only the host plays them (the joiner has GDL_MOVIES=0) and
           nobody presses anything: the joiner waits, and both go on at
           the same frame once the host's movie has ended.

Each case checks the two consoles' state hashes match and their
"movie N: over at frame F" lines are the same. Exits 1 on a failure.

    python tools/scripts/net_movie_test.py [--exe build/pc64/RelWithDebInfo/gdl.exe]
"""
import argparse
import os
import re
import subprocess
import sys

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


def run_case(a, name, frames, port, host_extra, join_extra, want):
    out = os.path.join(WT, "scratch", "runs", name)
    cmd = [sys.executable, os.path.join(SCR, "netrun.py"), name, "--frames", str(frames), "--no-ref",
           "--port", str(port), "--exe", a.exe, "--host-extra", host_extra, "--join-extra", join_extra]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
    ok = "host vs join1: MATCH" in r.stdout
    overs = {}
    for role in ("host", "join1"):
        log = open(os.path.join(out, role, "gdl.log"), errors="replace").read()
        overs[role] = re.findall(r"net: movie (\d+): over at frame (\d+)", log)
    if not overs["host"] or overs["host"] != overs["join1"]:
        ok = False
    if want and not re.search(want, open(os.path.join(out, "host", "gdl.log"), errors="replace").read()):
        ok = False
    print("%s: %s; hashes %s; movies over: host %s, joiner %s" % (
        name, "PASS" if ok else "FAIL", "match" if "host vs join1: MATCH" in r.stdout else "DIFFER",
        overs["host"], overs["join1"]))
    if not ok:
        print(r.stdout + r.stderr)
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", default=os.path.join(WT, "build", "pc64", "RelWithDebInfo", "gdl.exe"))
    a = ap.parse_args()
    idle = os.path.join(WT, "scratch", "runs", "idle_pad.txt")
    os.makedirs(os.path.dirname(idle), exist_ok=True)
    with open(idle, "w") as f:
        f.write("0 0 NONE\n")
    ok = run_case(a, "movie_skip", 600, 47730, "GDL_MOVIES=1", "GDL_MOVIES=1", r"midway\.wmv skipped")
    ok = run_case(a, "movie_barrier", 400, 47740, "GDL_MOVIES=1,GDL_PAD_SCRIPT=" + idle,
                  "GDL_MOVIES=0,GDL_PAD_SCRIPT=" + idle, r"movie 1: done here at frame") and ok
    print("PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
