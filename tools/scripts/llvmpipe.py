#!/usr/bin/env python3
"""The PC's tour pictures against a second renderer's, on the PC itself.

    python tools/scripts/llvmpipe.py fetch           # Mesa for Windows into tools/mesa
    python tools/scripts/llvmpipe.py tour --exe E --disc D --work W --against NATIVE
    python tools/scripts/llvmpipe.py --self-test

The screen tour's pictures (screentour.py) are compared across platforms
only at release time (rc_check.py's device checks), so a difference the
PC's GPU driver makes was first seen there (0.9.8: the PC on NVIDIA 4 to
22 cells off the Switch, the Deck and llvmpipe, which agree). Here the
same gdl.exe draws the short tour again on Mesa's llvmpipe, a software
renderer, and each picture must be within screentour.py's limits of the
GPU's (a cell differs when a channel is more than TOL apart; at most LIMIT
cells may). ci.py's pc64 step runs it after the screen tour (docs/screen-tour.md,
"A second renderer on the PC").

How llvmpipe is used: Windows looks for opengl32.dll beside the exe before
System32, so gdl.exe and its DLLs are copied to a folder of their own with
Mesa's opengl32.dll and the libraries it needs; GALLIUM_DRIVER=llvmpipe
picks the renderer. Nothing in the game changes.

Mesa comes from mesa-dist-win's release (MIT), a pinned version checked
against its pinned SHA-256, into MESA_DIR outside the clone (never
committed). The check fetches it when it isn't there, and fails, not skips,
when the download or its hash fails; only a host that isn't Windows skips.
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

MESA_VERSION = "26.3.2"
MESA_URL = ("https://github.com/pal1000/mesa-dist-win/releases/download/%s/mesa3d-%s-release-msvc.7z"
            % (MESA_VERSION, MESA_VERSION))
# Set from the first fetch, after the owner's OK to download it: fetch
# refuses an archive whose hash isn't this one, and with None it only
# prints the hash it got and installs nothing.
MESA_SHA256 = "c84f03ab5732298821e9d72c9d459f5301a1f1a98ce9a195f0e5fabfc8056d08"
# Outside the clone, so a CI runner's clone that cleans or updates itself
# keeps it: GDL_MESA_DIR, else ~/.cache/gdl-mesa/<version> (the user's
# profile, not AppData, which a packaged app sees a private copy of).
MESA_DIR = os.environ.get("GDL_MESA_DIR") or os.path.join(os.path.expanduser("~"), ".cache", "gdl-mesa",
                                                          MESA_VERSION)
# The 64-bit DLLs opengl32.dll needs beside it (those the release has).
# The check runs on Windows only (the self-test sets it to run either path
# on any host).
WINDOWS = os.name == "nt"
MESA_DLLS = ("opengl32.dll", "libgallium_wgl.dll", "libglapi.dll", "dxil.dll")


def mesa_x64():
    """The release's x64 folder with opengl32.dll, or None."""
    d = os.path.join(MESA_DIR, "x64")
    return d if os.path.exists(os.path.join(d, "opengl32.dll")) else None


def seven_zip():
    for p in (shutil.which("7z"), r"C:\Program Files\7-Zip\7z.exe"):
        if p and os.path.exists(p):
            return p
    return None


def fetch():
    """Mesa's pinned release into MESA_DIR. 0, or 1 with why."""
    if mesa_x64():
        print("llvmpipe: Mesa %s already in %s" % (MESA_VERSION, MESA_DIR))
        return 0
    sz = seven_zip()
    if not sz:
        print("llvmpipe: no 7-Zip to unpack Mesa's .7z (install 7-Zip)")
        return 1
    os.makedirs(MESA_DIR, exist_ok=True)
    arc = os.path.join(MESA_DIR, os.path.basename(MESA_URL))
    if not os.path.exists(arc):
        print("llvmpipe: downloading %s" % MESA_URL)
        urllib.request.urlretrieve(MESA_URL, arc + ".part")
        os.replace(arc + ".part", arc)
    with open(arc, "rb") as f:
        got = hashlib.sha256(f.read()).hexdigest()
    if MESA_SHA256 is None:
        print("llvmpipe: %s has SHA-256 %s; no hash is pinned yet: check it against the release page, set "
              "MESA_SHA256 in tools/scripts/llvmpipe.py and fetch again" % (os.path.basename(arc), got))
        return 1
    if got != MESA_SHA256:
        os.remove(arc)
        print("llvmpipe: %s has SHA-256 %s, not the pinned %s: removed" % (os.path.basename(arc), got, MESA_SHA256))
        return 1
    p = subprocess.run([sz, "x", "-y", "-o" + MESA_DIR, arc, "x64/*"], stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, universal_newlines=True)
    if p.returncode or not mesa_x64():
        print("llvmpipe: unpacking failed: %s" % (p.stdout or "")[-300:])
        return 1
    print("llvmpipe: Mesa %s in %s" % (MESA_VERSION, mesa_x64()))
    return 0


