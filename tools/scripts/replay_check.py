#!/usr/bin/env python3
"""Run the game the same way twice and check the runs match frame for frame.

    python3 tools/scripts/replay_check.py --exe build/w32/boot/gdlboot.exe \\
        --disc <main checkout>/assets/disc [--pad-script tools/scripts/replay_pad.txt] \\
        [--frames 1800] [--every 60] [--runs 2] [--out build/replay]

Two --exe paths compare two builds instead (run 0 the first, run 1 the
second, and so on), such as GDL_FUNCTIONAL_C OFF against ON. --alt-env
sets variables for the odd runs only, such as GDL_RECOMP=1 to compare the
recompiled C against the original x86 in one build. --log-ignore drops log
lines that are expected to differ between them, such as the import counts.

Each run is headless with the fixed clock, in its own folder under --out
with an empty user folder (so saves and options from one run can't reach
the next), and saves a frame every --every frames (GDL_SHOT). The script
compares the frames' SHA-1 across runs and prints the first frame that
differs, then the log lines that differ. The frames hold game graphics, so
they stay under build/ and are never committed; delete --out when done.

Exit status: 0 the runs match, 1 they differ, 2 a run failed.
"""

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
from decomp_dir import decomp_dir  # GDL_DECOMP_DIR, else decomp/

# No console window for any child on Windows (the runs are headless; a
# console app started from a windowless parent would open one).
if os.name == "nt":
    _popen_init = subprocess.Popen.__init__

    def _no_window(self, *args, **kwargs):
        kwargs.setdefault("creationflags", 0x08000000)  # CREATE_NO_WINDOW
        _popen_init(self, *args, **kwargs)

    subprocess.Popen.__init__ = _no_window

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# Host addresses in the boot log's stack traces change from run to run.
HOST_ADDR = re.compile(r"0x[0-9A-Fa-f]{8,}|\b[0-9A-Fa-f]{8}(?= \(host\))")
# The frame lines give the wall time, which no two runs share.
WALL = re.compile(r"\([\d.]+ s wall\)")


def run_once(args, index, shots):
    work = os.path.join(args.out, f"run{index}")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "user"))
    env = dict(os.environ)
    for k in [k for k in env if k.startswith("GDL_")]:
        del env[k]
    env.update({
        "GDL_HEADLESS": "1",
        "GDL_FIXED_CLOCK": "1",
        "GDL_FRAMES": str(args.frames),
        "GDL_SHOT": ",".join(str(f) for f in shots),
        "GDL_DISC_DIR": os.path.abspath(args.disc),
        "GDL_USER_DIR": os.path.join(work, "user"),
        "GDL_TIMEOUT": str(args.timeout),
        "SDL_AUDIODRIVER": "dummy",
    })
    if args.pad_script:
        env["GDL_PAD_SCRIPT"] = os.path.abspath(args.pad_script)
    env.update(kv.split("=", 1) for kv in args.env or ())
    if index % 2:
        env.update(kv.split("=", 1) for kv in args.alt_env or ())
    exe = args.exe[index % len(args.exe)]
    p = subprocess.run([os.path.abspath(exe)], cwd=work, env=env, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, universal_newlines=True, errors="replace")
    with open(os.path.join(work, "log.txt"), "w", encoding="utf-8") as f:
        f.write(p.stdout)
    frames = {}
    for n in shots:
        path = os.path.join(work, f"boot-{n}.ppm")
        if os.path.exists(path):
            with open(path, "rb") as f:
                frames[n] = hashlib.sha1(f.read()).hexdigest()
    log = [WALL.sub("(wall)", HOST_ADDR.sub("0x?", line)) for line in p.stdout.splitlines()
           if not (args.log_ignore and re.search(args.log_ignore, line))]
    return p.returncode, frames, log


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", required=True, nargs="+",
                    help="gdlboot.exe (or gdl) to run; two or more alternate between runs")
    ap.add_argument("--disc", required=True, help="the extracted disc (GDL_DISC_DIR)")
    ap.add_argument("--pad-script", help="GDL_PAD_SCRIPT for every run")
    ap.add_argument("--frames", type=int, default=1800)
    ap.add_argument("--every", type=int, default=60, help="save a frame every N frames")
    ap.add_argument("--runs", type=int, default=2)
    ap.add_argument("--timeout", type=int, default=60)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "replay"))
    ap.add_argument("--log-ignore", help="regex: log lines to leave out of the comparison")
    ap.add_argument("--env", nargs="+", metavar="NAME=VALUE",
                    help="environment for every run, e.g. GDL_ASPECT=16:9")
    ap.add_argument("--alt-env", nargs="+", metavar="NAME=VALUE",
                    help="environment for the odd runs only, e.g. GDL_RECOMP=1")
    args = ap.parse_args()
    if os.path.realpath(args.out).startswith(os.path.realpath(decomp_dir())):
        sys.exit("replay_check: --out must not be inside decomp/")

    shots = list(range(args.every, args.frames + 1, args.every))
    runs = []
    for i in range(args.runs):
        rc, frames, log = run_once(args, i, shots)
        print(f"run {i}: {args.exe[i % len(args.exe)]}: exit {rc}, "
              f"{len(frames)} of {len(shots)} frames saved")
        if rc != 0:
            print("\n".join(log[-15:]))
            return 2
        runs.append((frames, log))

    first, first_log = runs[0]
    status = 0
    for i, (frames, log) in enumerate(runs[1:], 1):
        diff = [n for n in shots if frames.get(n) != first.get(n)]
        if diff:
            status = 1
            print(f"run {i}: frames differ from run 0 from frame {diff[0]} on "
                  f"({len(diff)} of {len(shots)} saved frames)")
        else:
            print(f"run {i}: all {len(shots)} saved frames match run 0")
        if log != first_log:
            status = 1
            for j, (a, b) in enumerate(zip(first_log, log)):
                if a != b:
                    print(f"run {i}: log line {j + 1} differs:\n  run 0: {a}\n  run {i}: {b}")
                    break
            else:
                print(f"run {i}: log is {len(log)} lines, run 0's {len(first_log)}")
    print("MATCH" if status == 0 else "DIFFER")
    return status


if __name__ == "__main__":
    sys.exit(main())
