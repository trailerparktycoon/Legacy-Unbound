#!/usr/bin/env python3
"""The updater's trip to Android's "install unknown apps" screen (LU #10,
docs/updater.md, "Android"), on the attached device or emulator
(ANDROID_SERIAL) with the debug APK installed (android.py install). No
disc needed.

    python3 tools/scripts/android_update_perm.py [--out DIR]

The debug APK stands in for release 1.2.3 ([update] version in gdl.ini,
debug builds only) and tools/update_mock_server.py, through adb reverse,
offers it again as 1.2.4. The app may not install apps (appops
REQUEST_INSTALL_PACKAGES default). First Android's Back on the app's own
boxes (Boxes.java):

  - "Update available": Back is its Later, and goes on to the game, or to
    "Your game files" without any; there a second Back from the same press
    (many handhelds send one with the pad's B) doesn't answer that box too.
  - "One more step": Back is its Later.
  - "Your game files", as when the ones there can't be used: Back is its
    Quit, and leaves the app.

Then, tapping as a player does:

  1. "Update available": Update. The download is checked and "One more
     step" asks for the permission: Settings.
  2. Android's screen for it is in front. The screen's size changes there
     (a Galaxy Fold unfolded), and back without turning it on: the app
     asks again, the same question on the same screen (not the disc
     picker or the game, #10's bug, nor the offer from the start).
  3. Settings again, the "Allow from this source" switch on, back: Android's
     package installer is in front with the update. If Android closed the
     app when the switch changed, it offers the update again at its next
     start and the kept download goes straight to the installer.

The installer is left without installing. Puts back gdl.ini, the update
check's day and the permission as they were. Prints each step, then PASS or
every failure; exits 0 or 1.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import android  # noqa: E402

PACKAGE = android.PACKAGE
ROOT = android.ROOT
OP = "REQUEST_INSTALL_PACKAGES"


def sh(*args):
    return android.adb("shell", *args, check=False).stdout or ""


def run_as(cmd, data=None):
    return subprocess.run([android.adb_path(), "shell", "run-as", PACKAGE, "sh", "-c", "'%s'" % cmd],
                          input=data, capture_output=True)


def screen():
    """The views on screen: (text, resource id, checked, centre), from
    uiautomator; [] when it can't tell (an animation)."""
    sh("uiautomator", "dump", "/data/local/tmp/gdl-ui.xml")
    xml = subprocess.run([android.adb_path(), "exec-out", "cat", "/data/local/tmp/gdl-ui.xml"],
                         capture_output=True).stdout.decode("utf-8", "replace")
    out = []
    for node in re.findall(r"<node [^>]*>", xml):
        a = dict(re.findall(r'([\w-]+)="([^"]*)"', node))
        m = re.match(r"\[(\d+),(\d+)\]\[(\d+),(\d+)\]", a.get("bounds", ""))
        if m:
            x0, y0, x1, y1 = map(int, m.groups())
            out.append((a.get("text", ""), a.get("resource-id", ""), a.get("checked") == "true",
                        a.get("checkable") == "true", ((x0 + x1) // 2, (y0 + y1) // 2), a.get("package", "")))
    return out


def front():
    """The package of the focused window."""
    m = re.search(r"mCurrentFocus=Window\{\S+ \S+ ([\w.]+)/", sh("dumpsys", "window"))
    return m.group(1) if m else ""


def wait_text(texts, secs=60):
    """Until one of texts is on screen: (that text, the screen)."""
    t0 = time.time()
    while time.time() - t0 < secs:
        s = screen()
        for t in texts:
            if any(v[0].lower() == t.lower() for v in s):
                return t, s
        time.sleep(1)
    return None, screen()


def tap(s, text):
    for v in s:
        if v[0].lower() == text.lower():
            sh("input", "tap", str(v[4][0]), str(v[4][1]))
            return True
    return False


def alive():
    return bool(sh("pidof", PACKAGE).strip())


def main():
    global PACKAGE
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "android-update-perm"))
    ap.add_argument("--apk", default=android.APK, help="the APK installed, served again as the update")
    ap.add_argument("--package", default=PACKAGE,
                    help="its package: a debug build with its own (applicationIdSuffix) tests on a device "
                    "without touching the player's install")
    a = ap.parse_args()
    PACKAGE = a.package
    os.makedirs(a.out, exist_ok=True)
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what, flush=True)
        if not ok:
            fails.append(what)
        return ok

    sdk = int((sh("getprop", "ro.build.version.sdk").strip() or "0"))
    if sdk < 26:
        print("android_update_perm: API %d asks for no permission (Android 8 and later); nothing to test" % sdk)
        print("PASS")
        return 0
    if not os.path.isfile(a.apk):
        print("FAIL no debug APK (android.py build)")
        return 1

    assets = os.path.join(a.out, "assets")
    shutil.rmtree(assets, ignore_errors=True)
    os.makedirs(assets)
    shutil.copyfile(a.apk, os.path.join(assets, "legacy-unbound-android-arm64.apk"))
    log = open(os.path.join(a.out, "mock.log"), "w")
    mock = subprocess.Popen([sys.executable, os.path.join(ROOT, "tools", "update_mock_server.py"), "--assets",
                             assets, "--tag", "v1.2.4", "--log", os.path.join(a.out, "feed.log")],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log, text=True)
    port = int(mock.stdout.readline().split()[1])
    android.adb("reverse", "tcp:%d" % port, "tcp:%d" % port)
    android.adb("shell", "am", "force-stop", PACKAGE)
    old_ini = run_as("cat files/gdl.ini")
    old_ini = old_ini.stdout if old_ini.returncode == 0 else None
    old_op = (sh("appops", "get", PACKAGE, OP).split(":")[-1].split(";")[0].strip() or "default")
    ini = (old_ini or b"").decode("utf-8", "replace")
    ini = re.sub(r"(?ms)^\[update\].*?(?=^\[|\Z)", "", ini)
    ini += "\n[update]\nurl = http://127.0.0.1:%d/good/releases/latest\nversion = 1.2.3\n" % port
    run_as("mkdir -p files")
    sh("appops", "set", PACKAGE, OP, "default")
    sh("input", "keyevent", "KEYCODE_WAKEUP")
    sh("wm", "dismiss-keyguard")

    def launch():
        sh("am", "start", "-a", "android.intent.action.MAIN", "-c", "android.intent.category.LAUNCHER",
           "-n", PACKAGE + "/org.legacyunbound.game.DiscActivity")

    def to_settings(why):
        t, s = wait_text(["One more step"], 120)
        if not check(t is not None, "%s: the app asks to be allowed to install apps" % why):
            return False
        tap(s, "Settings")
        time.sleep(3)
        return check(front() not in ("", PACKAGE) and alive(),
                     "%s: Android's screen for it is in front (%s), the app still running" % (why, front()))

    def back(times=1):
        sh("input", "keyevent", *["KEYCODE_BACK"] * times)

    def offered_again():
        """Stopped, with the day's update check still to come. gdl.ini again
        each time: a game that has started writes its own, without version."""
        android.adb("shell", "am", "force-stop", PACKAGE)
        run_as("cat > files/gdl.ini", ini.encode())
        run_as("rm -f shared_prefs/update.xml cache/update/legacy-unbound-android-arm64.apk")

    def went_on(what, files):
        """Past an update box: the game with its files, else their box."""
        if files:
            t0 = time.time()
            while "GameActivity" not in sh("dumpsys", "window", "displays") and time.time() - t0 < 20:
                time.sleep(1)
            check("GameActivity" in sh("dumpsys", "window", "displays") and alive(), what + ": the game starts")
        else:
            t, s = wait_text(["Your game files"], 20)
            time.sleep(1)
            check(t is not None and front() == PACKAGE, what + ": the game files box")

    def back_on_boxes():
        files = sh("ls", "/sdcard/Android/data/%s/files" % PACKAGE).split()
        files = "disc" in files or any(f.lower().endswith((".iso", ".xiso")) for f in files)
        offered_again()
        launch()
        t, s = wait_text(["Update available"], 60)
        if check(t is not None, "Back: the update is offered"):
            time.sleep(1)
            back(1 if files else 2)
            went_on("Back on the offer goes on", files)
        offered_again()
        launch()
        t, s = wait_text(["Update available"], 60)
        if t is not None:
            tap(s, "Update")
        t, s = wait_text(["One more step"], 120)
        if check(t is not None, "Back: the app asks to be allowed to install apps"):
            time.sleep(1)
            back()
            went_on("Back on it goes on without the update", files)
        android.adb("shell", "am", "force-stop", PACKAGE)
        # The start screen's word for files that aren't the game's.
        sh("am", "start", "-n", PACKAGE + "/org.legacyunbound.game.DiscActivity", "--esa", "envv", "GDL_PICK_DISC=bad")
        t, s = wait_text(["Your game files"], 20)
        if check(t is not None, "the game files box"):
            time.sleep(1)
            back()
            time.sleep(2)
            check(front() != PACKAGE, "Back on it leaves the app (%s in front)" % front())

    try:
        back_on_boxes()
        offered_again()
        launch()
        t, s = wait_text(["Update available"], 60)
        if check(t is not None, "the update is offered"):
            tap(s, "Update")
        if to_settings("first"):
            sh("wm", "size", "1768x2208")  # unfolded
            time.sleep(2)
            sh("input", "keyevent", "KEYCODE_BACK")
            t, s = wait_text(["One more step", "Update available", "Game files"], 30)
            check(t == "One more step" and alive(), "back without allowing it: the app asks again (%s)" % t)
            sh("wm", "size", "reset")
            time.sleep(2)
            if to_settings("again"):
                s = screen()
                switch = [v for v in s if v[3]]
                check(bool(switch), "the screen has the switch")
                if switch and not switch[0][2]:
                    sh("input", "tap", str(switch[0][4][0]), str(switch[0][4][1]))
                    time.sleep(2)
                if "allow" not in sh("appops", "get", PACKAGE, OP):
                    sh("appops", "set", PACKAGE, OP, "allow")  # the switch's place differs by version
                    print("note the switch wasn't found; allowed with appops")
                sh("input", "keyevent", "KEYCODE_BACK")
                time.sleep(4)
                if not alive() or front() == PACKAGE:
                    t, s = wait_text(["Update available"], 10)
                    if t is None and not alive():
                        print("note Android closed the app when the setting changed; starting it again")
                        launch()
                        t, s = wait_text(["Update available"], 60)
                    if t is not None:
                        tap(s, "Update")
                t0 = time.time()
                while "packageinstaller" not in front() and time.time() - t0 < 60:
                    time.sleep(1)
                check("packageinstaller" in front(),
                      "allowed and back: Android's package installer is in front (%s)" % front())
        subprocess.run([android.adb_path(), "exec-out", "screencap", "-p"],
                       stdout=open(os.path.join(a.out, "end.png"), "wb"))
    finally:
        sh("wm", "size", "reset")
        sh("input", "keyevent", "KEYCODE_BACK")
        time.sleep(1)
        android.adb("shell", "am", "force-stop", PACKAGE)
        sh("appops", "set", PACKAGE, OP, old_op)
        if old_ini is None:
            run_as("rm -f files/gdl.ini")
        else:
            run_as("cat > files/gdl.ini", old_ini)
        run_as("rm -f shared_prefs/update.xml")
        android.adb("reverse", "--remove", "tcp:%d" % port, check=False)
        mock.stdin.close()
        mock.wait(timeout=10)
        log.close()
    if fails:
        for f in fails:
            print("FAIL " + f)
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