def stage(exe, dest, mesa):
    """gdl.exe with its folder's DLLs and Mesa's in dest: the staged exe."""
    shutil.rmtree(dest, ignore_errors=True)
    os.makedirs(dest)
    src = os.path.dirname(os.path.abspath(exe))
    for n in os.listdir(src):
        if n.lower().endswith(".dll") or n == os.path.basename(exe):
            shutil.copy2(os.path.join(src, n), dest)
    for n in MESA_DLLS:
        if os.path.exists(os.path.join(mesa, n)):
            shutil.copy2(os.path.join(mesa, n), dest)
    return os.path.join(dest, os.path.basename(exe))


def env():
    """The run's environment: Mesa's llvmpipe, its GL version as the game asks."""
    return dict(os.environ, GALLIUM_DRIVER="llvmpipe", MESA_GL_VERSION_OVERRIDE="4.3COMPAT")


def compare(native, other, label="llvmpipe"):
    """Each tour picture in native's runs against other's: the lines that
    say so, and the fails, each naming the run, the screen and its frame."""
    import screentour
    lines, fails = [], []
    for run, check, _mode, _words, _pat, frame in screentour.CHECKS:
        if frame is None:
            continue
        a = os.path.join(native, run, "window-%d.ppm" % frame)
        b = os.path.join(other, run, "window-%d.ppm" % frame)
        mine, theirs = screentour.pics.load_ppm(a), screentour.pics.load_ppm(b)
        if not mine or not theirs:
            fails.append("%s: %s (frame %d): no picture %s" % (run, check, frame, a if not mine else b))
            continue
        mask = [max(abs(x[0] - y[0]), abs(x[1] - y[1]), abs(x[2] - y[2])) > screentour.TOL
                for x, y in zip(screentour.cells(mine), screentour.cells(theirs))]
        n = sum(mask)
        lines.append("%s: %s (frame %d): %d of %dx%d cells differ from %s's (limit %d)"
                     % (run, check, frame, n, screentour.GRID[0], screentour.GRID[1], label, screentour.LIMIT))
        if n > screentour.LIMIT:
            path = os.path.join(native, run, "diff-%s-%d.ppm" % (label, frame))
            screentour.save_diff(path, mine, mask)
            fails.append("%s: %s (frame %d): %d cells differ from %s's (limit %d): %s"
                         % (run, check, frame, n, label, screentour.LIMIT, path))
    return lines, fails


def tour(exe, disc, work, against):
    """The short tour on llvmpipe in work, its pictures against against's
    (the GPU's run of the same exe). None, or why it fails."""
    if not WINDOWS:
        print("llvmpipe: skipped: Windows only (the PC's GPU against Mesa on the same PC)")
        return None
    mesa = mesa_x64()
    if not mesa:
        # Fetched on demand, at the pinned version and hash: a silent skip
        # would let a GPU difference through.
        try:
            rc = fetch()
        except OSError as e:
            rc = 1
            print("llvmpipe: fetching Mesa failed: %s" % e)
        mesa = mesa_x64()
        if rc or not mesa:
            return "no Mesa for the llvmpipe check: fetching %s into %s failed (see the log above)" % (
                MESA_VERSION, MESA_DIR)
    staged = stage(exe, os.path.join(work, "exe"), mesa)
    p = subprocess.run([sys.executable, os.path.join(HERE, "screentour.py"), "--exe", staged, "--disc", disc,
                        "--work", os.path.join(work, "tour")], env=env(), stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, universal_newlines=True, encoding="utf-8", errors="replace")
    print(p.stdout)
    if p.returncode:
        fails = [l[5:] for l in (p.stdout or "").splitlines() if l.startswith("FAIL ")]
        return "the tour on llvmpipe failed: " + ("; ".join(fails) or "see the log above")
    try:
        with open(os.path.join(work, "tour", "level", "gdl.log"), encoding="utf-8", errors="replace") as f:
            gl = [l.strip() for l in f if l.startswith("gdl: GL ")]
    except OSError:
        gl = []
    if not gl or "llvmpipe" not in gl[0]:
        return "the tour's game didn't draw on llvmpipe (%s): Mesa's opengl32.dll wasn't the one loaded" % (
            gl[0] if gl else "no GL line in its gdl.log")
    print("llvmpipe: %s" % gl[0])
    lines, fails = compare(against, os.path.join(work, "tour"))
    for l in lines:
        print(l)
    if fails:
        return ("the PC's tour pictures differ from llvmpipe's (the GPU driver draws them differently; "
                "llvmpipe matches the Switch and the Deck): " + "; ".join(fails))
    return None


