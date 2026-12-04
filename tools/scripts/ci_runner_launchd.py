#!/usr/bin/env python3
"""Start tools/ci_runner.py at login on the Mac, and keep it running.

    python3 tools/scripts/ci_runner_launchd.py install    # write and load it
    python3 tools/scripts/ci_runner_launchd.py uninstall  # unload and remove it
    python3 tools/scripts/ci_runner_launchd.py status

Writes a per-user LaunchAgent (~/Library/LaunchAgents/LABEL.plist) that runs
this checkout's tools/ci_runner.py with the Python running this script
(3.10 or later, with capstone, which the Mac game build's switch_stubs.py
needs), restarting it if it exits. CMake and ninja come from Homebrew
(brew install cmake ninja). A venv in build/ serves:

    /opt/homebrew/bin/python3 -m venv build/ci-venv
    build/ci-venv/bin/pip install capstone
    build/ci-venv/bin/python tools/scripts/ci_runner_launchd.py install
 Its output goes to
build/ci-runner.out in this checkout. Nothing outside the user's own
LaunchAgents folder is touched.
"""
import os
import plistlib
import subprocess
import sys

LABEL = "com.trailerparktycoon.gdl-port.ci-runner"
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PLIST = os.path.expanduser("~/Library/LaunchAgents/%s.plist" % LABEL)


def launchctl(*args):
    return subprocess.run(["launchctl", *args], text=True, capture_output=True)


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else "status"
    if sys.platform != "darwin":
        sys.exit("ci_runner_launchd: macOS only")
    domain = "gui/%d" % os.getuid()
    if cmd == "install":
        if sys.version_info < (3, 10):
            sys.exit("ci_runner_launchd: run it with Python 3.10 or later (it becomes the runner's)")
        try:
            import capstone  # noqa: F401
        except ImportError:
            sys.exit("ci_runner_launchd: this Python has no capstone (see the usage above)")
        for tool in ("cmake", "ninja"):
            if not os.path.exists(os.path.join("/opt/homebrew/bin", tool)):
                sys.exit("ci_runner_launchd: no %s in /opt/homebrew/bin (brew install %s)" % (tool, tool))
        os.makedirs(os.path.join(ROOT, "build"), exist_ok=True)
        out = os.path.join(ROOT, "build", "ci-runner.out")
        # gh, git, cmake and ninja live in Homebrew's folder. Interactive:
        # a Background or Standard agent's timers are coalesced (a 50 ms
        # select() wakes ~140 ms late), so badnet.py's 100 ms session in
        # ci.py's state step measures twice that and never rolls back.
        path = os.pathsep.join(["/opt/homebrew/bin", "/usr/local/bin", "/usr/bin", "/bin",
                                "/usr/sbin", "/sbin"])
        plist = {"Label": LABEL, "ProgramArguments": [sys.executable, os.path.join(ROOT, "tools", "ci_runner.py")],
                 "WorkingDirectory": ROOT, "RunAtLoad": True, "KeepAlive": True, "ThrottleInterval": 60,
                 "StandardOutPath": out, "StandardErrorPath": out,
                 "EnvironmentVariables": {"PATH": path}, "ProcessType": "Interactive"}
        os.makedirs(os.path.dirname(PLIST), exist_ok=True)
        launchctl("bootout", domain + "/" + LABEL)
        with open(PLIST, "wb") as f:
            plistlib.dump(plist, f)
        r = launchctl("bootstrap", domain, PLIST)
        if r.returncode:
            sys.exit("ci_runner_launchd: launchctl bootstrap failed: " + (r.stderr or r.stdout).strip())
        print("ci_runner_launchd: %s loaded; log %s" % (LABEL, out))
    elif cmd == "uninstall":
        launchctl("bootout", domain + "/" + LABEL)
        if os.path.exists(PLIST):
            os.remove(PLIST)
        print("ci_runner_launchd: %s removed" % LABEL)
    elif cmd == "status":
        r = launchctl("print", domain + "/" + LABEL)
        state = [l.strip() for l in r.stdout.splitlines() if l.strip().startswith(("state =", "pid ="))]
        print("ci_runner_launchd: %s" % ("; ".join(state) if r.returncode == 0 else "not loaded"))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
