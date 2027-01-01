#!/usr/bin/env python3
"""Portable mode's switch, through gdl-launcher --cli portable (Linux, where
the per-user folder can be redirected):

    python3 tools/scripts/portable_e2e.py --launcher build/linux/gdl-launcher

"Keep files with the game" and "Use the user folder" copy the whole user
folder, saves too. Made-up saves only. Checked: everything arrives and the
old folder stays; a full disk, a save that can't be read and a launcher
killed half way switch nothing and lose nothing, and the next try copies
all of it; a folder with saves of its own keeps them, and the ones in use
before are left there as a .lus to import. Prints "portable_e2e: PASS"."""
import argparse
import hashlib
import os
import resource
import shutil
import signal
import subprocess
import sys
import tempfile
import time

BODY = 0x2A74
KEY = "8D2KXQ7MNP4RT0VW3YZ6"


class Fail(Exception):
    pass


def need(ok, what):
    if not ok:
        raise Fail(what)


def xsv(slot, exp):
    b = bytearray(BODY)
    b[0:5] = b"ARWE" + bytes([ord("A") + slot])
    b[8] = 1
    b[0x28:0x2B] = exp.to_bytes(3, "little")
    return hashlib.sha1(bytes(b)).digest() + bytes(b)


def make_saves(user, slots, exp=1000):
    for s in slots:
        d = os.path.join(user, "U", "0000000000%02X" % (0x30 + s))
        os.makedirs(d, exist_ok=True)
        with open(os.path.join(d, "Game.xsv"), "wb") as f:
            f.write(xsv(s, exp + s))
        with open(os.path.join(d, "SaveMeta.xbx"), "wb") as f:
            f.write("\ufeffName=ARWE%c\r\n".encode("utf-16-le").replace(b"%\0c\0", bytes([65 + s, 0])))


