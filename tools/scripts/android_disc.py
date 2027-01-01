#!/usr/bin/env python3
"""A game that reads the player's disc, left and come back to on Android
(docs/android.md, "CI"), on the attached device or emulator (ANDROID_SERIAL)
with the debug APK installed and the disc pushed (android.py).

    python3 tools/scripts/android_disc.py [--out DIR] [--disc DIR] [--only image|folder]

For each way of having a disc:

  image    a picked disc image, read through a descriptor. The image is made
           here from the extracted disc and named in the app's settings as a
           pick is saved, so Android's picker isn't needed.
  folder   the disc folder.

the game starts as from the app's icon and is left (Home) in its menus,
before its level (GDL_START_WAVE) is loaded. The icon's intent brings it
back, up to three times, and then it has to load the level and play on:

  - the image is still open under the number the game was given (the first
    screen once closed it: "The game files weren't found"), and the round
    trips don't leave more and more of them open;
  - GDL_READ_LOG's list of the game's reads goes on, and so do the frames.

Then, with the image, Android ends the app in the background (am kill) and
its page comes back by itself, as from Recents: it has to play from the image
again, not ask for other files.

Puts the app's saved choice back at the end. Prints each step, then PASS or
every failure; exits 0 or 1.
"""
import argparse
import os
import re
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import android  # noqa: E402

SECTOR = 2048
PAD = os.path.join(os.path.dirname(os.path.abspath(__file__)), "lockstep_pad.txt")
IMAGE = "gdl-picked.img"  # not .iso: the app would find it by itself
PREFS = "shared_prefs/disc.xml"
LEVEL = 1100              # lockstep_pad.txt is in A1 by here (it loads from about 800)
ENV = ("GDL_STATEHASH=lifecycle.txt;GDL_START_SCREEN=0;GDL_MOVIES=0;GDL_REPORT_PROMPT=0;GDL_READ_LOG=reads.txt;"
       "GDL_START_WAVE=0x100;GDL_PAD_SCRIPT=%s/%s" % (android.EXT, os.path.basename(PAD)))


# ---- a disc image from a folder ----

def make_image(folder, out, base=0):
    """An Xbox disc image (XDVDFS, as extract_xiso.py and xiso.c read it) of
    folder's files, its partition at base."""
    todo, sector = [], [33]

    def table(d):
        """d's table (bytes, its sector), after everything in it."""
        names = sorted(os.listdir(d), key=str.upper)
        size, offs = 0, []
        for n in names:  # an entry doesn't cross a sector
            length = (14 + len(n.encode("latin-1")) + 3) & ~3
            if size % SECTOR + length > SECTOR:
                size = (size + SECTOR - 1) & ~(SECTOR - 1)
            offs.append(size)
            size += length
        size = (size + SECTOR - 1) & ~(SECTOR - 1)
        at = sector[0]
        sector[0] += size // SECTOR
        t = bytearray(b"\xff" * size)
        for i, n in enumerate(names):
            p, raw = os.path.join(d, n), n.encode("latin-1")
            if os.path.isdir(p):
                where, length, attr = table(p) + (0x10,)
            else:
                where, length, attr = sector[0], os.path.getsize(p), 0x20
                todo.append((where, p))
                sector[0] += (length + SECTOR - 1) // SECTOR
            # Every name to the right of the one before: a sorted list.
            right = offs[i + 1] // 4 if i + 1 < len(names) else 0
            t[offs[i]:offs[i] + 14 + len(raw)] = struct.pack("<HHIIBB", 0, right, where, length, attr, len(raw)) + raw
        todo.append((at, bytes(t)))
        return at, size

    top, size = table(folder)
    vd = bytearray(SECTOR)
    vd[:20] = vd[0x7EC:0x7EC + 20] = b"MICROSOFT*XBOX*MEDIA"
    vd[20:28] = struct.pack("<II", top, size)
    with open(out, "wb") as f:
        for at, what in [(32, bytes(vd))] + sorted(todo, key=lambda w: w[0]):
            f.seek(base + at * SECTOR)
            if isinstance(what, bytes):
                f.write(what)
            else:
                with open(what, "rb") as g:
                    for b in iter(lambda: g.read(1 << 20), b""):
                        f.write(b)
        f.truncate(max(base + sector[0] * SECTOR, f.tell()))


# ---- on the device ----

