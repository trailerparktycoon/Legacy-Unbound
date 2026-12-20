#!/usr/bin/env python3
"""The app started cold many times on an emulator, each start checked for
a crash (fdsan's abort, any fatal signal in the game's process):

    python3 tools/scripts/android_launch_loop.py [-n 100] [--wait 2.5] [--boot] [--out DIR]

Each round stops the app (am force-stop), clears logcat, starts it
(am start -W), waits --wait seconds and reads logcat. One start in about
40 once aborted in main.c's log setup, where freopen left fd 1 closed for
a moment and a thread of Android's took it ("fdsan: failed to exchange
ownership of file descriptor: fd 1 is owned by unique_fd"). A crash's
logcat is kept in --out as crash-<round>.txt.

With --boot, the emulator is android_ci.py's own (the gdl35 AVD, its
port, its lock, shut down at the end); without it, the device adb
already has (ANDROID_SERIAL picks one). The APK must be installed
(android.py install). Prints PASS, or FAIL with the count; exits 0 or 1.
"""
import argparse
import os
import subprocess
import sys
import time

SCR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCR)
import android  # noqa: E402

PACKAGE = android.PACKAGE


def crashed(log):
    """The crash lines in one start's logcat, or none."""
    return [l for l in log.splitlines()
            if "fdsan:" in l or ("Fatal signal" in l and "SDL" in l) or "Abort message" in l]


def loop(n, wait, out):
    crashes = 0
    t0 = time.time()
    for i in range(1, n + 1):
        android.adb("shell", "am", "force-stop", PACKAGE, check=False)
        android.adb("logcat", "-c", check=False)
        android.adb("shell", "am", "start", "-W", "-n", android.ACTIVITY, check=False)
        time.sleep(wait)
        log = subprocess.run([android.adb_path(), "logcat", "-d"], capture_output=True, text=True,
                             errors="replace").stdout
        bad = crashed(log)
        if bad:
            crashes += 1
            path = os.path.join(out, "crash-%d.txt" % i)
            with open(path, "w") as f:
                f.write(log)
            print("android: start %d crashed: %s (%s)" % (i, bad[0].strip(), path), flush=True)
        elif i % 10 == 0:
            print("android: %d starts, %d crashed (%.0f s)" % (i, crashes, time.time() - t0), flush=True)
    android.adb("shell", "am", "force-stop", PACKAGE, check=False)
    return crashes


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-n", type=int, default=100, help="how many starts")
    ap.add_argument("--wait", type=float, default=2.5, help="seconds after each start before logcat is read")
    ap.add_argument("--boot", action="store_true", help="boot android_ci.py's emulator (and shut it after)")
    ap.add_argument("--avd", default="gdl35")
    ap.add_argument("--port", type=int, default=5584)
    ap.add_argument("--gpu", default="host")
    ap.add_argument("--out", default=os.path.join(android.ROOT, "build", "android-launch-loop"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    p = None
    if a.boot:
        import android_ci
        os.environ["ANDROID_SERIAL"] = "emulator-%d" % a.port
        sdk = android.find_sdk()
        why = android_ci.make_avd(sdk, a.avd)
        if why:
            print("FAIL " + why)
            return 1
        with open(os.path.join(a.out, "emulator.log"), "w") as log:
            p = android_ci.boot(sdk, a.avd, a.port, a.gpu, log)
        if isinstance(p, str):
            print("FAIL " + p)
            return 1
        if isinstance(p, tuple):
            android_ci.shut(p[0])
            print("FAIL " + p[1])
            return 1
    try:
        if p is not None:
            r = subprocess.run([sys.executable, os.path.join(SCR, "android.py"), "install"], capture_output=True,
                               text=True)
            if r.returncode:
                print("FAIL install: " + (r.stderr or r.stdout).strip()[-300:])
                return 1
        crashes = loop(a.n, a.wait, a.out)
    finally:
        if p is not None:
            android_ci.shut(p)
    if crashes:
        print("FAIL %d of %d cold starts crashed (logcat in %s)" % (crashes, a.n, a.out))
        return 1
    print("android: %d cold starts, none crashed" % a.n)
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