def self_test():
    """compare() on made-up pictures: the same passes, a few cells off
    within the limit pass, a block of cells off fails naming its screen
    and frame, and a missing picture fails."""
    import tempfile
    import screentour
    fails = []
    w, h = screentour.WINDOW
    d = tempfile.mkdtemp(prefix="gdl-llvmpipe-")

    def write(root, run, frame, px):
        os.makedirs(os.path.join(root, run), exist_ok=True)
        with open(os.path.join(root, run, "window-%d.ppm" % frame), "wb") as f:
            f.write(b"P6\n%d %d\n255\n" % (w, h) + bytes(px))

    base = bytearray(b"\x40\x50\x48" * (w * h))
    shots = [(c[0], c[5]) for c in screentour.CHECKS if c[5] is not None]
    a, b = os.path.join(d, "a"), os.path.join(d, "b")
    for run, frame in shots:
        write(a, run, frame, base)
        write(b, run, frame, base)
    _, f = compare(a, b)
    if f:
        fails.append("the same pictures differ: %s" % f)
    # A dark block of 64x64 pixels where the shop is: about 8x8 cells off.
    dark = bytearray(base)
    for y in range(200, 264):
        for x in range(300, 364):
            i = (y * w + x) * 3
            dark[i:i + 3] = b"\x10\x10\x10"
    write(b, "level", 1740, dark)
    _, f = compare(a, b)
    if len(f) != 1 or "shop (frame 1740)" not in f[0] or "cells differ" not in f[0]:
        fails.append("a darker shop not caught by name and frame: %s" % f)
    # One small spot: within the limit.
    spot = bytearray(base)
    for y in range(10, 14):
        for x in range(10, 14):
            i = (y * w + x) * 3
            spot[i:i + 3] = b"\xff\xff\xff"
    write(b, "level", 1740, spot)
    _, f = compare(a, b)
    if f:
        fails.append("a 4x4 spot counted over the limit: %s" % f)
    os.remove(os.path.join(b, "death", "window-1500.ppm"))
    _, f = compare(a, b)
    if not any("frame 1500" in x and "no picture" in x for x in f):
        fails.append("a missing picture not caught: %s" % f)
    # No Mesa and a download whose hash isn't the pinned one: tour() fails,
    # never skips, and leaves no archive; on a host that isn't Windows it
    # skips.
    # Both on any host: WINDOWS is set for each case. (Without 7-Zip, as on
    # a Mac, the fetch fails before the download: still a failure.)
    global MESA_DIR, WINDOWS
    import urllib.request as ur
    was_dir, was_get, was_win = MESA_DIR, ur.urlretrieve, WINDOWS
    try:
        MESA_DIR = os.path.join(d, "mesa")
        ur.urlretrieve = lambda url, path: open(path, "wb").write(b"not mesa")
        WINDOWS = True
        why = tour(os.path.join(d, "gdl.exe"), d, os.path.join(d, "w"), a)
        if not why or "fetching" not in why:
            fails.append("a bad Mesa download didn't fail the check: %s" % why)
        if os.path.exists(os.path.join(MESA_DIR, os.path.basename(MESA_URL))):
            fails.append("a bad Mesa download was kept")
        WINDOWS = False
        why = tour(os.path.join(d, "gdl.exe"), d, os.path.join(d, "w"), a)
        if why:
            fails.append("not Windows: not skipped: %s" % why)
    finally:
        MESA_DIR, ur.urlretrieve, WINDOWS = was_dir, was_get, was_win
    shutil.rmtree(d, ignore_errors=True)
    for x in fails:
        print("FAIL " + x)
    print("llvmpipe self-test: " + ("FAIL" if fails else "PASS"))
    return 1 if fails else 0


def main():
    if "--self-test" in sys.argv[1:]:
        return self_test()
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd")
    sub.add_parser("fetch")
    t = sub.add_parser("tour")
    t.add_argument("--exe", required=True)
    t.add_argument("--disc", required=True)
    t.add_argument("--work", required=True)
    t.add_argument("--against", required=True, help="the GPU's screentour.py --work of the same exe")
    a = ap.parse_args()
    if a.cmd == "fetch":
        return fetch()
    if a.cmd == "tour":
        why = tour(a.exe, a.disc, a.work, a.against)
        print("FAIL " + why if why else "PASS")
        return 1 if why else 0
    ap.print_help()
    return 2


if __name__ == "__main__":
    sys.exit(main())