def main():
    import android_lifecycle as life
    import android_update_perm as ui
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", default=os.path.join(android.PROJECT, os.pardir, "build", "android-disc"))
    ap.add_argument("--disc", help="the extracted disc (else as android.py finds it)")
    ap.add_argument("--only", choices=("image", "folder"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    pk, ext, fails = android.PACKAGE, android.EXT, []
    disc = a.disc or android.find_disc()

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what, flush=True)
        if not ok:
            fails.append(what)
        return ok

    def main_screen(*extra):
        ui.sh("am", "start", "-a", "android.intent.action.MAIN", "-c", "android.intent.category.LAUNCHER", "-n",
              pk + "/.DiscActivity", *extra)

    def image_fds():
        """The game's descriptors that are the picked image."""
        pid = (ui.sh("pidof", pk).split() or ["0"])[0]
        ls = ui.run_as("ls -l /proc/%s/fd" % pid).stdout.decode("utf-8", "replace")
        return set(re.findall(r"(\d+) -> \S*" + re.escape(IMAGE), ls))

    def reads():
        return sum(l.startswith("R ") for l in life.run_file("reads.txt").splitlines())

    def choose(uri):
        if uri:
            ui.run_as("mkdir -p shared_prefs")
            ui.run_as("cat > " + PREFS, ("<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n    <string "
                                         "name=\"image_uri\">%s</string>\n</map>\n" % uri).encode())
        else:
            ui.run_as("rm -f " + PREFS)

    def asked():
        """The start screen turned the files down and asked for others."""
        return "asking for" in life.run_file("gdl.log")

    def round_trips(how):
        android.adb("shell", "am", "force-stop", pk)
        ui.run_as("rm -f files/gdl.log files/lifecycle.txt files/reads.txt")
        choose("file://%s/%s" % (ext, IMAGE) if how == "image" else None)
        main_screen("--es", "env", "'%s'" % ENV)
        f = life.wait_frames(0, 90, 60)
        if not check(f >= 90 and not asked(), "%s: the game is running (frame %d)" % (how, f)):
            return
        had = image_fds()
        if not check(bool(had) == (how == "image"), "%s: the game reads %s (descriptors %s)" % (
                how, "the picked image" if how == "image" else "the folder", " ".join(sorted(had)) or "none")):
            return
        for c in range(1, 4):
            if c > 1 and life.frame() > 450:  # a slow device: leave the level's load for after
                break
            ui.sh("input", "keyevent", "KEYCODE_HOME")
            time.sleep(3)
            main_screen()
            time.sleep(2)
            now = image_fds()
            check(had <= now and len(now) <= len(had) + 1, "%s: back by the icon %d: the game still has its files "
                  "(descriptors %s)" % (how, c, " ".join(sorted(now)) or "none"))
        f, n = life.frame(), reads()
        check(f < 700, "%s: the level isn't loaded yet (frame %d)" % (how, f))
        g = life.wait_frames(0, LEVEL, 150)
        check(g >= LEVEL and android.running(), "%s: the level loads and plays (frame %d)" % (how, g))
        check(reads() > n + 20, "%s: the game goes on reading its disc (%d reads, then %d)" % (how, n, reads()))

    def recents():
        ui.sh("input", "keyevent", "KEYCODE_HOME")
        t0 = time.time()
        while android.running() and time.time() - t0 < 30:
            time.sleep(3)
            ui.sh("am", "kill", pk)  # only an app in the background
        if not check(not android.running(), "image: Android ended the app in the background"):
            return
        ui.run_as("rm -f files/gdl.log files/lifecycle.txt")
        # The game's own page, made again by Android as from Recents: the
        # first screen has no part in it.
        ui.sh("am", "start", "-n", android.ACTIVITY, "--es", "env", "'%s'" % ENV)
        f = life.wait_frames(0, 90, 60)
        check(f >= 90 and not asked(), "image: its page plays again (frame %d)" % f)
        check(bool(image_fds()), "image: from the picked image")

    if not disc:
        print("FAIL no extracted disc (--disc, GDL_DISC_DIR or assets/disc)")
        return 1
    old = ui.run_as("cat " + PREFS)
    old = old.stdout if old.returncode == 0 else None
    ui.sh("input", "keyevent", "KEYCODE_WAKEUP")
    ui.sh("wm", "dismiss-keyguard")
    img = os.path.join(a.out, IMAGE)
    try:
        android.adb("push", PAD, ext + "/")
        if a.only != "folder":
            make_image(disc, img)
            android.adb("push", img, ext + "/")
            os.remove(img)
        ui.sh("chmod", "a+r", ext + "/" + IMAGE, ext + "/" + os.path.basename(PAD))
        if a.only != "folder":
            round_trips("image")
            recents()
            android.adb("shell", "am", "force-stop", pk)
        if a.only != "image":
            round_trips("folder")
        with open(os.path.join(a.out, "gdl.log"), "w", encoding="utf-8") as f:
            f.write(life.run_file("gdl.log"))
    finally:
        android.adb("shell", "am", "force-stop", pk, check=False)
        ui.sh("rm", "-f", ext + "/" + IMAGE)
        ui.run_as("rm -f files/reads.txt files/lifecycle.txt")
        if old is None:
            choose(None)
        else:
            ui.run_as("cat > " + PREFS, old)
        if os.path.exists(img):
            os.remove(img)
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