def saves(user, exp=1000):
    """The slots there, whole and with this experience."""
    got = []
    for s in range(8):
        try:
            with open(os.path.join(user, "U", "0000000000%02X" % (0x30 + s), "Game.xsv"), "rb") as f:
                if f.read() == xsv(s, exp + s):
                    got.append(s)
        except OSError:
            pass
    return got


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--launcher", required=True)
    a = ap.parse_args()
    exe = os.path.abspath(a.launcher)
    tmp = tempfile.mkdtemp(prefix="portable-e2e-")
    game = os.path.join(tmp, "game")
    home = os.path.join(tmp, "home")
    user = os.path.join(home, "gdl-port", "gdl")
    here = os.path.join(game, "user-data")
    marker = os.path.join(game, "portable.txt")
    env = dict(os.environ, GDL_HEADLESS="0", GDL_GAME_DIR=game, XDG_DATA_HOME=home, HOME=home)
    env.pop("GDL_USER_DIR", None)

    def full_disk():
        """No file past 9 KB: a save (11 KB) can't be written."""
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (9000, 9000))

    def cli(what, want=0, pre=None):
        p = subprocess.run([exe, "--cli", "portable", what], env=env, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, preexec_fn=pre, timeout=60)
        out = p.stdout.decode("utf-8", "replace")
        need(p.returncode == want, "portable %s answered %d, not %d:\n%s" % (what, p.returncode, want, out))
        return out

    def start():
        shutil.rmtree(tmp, ignore_errors=True)
        os.makedirs(user)
        os.makedirs(game)
        make_saves(user, range(8))
        with open(os.path.join(user, "gdl.ini"), "w") as f:
            f.write("[video]\nscale = 3\n\n[sync]\nkey = %s\n" % KEY)
        with open(os.path.join(user, "sync-state.txt"), "w") as f:
            f.write("revision 4\nsaves 00000001\n")

    def text(*path):
        with open(os.path.join(*path)) as f:
            return f.read()

    def all_there(where, exp=1000):
        need(saves(where, exp) == list(range(8)), "%s: saves %s of 8" % (where, saves(where, exp)))
        need(KEY in text(where, "gdl.ini"), "the sync key isn't in %s/gdl.ini" % where)

    try:
        # Everything arrives, the old folder stays.
        start()
        out = cli("on")
        need("copied there" in out, out)
        need(os.path.exists(marker), "no portable.txt")
        all_there(here)
        all_there(user)
        need("revision 4" in text(here, "sync-state.txt"), "sync-state.txt")
        print("portable_e2e: on: ok")

        # Back, with saves made since: the user folder's own (older) ones
        # stay in use and the newer ones are there as a file.
        make_saves(here, [2], 5000)
        out = cli("off")
        need("Import saves" in out and "8 saves of its own" in out, out)
        need(not os.path.exists(marker), "portable.txt is still there")
        all_there(user)
        lus = [n for n in os.listdir(user) if n.endswith(".lus")]
        need(len(lus) == 1 and lus[0] in out, "the file to import: %s" % lus)
        # Once each: switching to and fro makes no more of them.
        cli("on")
        cli("off")
        need(len([n for n in os.listdir(user) if n.endswith(".lus")]) == 1, "another file each time")
        need(saves(here, 5000) == [2], "user-data's own save changed")
        print("portable_e2e: off, both with saves: ok")

        # A full disk: nothing switched, nothing half there, and the next
        # try copies all of it.
        start()
        out = cli("on", want=1, pre=full_disk)
        need("nothing was switched" in out, out)
        need(not os.path.exists(marker), "portable.txt after a failed copy")
        need(not os.path.exists(os.path.join(here, "U")) and not os.path.exists(os.path.join(here, "gdl.ini")),
             "half a copy left: %s" % os.listdir(here))
        all_there(user)
        cli("on")
        all_there(here)
        print("portable_e2e: a full disk: ok")

        # What an older version left there after a full disk: a gdl.ini and
        # saves cut to nothing. Not settings, not saves.
        start()
        make_saves(here, range(8))
        for s in range(8):
            open(os.path.join(here, "U", "0000000000%02X" % (0x30 + s), "Game.xsv"), "w").close()
        open(os.path.join(here, "gdl.ini"), "w").close()
        cli("on")
        all_there(here)
        print("portable_e2e: after an older version's half copy: ok")

        # A save that can't be read stops it, by name.
        start()
        bad = os.path.join(user, "U", "000000000033", "Game.xsv")
        os.rename(bad, bad + ".kept")
        os.symlink("nowhere", bad)
        out = cli("on", want=1)
        need("000000000033/Game.xsv" in out and "couldn't be read" in out, out)
        need(not os.path.exists(marker) and not os.path.exists(os.path.join(here, "U")), "switched anyway")
        print("portable_e2e: a save that can't be read: ok")

        # Settings there, no saves (portable.txt put in by hand once): the
        # saves come, the settings stay, the state of other saves goes.
        start()
        os.makedirs(here)
        with open(os.path.join(here, "gdl.ini"), "w") as f:
            f.write("[video]\nscale = 5\n")
        with open(os.path.join(here, "sync-state.txt"), "w") as f:
            f.write("revision 9\nsaves 00000002\n")
        out = cli("on")
        need("Your 8 saves" in out, out)
        need(saves(here) == list(range(8)), "the saves didn't come")
        need("scale = 5" in text(here, "gdl.ini"), "its settings changed")
        need(not os.path.exists(os.path.join(here, "sync-state.txt")), "sync-state.txt of other saves stayed")
        print("portable_e2e: settings of its own, no saves: ok")

        # Killed at any moment: not switched, or switched with everything.
        start()
        with open(os.path.join(user, "hd-textures.gtp"), "wb") as f:
            f.write(os.urandom(1 << 20) * 24)
        done = 0
        for i in range(30):
            p = subprocess.Popen([exe, "--cli", "portable", "on"], env=env, stdout=subprocess.DEVNULL,
                                 stderr=subprocess.DEVNULL)
            time.sleep(0.004 * i)
            p.kill()
            p.wait()
            all_there(user)
            if os.path.exists(marker):
                all_there(here)
                need(os.path.getsize(os.path.join(here, "hd-textures.gtp")) == 24 << 20, "the pack is cut")
                done += 1
                os.remove(marker)
                shutil.rmtree(here)
        cli("on")
        all_there(here)
        need(".copying" not in os.listdir(here), ".copying left behind")
        print("portable_e2e: killed 30 times (%d got through): ok" % done)
        print("portable_e2e: PASS")
        return 0
    except Fail as e:
        print("portable_e2e: FAIL: %s" % e)
        return 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
