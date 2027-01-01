#!/usr/bin/env python3
"""The Game files page of a gdl that has no usable game files, end to end
(src/game/net_screen.c, docs/updater.md): the real gdl, headless, in a folder
of its own with nothing in it, against tools/update_mock_server.py.

    python3 tools/scripts/disc_page_check.py --gdl BUILD/gdl [--work DIR]

  - a newer release is offered there, by itself, after one look at the feed
    and with nothing downloaded: the menu, which offers it too, comes only
    once there are game files;
  - [update] check = 0: no look at the feed and no offer;
  - GDL_DISC_IMAGE names a file that isn't there: the page says it can't be
    opened, not that it is the wrong game, and that the variable is used
    again at every start; not when the launcher set it.

What the page says is read back from GDL_UI_TEXTLOG as it is drawn, so no
step depends on how fast the machine is. Linux, whose builds update
themselves. No disc needed. Prints "disc_page_check: PASS" or FAIL; exits
77 (skipped) where gdl has no GL to draw with.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ASSET = "legacy-unbound-linux-x86_64.tar.gz"
PAGE = "Choose your disc image"
OFFER = "Update to v0.9.10?"
GONE = "my.iso: It can't be opened. Was it moved, or is its drive or card out?"
SET_BY = "GDL_DISC_IMAGE is set (env.txt or a launch option): what you pick here lasts until the game closes."


def drawn(path):
    """The strings drawn so far."""
    if not os.path.exists(path):
        return set()
    with open(path, encoding="utf-8", errors="replace") as f:
        return {ln[5:].rstrip("\r\n") for ln in f if ln.startswith("text ")}


def run(work, name, feed, env, wait_for, more=0.0):
    """gdl until everything in wait_for has been drawn, then `more` seconds:
    (the strings drawn, its log). At most 60 seconds."""
    d = os.path.join(work, name)
    os.makedirs(os.path.join(d, "home"))
    os.makedirs(os.path.join(d, "game"))
    try:
        os.link(os.path.join(work, "gdl"), os.path.join(d, "game", "gdl"))
    except OSError:
        shutil.copy2(os.path.join(work, "gdl"), os.path.join(d, "game", "gdl"))
    script, text, log = os.path.join(d, "script.txt"), os.path.join(d, "text.txt"), os.path.join(d, "log.txt")
    with open(script, "w") as f:
        f.write("600000 end\n")  # no button pressed
    e = {k: v for k, v in os.environ.items() if not k.startswith("GDL_")}
    e.update(HOME=os.path.join(d, "home"), GDL_USER_DIR=os.path.join(d, "user"), GDL_HEADLESS="1",
             SDL_AUDIODRIVER="dummy", GDL_START_SCREEN_SCRIPT=script, GDL_UI_TEXTLOG=text, GDL_REPORT_PROMPT="0",
             GDL_UPDATE_CURRENT="0.9.9", GDL_UPDATE_MODE="apply", GDL_UPDATE_URL=feed, GDL_UPDATE_TOKEN="",
             no_proxy="127.0.0.1,localhost", NO_PROXY="127.0.0.1,localhost")
    e.update(env)
    if not e.get("DISPLAY") and not e.get("WAYLAND_DISPLAY"):
        e.setdefault("SDL_VIDEODRIVER", "offscreen")
    with open(log, "wb") as f:
        p = subprocess.Popen([os.path.join(d, "game", "gdl")], env=e, cwd=os.path.join(d, "game"), stdout=f,
                             stderr=subprocess.STDOUT)
    end = time.time() + 60
    while time.time() < end and p.poll() is None and not wait_for <= drawn(text):
        time.sleep(0.1)
    time.sleep(more)
    if p.poll() is None:
        p.kill()
    p.wait()
    with open(log, encoding="utf-8", errors="replace") as f:
        return drawn(text), f.read()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--gdl", required=True)
    ap.add_argument("--work")
    a = ap.parse_args()
    work = os.path.abspath(a.work or tempfile.mkdtemp(prefix="gdl-disc-page-"))
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "assets"))
    shutil.copy2(a.gdl, os.path.join(work, "gdl"))
    with open(os.path.join(work, "assets", ASSET), "wb") as f:
        f.write(b"never downloaded here")
    seen = os.path.join(work, "mock.log")
    mock = subprocess.Popen([sys.executable, os.path.join(REPO, "tools", "update_mock_server.py"), "--assets",
                             os.path.join(work, "assets"), "--tag", "v0.9.10", "--log", seen],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    fails = []

    def check(ok, what):
        print("%s  %s" % ("ok  " if ok else "FAIL", what), flush=True)
        if not ok:
            fails.append(what)

    def requests():
        if not os.path.exists(seen):
            return []
        with open(seen, encoding="utf-8") as f:
            return [json.loads(ln)["path"] for ln in f]

    try:
        feed = "http://127.0.0.1:%s/good/releases/latest" % mock.stdout.readline().split()[1]
        gone = os.path.join(work, "card", "my.iso")

        text, log = run(work, "off", feed, {"GDL_UPDATE_CHECK": "0"}, {PAGE}, 2.0)
        if "gdl: start screen\n" not in log:
            print("disc_page_check: skipped, gdl has no GL to draw its start screen with")
            return 77
        check(PAGE in text, "no game files: the Game files page")
        check(OFFER not in text and not requests(), "check = 0: no offer and no look at the feed")

        text, log = run(work, "offer", feed, {"GDL_DISC_IMAGE": gone}, {PAGE, GONE, SET_BY, OFFER})
        check(OFFER in text, "a newer release is offered on the page")
        check(requests() == ["/good/releases/latest"], "one look at the feed, nothing downloaded: %s" % requests())
        check(GONE in text, "a missing image is called missing")
        check(SET_BY in text, "GDL_DISC_IMAGE from outside is said to win again")

        text, log = run(work, "launcher", feed, {"GDL_DISC_IMAGE": gone, "GDL_FROM_LAUNCHER": "1",
                                                 "GDL_UPDATE_CHECK": "0"}, {PAGE, GONE})
        check(GONE in text and SET_BY not in text, "not when the launcher set it")
    finally:
        try:
            mock.stdin.close()
            mock.wait(timeout=10)
        except Exception:
            mock.kill()
    print("disc_page_check: %s" % ("FAIL" if fails else "PASS"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
