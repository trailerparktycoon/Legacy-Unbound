#!/usr/bin/env python3
"""The Mac launcher's update end to end against tools/update_mock_server.py,
with no window and no network beyond localhost (docs/macos.md,
docs/updater.md).

    python3 tools/scripts/update_e2e_mac.py --app "build/dist/Legacy Unbound.app" --work DIR

In DIR (emptied first) it installs a copy of the app (package_macos.py's)
as the "older" build (GDL_UPDATE_CURRENT=1.0.0 standing in for its version)
with a planted disc folder, gdl.ini and save next to it and in a user
folder, and makes a v1.1.0 release: the same app with 1.1.0 in its
Info.plist, signed ad hoc again and zipped with ditto as
legacy-unbound-macos-arm64.zip. Then:

  - a dev build never asks the feed;
  - `update check` sees v1.1.0, and nothing newer at 1.1.0;
  - against the bad feed (a wrong hash for the zip) `update apply` fails
    and changes nothing, leaving no staging folder or .old app;
  - in notify mode `update apply` only names the release page;
  - `update apply` swaps in the release's app (version 1.1.0, its
    signature valid), leaves the running one as Legacy Unbound.app.old,
    and leaves the planted files alone;
  - the new app's next start removes the .old app;
  - a token set in the environment never reaches the mock.

With --gui it instead drives the launcher's window (shown for a few
seconds): GDL_UPDATE_TEST_APPLY stands in for clicking Update, and the
window's own restart must start the new app's launcher, which removes the
.old app. --shot saves the screen with the new launcher up.

Prints PASS or the first failure, and exits 0 or 1.
"""

import argparse
import hashlib
import json
import os
import plistlib
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
APP = "Legacy Unbound.app"
ZIP = "legacy-unbound-macos-arm64.zip"


def sha(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def version_of(app):
    with open(os.path.join(app, "Contents", "Info.plist"), "rb") as f:
        return plistlib.load(f)["CFBundleShortVersionString"]


def signed(app):
    return subprocess.run(["codesign", "--verify", "--deep", "--strict", app],
                          capture_output=True).returncode == 0


class Fail(Exception):
    pass


def check(cond, what):
    if not cond:
        raise Fail(what)
    print("ok      " + what, flush=True)


class Done(Exception):
    pass


def launchers(app):
    """The pids of launchers running from app (not .old)."""
    exe = os.path.join(app, "Contents", "MacOS", "gdl-launcher")
    p = subprocess.run(["pgrep", "-f", "^" + exe + "$"], capture_output=True, text=True)
    return [int(x) for x in p.stdout.split()]


def wait_for(cond, secs):
    end = time.time() + secs
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.25)
    return cond()


def gui(app, install, env, leftovers, shot):
    exe = os.path.join(app, "Contents", "MacOS", "gdl-launcher")
    genv = dict(env, GDL_UPDATE_CURRENT="1.0.0", GDL_UPDATE_MODE="apply", GDL_UPDATE_TEST_APPLY="1")
    for k in ("GDL_HEADLESS", "SDL_VIDEODRIVER"):
        genv.pop(k, None)
    # Its output to a file: the launcher it starts again inherits it, and a
    # pipe would stay open while that one runs.
    log = os.path.join(os.path.dirname(install), "gui.log")
    with open(log, "w") as f:
        first = subprocess.Popen([exe], env=genv, cwd=install, stdout=f, stderr=subprocess.STDOUT)
    new = []
    try:
        try:
            first.wait(timeout=120)
        except subprocess.TimeoutExpired:
            first.kill()
            first.wait()
            raise Fail("gui: the first launcher didn't update and quit in 120 s")
        print("$ gdl-launcher (window)\n" + open(log, encoding="utf-8", errors="replace").read(), flush=True)
        check(first.returncode == 0, "gui: the first launcher quit cleanly after the update")
        check(version_of(app) == "1.1.0" and signed(app), "gui: the app in place is 1.1.0, signature valid")
        check(wait_for(lambda: launchers(app), 15), "gui: the window's restart started the new app's launcher")
        new = launchers(app)
        check(wait_for(lambda: not leftovers(), 15), "gui: the new launcher's start removed the .old app")
        if shot:
            time.sleep(2)
            subprocess.run(["screencapture", "-x", shot], check=False)
        check(launchers(app) == new, "gui: the new launcher is still up")
    finally:
        for pid in new or launchers(app):
            subprocess.run(["kill", str(pid)])
        wait_for(lambda: not launchers(app), 10)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--app", required=True, help="package_macos.py's Legacy Unbound.app")
    ap.add_argument("--work", required=True)
    ap.add_argument("--gui", action="store_true", help="the window's update and restart instead of --cli")
    ap.add_argument("--shot", help="with --gui: a screenshot (PNG) with the new launcher up")
    args = ap.parse_args()
    work = os.path.abspath(args.work)
    shutil.rmtree(work, ignore_errors=True)
    install, user, rel, stage = (os.path.join(work, d) for d in ("install", "user", "release", "stage"))
    log = os.path.join(work, "mock.log")
    app = os.path.join(install, APP)

    # The older install, and the player's files beside it and in the user
    # folder (stand-ins: no game file is read or written).
    os.makedirs(install)
    subprocess.run(["ditto", args.app, app], check=True)
    planted = {os.path.join(install, "disc", "default.xbe"): b"stand-in, not a game file\n",
               os.path.join(install, "gdl.ini"): b"[video]\nvsync = 1\n",
               os.path.join(user, "gdl.ini"): b"[video]\nfullscreen = 1\n",
               os.path.join(user, "xbox", "u", "slot0.sav"): b"\x01save\x02"}
    for p, data in planted.items():
        write(p, data)
    before = {p: sha(p) for p in planted}
    old_launcher = sha(os.path.join(app, "Contents", "MacOS", "gdl-launcher"))

    # The release: the same app at 1.1.0, signed again, zipped as the
    # updater wants it.
    new = os.path.join(stage, APP)
    os.makedirs(stage)
    subprocess.run(["ditto", args.app, new], check=True)
    plist = os.path.join(new, "Contents", "Info.plist")
    with open(plist, "rb") as f:
        info = plistlib.load(f)
    info["CFBundleShortVersionString"] = info["CFBundleVersion"] = "1.1.0"
    with open(plist, "wb") as f:
        plistlib.dump(info, f)
    subprocess.run(["codesign", "--force", "--sign", "-", "--timestamp=none", new], check=True,
                   capture_output=True)
    os.makedirs(rel)
    subprocess.run(["ditto", "-c", "-k", "--sequesterRsrc", "--keepParent", new, os.path.join(rel, ZIP)],
                   check=True)
    write(os.path.join(rel, "gdl.nro"), b"switch 1.1.0\n")

    mock = subprocess.Popen([sys.executable, os.path.join(ROOT, "tools", "update_mock_server.py"),
                             "--assets", rel, "--tag", "v1.1.0", "--log", log, "--bad", ZIP],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    try:
        line = mock.stdout.readline().split()
        if len(line) != 2 or line[0] != "listening":
            raise Fail("the mock server didn't start")
        base = "http://127.0.0.1:%s" % line[1]
        env = dict(os.environ, GDL_HEADLESS="1", GDL_USER_DIR=user, GDL_UPDATE_TOKEN="test-token-never-sent",
                   GDL_UPDATE_URL=base + "/good/releases/latest", SDL_AUDIODRIVER="dummy",
                   SDL_VIDEODRIVER="offscreen")
        for k in ("GDL_CONFIG", "GDL_UPDATE_CURRENT", "GDL_EXE", "GDL_UPDATE_MODE", "GDL_DISC_DIR"):
            env.pop(k, None)

        def run(cmd, **extra):
            exe = os.path.join(app, "Contents", "MacOS", "gdl-launcher")
            p = subprocess.run([exe, "--cli"] + cmd, env=dict(env, **extra), cwd=work, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, text=True, timeout=120)
            print("$ gdl-launcher %s\n%s%s" % (" ".join(cmd), p.stdout, p.stderr), flush=True)
            return p

        def requests():
            return open(log, encoding="utf-8").read().splitlines() if os.path.exists(log) else []

        def leftovers():
            return [n for n in os.listdir(install) if n.endswith(".old") or n.startswith(".legacy-unbound")]

        if args.gui:
            gui(app, install, env, leftovers, args.shot)
            raise Done()

        p = run(["update", "check"], GDL_UPDATE_CURRENT="dev")
        check(p.returncode == 0 and "never updates" in p.stdout and not requests(),
              "a dev build never asks the feed")
        p = run(["update", "check"], GDL_UPDATE_CURRENT="1.0.0")
        check(p.returncode == 0 and "update available: v1.1.0" in p.stdout, "check: v1.1.0 is newer than 1.0.0")
        p = run(["update", "check"], GDL_UPDATE_CURRENT="1.1.0")
        check(p.returncode == 0 and "up to date" in p.stdout, "check: nothing newer than 1.1.0")

        p = run(["update", "apply"], GDL_UPDATE_CURRENT="1.0.0", GDL_UPDATE_URL=base + "/bad/releases/latest")
        check(p.returncode == 1 and "doesn't match SHA256SUMS" in p.stderr, "apply: a bad hash is refused")
        check(sha(os.path.join(app, "Contents", "MacOS", "gdl-launcher")) == old_launcher and
              version_of(app) != "1.1.0" and signed(app), "apply: after a bad hash the app is unchanged")
        check(not leftovers(), "apply: after a bad hash no staging folder or .old app is left")

        n_before = len(requests())
        p = run(["update", "apply"], GDL_UPDATE_CURRENT="1.0.0", GDL_UPDATE_MODE="notify")
        check(p.returncode == 0 and "only points at the release page" in p.stdout and "/good/page/v1.1.0" in p.stdout,
              "notify mode: apply only names the release page")
        check(version_of(app) != "1.1.0" and not any("/dl/" in r for r in requests()[n_before:]),
              "notify mode: nothing downloaded, the app unchanged")

        p = run(["update", "apply"], GDL_UPDATE_CURRENT="1.0.0", GDL_UPDATE_MODE="apply")
        check(p.returncode == 0 and "updated to v1.1.0" in p.stdout, "apply: updated to v1.1.0")
        check(version_of(app) == "1.1.0", "apply: the app in place is the release's (1.1.0)")
        check(signed(app), "apply: the new app's signature is valid (codesign --verify --deep --strict)")
        check(os.path.isdir(app + ".old") and version_of(app + ".old") != "1.1.0",
              "apply: the running app was moved aside as .old")
        check(not os.path.exists(os.path.join(install, ".legacy-unbound-update")), "apply: the staging folder is gone")
        check({p: sha(p) for p in planted} == before, "apply: the disc folder, gdl.ini and saves are untouched")

        p = run(["version"])
        check(p.returncode == 0 and not leftovers(), "the new app's start removes the .old app")
        check(sorted(os.listdir(install)) == sorted([APP, "disc", "gdl.ini"]),
              "the install folder holds only its files: " + ", ".join(sorted(os.listdir(install))))

        auth = [json.loads(r) for r in requests() if json.loads(r).get("auth")]
        check(not auth, "no request carried the token")
    except Done:
        pass
    except Fail as e:
        print("FAIL    " + str(e), flush=True)
        return 1
    finally:
        mock.stdin.close()
        mock.wait(timeout=10)
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
