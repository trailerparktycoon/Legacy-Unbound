#!/usr/bin/env python3
"""Cross-save against a local report service (docs/cross-save.md, "Testing").

    python tools/scripts/sync_e2e.py [--launcher build/dev/gdl-launcher.exe] [--server server/report]
    python tools/scripts/sync_e2e.py --mock [--launcher ...]

Builds server/report with Go, runs it on a free loopback port with its
state in a temporary folder (proof of work 4 bits, the upload limits
raised), or with --mock runs tools/scripts/mock_report_server.py instead
(no Go: the Mac; the same steps against both keep the mock honest), and
plays three devices with their own user folders through
`gdl-launcher --cli saves`: a one-off code (upload, download, delete),
then a sync key (turn on, pair, push, pull, devices updated from 0.9.8,
both sides changed with each choice, a key typed by hand, turn off). The
characters have as many crystals as a world asks for (250) and Medium
vibration, and arrive byte for byte. Each time saves are replaced the set
they replace must be in <user>/backups first: the backup the run names
holds exactly the saves the device had, and with no way to write a backup
the device's saves stay as they were. Made-up characters only: no game
files. Prints PASS or the first step that failed. Needs no network
beyond 127.0.0.1.
"""
import argparse
import hashlib
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SIZE = 0x2A74


def fnv(b):
    h = 2166136261
    for c in b:
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return h


def body(name, cls, exp, gold=100):
    b = bytearray(SIZE)
    b[0:len(name)] = name.encode()
    struct.pack_into("<h", b, 8, cls)
    b[0xB] = 0xFF  # its first save
    struct.pack_into("<i", b, 0x10 + cls * 0x18, exp)
    struct.pack_into("<9h", b, 0x350 + cls * 0x254 + 0x1E, *[250] * 9)
    struct.pack_into("<i", b, 0x350 + cls * 0x254 + 0x30, gold)
    b[0x2971] = 2
    return bytes(b)


def cut(b):
    """A record as 0.9.6 to 0.9.8 sent and took it: eight of each class's
    nine crystal counts at most 99, vibration at most Low, no first save."""
    b = bytearray(b)
    b[0xB] = min(b[0xB], 1)
    for cls in range(16):
        at = 0x350 + cls * 0x254 + 0x1E
        struct.pack_into("<8h", b, at, *[min(n, 99) for n in struct.unpack_from("<8h", b, at)])
    b[0x2971] = min(b[0x2971], 1)
    return bytes(b)


def record(c):
    """A character as (name, class, exp), or its record as it is."""
    return c if isinstance(c, bytes) else body(*c)


def lus(path, chars):
    """chars: {slot: character}."""
    times = [0] * 8
    recs = b""
    for slot in sorted(chars):
        bd = record(chars[slot])
        times[slot] = 1797000000 + slot
        recs += b"GDLC" + struct.pack("<HBBII", 1, 0, slot, SIZE, fnv(bd)) + bd
    rest = bytes(32) + struct.pack("<8Q", *times) + recs
    head = b"LUSV" + struct.pack("<HBBII", 1, len(chars), 0, fnv(rest), 0)
    with open(path, "wb") as f:
        f.write(head + rest)


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


class Fail(Exception):
    pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--launcher", default=os.path.join(ROOT, "build", "dev", "gdl-launcher.exe" if os.name == "nt" else "gdl-launcher"))
    ap.add_argument("--server", default=os.path.join(ROOT, "server", "report"))
    ap.add_argument("--keep", action="store_true", help="keep the temporary folder")
    ap.add_argument("--go", default="go", help="the Go command")
    ap.add_argument("--mock", action="store_true", help="tools/scripts/mock_report_server.py, not the Go service")
    a = ap.parse_args()

    tmp = tempfile.mkdtemp(prefix="sync-e2e-")
    what = "mock" if a.mock else "go"
    if a.mock:
        srv = subprocess.Popen([sys.executable, os.path.join(ROOT, "tools", "scripts", "mock_report_server.py"),
                                "--bits", "4"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        line = srv.stdout.readline().split()
        if len(line) != 2 or line[0] != "listening":
            srv.kill()
            print("sync_e2e: FAIL: mock_report_server.py didn't start")
            return 1
        port = int(line[1])
    else:
        exe = os.path.join(tmp, "gdl-report" + (".exe" if os.name == "nt" else ""))
        subprocess.run([a.go, "build", "-o", exe, "."], cwd=a.server, check=True)
        port = free_port()
        with open(os.path.join(tmp, "config.json"), "w") as f:
            f.write('{"enabled": true, "github": false, "sync_enabled": true}\n')
        srv = subprocess.Popen([exe, "-listen", "127.0.0.1:%d" % port, "-state", os.path.join(tmp, "state"),
                                "-config", os.path.join(tmp, "config.json"), "-bits", "4",
                                "-challenges-per-hour", "1000", "-sync-uploads-per-hour", "100",
                                "-sync-uploads-per-day", "100"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    url = "http://127.0.0.1:%d" % port
    t0 = time.time()
    try:
        for _ in range(100):
            try:
                socket.create_connection(("127.0.0.1", port), 0.2).close()
                break
            except OSError:
                if srv.poll() is not None:
                    raise Fail("the service exited at start (code %d): is server/report the cross-save one?"
                               % srv.returncode)
                time.sleep(0.1)
        run(a.launcher, tmp, url)
        print("sync_e2e: PASS (%s, %.1f s)" % (what, time.time() - t0))
        return 0
    except Fail as e:
        print("sync_e2e: FAIL (%s): %s" % (what, e))
        return 1
    finally:
        if a.mock:
            srv.stdin.close()
        else:
            srv.terminate()
        srv.wait()
        if not a.keep:
            shutil.rmtree(tmp, ignore_errors=True)
        else:
            print("sync_e2e: kept", tmp)


def run(launcher, tmp, url):
    dev = {}
    for d in "abcz":
        dev[d] = os.path.join(tmp, d)
        os.makedirs(dev[d])

    def cli(d, *args, want=0):
        env = dict(os.environ, GDL_USER_DIR=dev[d], GDL_SYNC_URL=url)
        # ci.py runs everything headless, and a headless run has no gdl.ini
        # (so no user folder and no sync key): each device needs its own.
        for k in ("GDL_HEADLESS", "GDL_CONFIG", "GDL_SYNC_KEY", "GDL_REPORT_URL"):
            env.pop(k, None)
        r = subprocess.run([launcher, "--cli", "saves"] + list(args), env=env, capture_output=True, text=True,
                           timeout=60)
        out = r.stdout + r.stderr
        if r.returncode != want:
            raise Fail("%s: saves %s: exit %d, wanted %d:\n%s" % (d, " ".join(args), r.returncode, want, out))
        return out

    def field(out, name):
        m = re.search(r"^%s\s+(.*)$" % name, out, re.M)
        if not m:
            raise Fail("no %s in:\n%s" % (name, out))
        return m.group(1).strip()

    def result(out):
        return int(field(out, "sync").split()[0])

    def hashof(d):
        return re.search(r"hash ([0-9a-f]+)", cli(d, "status")).group(1)

    def imp(d, chars):
        p = os.path.join(tmp, "in.lus")
        lus(p, chars)
        cli(d, "import", p)

    def same(x, y, what):
        if hashof(x) != hashof(y):
            raise Fail("%s: %s and %s hold different saves" % (what, x, y))

    def xsv(d, slot):
        return os.path.join(dev[d], "U", "0000000000%02X" % (0x30 + slot), "Game.xsv")

    def holds(d, chars, what):
        """d's save files hold these characters, byte for byte."""
        for slot, c in chars.items():
            with open(xsv(d, slot), "rb") as f:
                if f.read()[20:] != record(c):
                    raise Fail("%s: %s's slot %d isn't the save that was sent" % (what, d, slot))

    def backed_up(d, out, want, what):
        """The backup the run names is in d's backups and holds the saves
        hashed want: read into an empty device z."""
        path = field(out, "backup")
        if os.path.dirname(os.path.abspath(path)) != os.path.join(os.path.abspath(dev[d]), "backups") \
                or not os.path.isfile(path):
            raise Fail("%s: the backup %s isn't in %s's backups" % (what, path, d))
        shutil.rmtree(dev["z"])
        os.makedirs(dev["z"])
        cli("z", "import", path)
        if hashof("z") != want:
            raise Fail("%s: the backup doesn't hold the saves that were replaced" % what)

    SAME, PUSHED, TOOK, ASK, LATER, GONE = 0, 1, 2, 3, 4, 5

    first = {0: ("ARWEN", 1, 40000), 1: ("BRUNO", 2, 90000)}
    imp("a", first)
    holds("a", first, "import")
    imp("b", {2: ("CASS", 4, 1000)})
    if hashof("a") == hashof("b"):
        raise Fail("two different sets hash the same")

    # A one-off code.
    code = field(cli("a", "upload"), "code")
    if not re.match(r"^[0-9A-HJKMNP-TV-Z]{4}-[0-9A-HJKMNP-TV-Z]{4}$", code):
        raise Fail("code %r" % code)
    cli("b", "download", code.lower())
    same("a", "b", "download")
    holds("b", first, "download")
    cli("a", "delete", code)
    cli("b", "download", code, want=3)
    print("sync_e2e: one-off code: upload, download, delete ok")

    # A sync key: A turns it on, B joins with the pairing code.
    out = cli("a", "sync-on")
    if result(out) != PUSHED:
        raise Fail("sync-on: %s" % out)
    key, pairing = field(out, "key"), field(out, "pairing")
    out = cli("b", "join", pairing)
    if result(out) != SAME:
        raise Fail("join with the same saves: %s" % out)
    cli("c", "join", pairing, want=1)  # a pairing code works once
    print("sync_e2e: turn on, pair: ok")

    # Only A changed: A pushes at exit, B takes at start.
    second = {0: ("ARWEN", 1, 80000), 1: ("BRUNO", 2, 90000), 5: ("ELFIE", 6, 5)}
    imp("a", second)
    if result(cli("a", "push")) != PUSHED:
        raise Fail("push")
    hb = hashof("b")
    out = cli("b", "sync")
    if result(out) != TOOK:
        raise Fail("pull")
    backed_up("b", out, hb, "pull")
    same("a", "b", "pull")
    holds("b", second, "pull")
    if result(cli("b", "sync")) != SAME:
        raise Fail("a second sync")
    print("sync_e2e: push, pull: ok")

    # Both devices updated from 0.9.8, which cut the saves A sent: the server
    # and B hold a cut copy, A's own files are still whole. That is no change
    # on either: A sends the whole ones up once, and B, which synced once
    # more before its update and cut them again, takes them.
    def left_by_098(chars):
        few = {s: cut(record(c)) for s, c in chars.items()}
        imp("a", few)
        if result(cli("a", "push")) != PUSHED or result(cli("b", "sync")) != TOOK:
            raise Fail("from 0.9.8: the cut copy")
        for slot, c in chars.items():
            with open(xsv("a", slot), "wb") as f:
                f.write(hashlib.sha1(record(c)).digest() + record(c))

    whole = {0: ("ARWEN", 1, 85000), 5: ("ELFIE", 6, 5000)}
    left_by_098(whole)
    if result(cli("a", "sync")) != PUSHED:
        raise Fail("from 0.9.8: A didn't send its whole saves up")
    states = [os.path.join(dev[d], "sync-state.txt") for d in "ab"]
    with open(states[0]) as f:
        rev = re.search(r"^revision .*$", f.read(), re.M).group(0)
    with open(states[1]) as f:
        old = f.read()
    with open(states[1], "w") as f:
        f.write(re.sub(r"^revision .*$", rev, old, flags=re.M))
    hb = hashof("b")
    out = cli("b", "sync")
    if result(out) != TOOK:
        raise Fail("from 0.9.8: B kept its cut copy: %s" % out)
    backed_up("b", out, hb, "from 0.9.8")
    holds("b", whole, "from 0.9.8")
    if result(cli("a", "sync")) != SAME or result(cli("b", "sync")) != SAME:
        raise Fail("from 0.9.8: not settled")
    # B played on before A's update: A takes B's saves, and isn't asked.
    left_by_098({0: ("ARWEN", 1, 86000), 5: ("ELFIE", 6, 5000)})
    imp("b", {0: ("ARWEN", 1, 87000), 5: ("ELFIE", 6, 5000)})
    if result(cli("b", "push")) != PUSHED:
        raise Fail("from 0.9.8: B's push")
    ha = hashof("a")
    out = cli("a", "sync")
    if result(out) != TOOK:
        raise Fail("from 0.9.8: A didn't take B's saves: %s" % out)
    backed_up("a", out, ha, "from 0.9.8")
    same("a", "b", "from 0.9.8")
    print("sync_e2e: devices updated from 0.9.8: ok")

    # Both changed: B's exit push waits, B's start asks; B takes the server's.
    imp("a", {0: ("ARWEN", 1, 99999)})
    imp("b", {3: ("DUNK", 3, 7)})
    cli("a", "push")
    if result(cli("b", "push")) != LATER:
        raise Fail("a push over a newer revision didn't wait")
    cli("b", "sync", want=3)
    # With no way to write a backup (a file where the folder goes), taking
    # the server's changes nothing here.
    hb, bk = hashof("b"), os.path.join(dev["b"], "backups")
    os.rename(bk, bk + ".moved")
    open(bk, "w").close()
    out = cli("b", "sync", "--keep", "server", want=1)
    if hashof("b") != hb:
        raise Fail("saves replaced with no backup written: %s" % out)
    os.remove(bk)
    os.rename(bk + ".moved", bk)
    out = cli("b", "sync", "--keep", "server")
    if result(out) != TOOK:
        raise Fail("keep the server's: %s" % out)
    backed_up("b", out, hb, "keep the server's")
    same("a", "b", "keep the server's")
    # ... and this time keeps its own, which A then takes.
    imp("a", {0: ("ARWEN", 1, 100001), 1: ("BRUNO", 2, 12345)})
    imp("b", {4: ("FINN", 5, 6789)})
    cli("a", "push")
    ha = hashof("a")
    # With no way to keep A's set in backups, B's push never happens.
    os.rename(bk, bk + ".moved")
    open(bk, "w").close()
    out = cli("b", "sync", "--keep", "here", want=1)
    os.remove(bk)
    os.rename(bk + ".moved", bk)
    if result(cli("a", "sync")) != SAME:
        raise Fail("B's saves pushed with no backup of A's written: %s" % out)
    out = cli("b", "sync", "--keep", "here")
    if result(out) != PUSHED:
        raise Fail("keep this device's: %s" % out)
    backed_up("b", out, ha, "keep this device's")
    out = cli("a", "sync")
    if result(out) != TOOK:
        raise Fail("A taking B's choice")
    backed_up("a", out, ha, "A taking B's choice")
    same("a", "b", "keep this device's")
    print("sync_e2e: both changed, each choice: ok")

    # A third device with no saves, the key typed by hand.
    if result(cli("c", "join", key.lower().replace("-", " "))) != TOOK:
        raise Fail("join with the key")
    same("a", "c", "join with the key")
    print("sync_e2e: key by hand: ok")

    # Its folder lost and a new game begun: that never replaces the ones on
    # the server without a question.
    imp("c", {6: ("NEWBIE", 1, 5)})
    if result(cli("c", "push")) != LATER:
        raise Fail("new characters pushed over all the others")
    if "none of the characters" not in cli("c", "sync", want=3):
        raise Fail("the question doesn't say why")
    if result(cli("a", "sync")) != SAME:
        raise Fail("the server's saves changed without a choice")
    if result(cli("c", "sync", "--keep", "server")) != TOOK:
        raise Fail("the lost ones back")
    same("a", "c", "the lost ones back")
    print("sync_e2e: a new game after a lost folder: ok")

    # B turns sync off: the server's copy goes, A finds it gone.
    if result(cli("b", "sync-off")) != SAME:
        raise Fail("sync-off")
    out = cli("a", "sync")
    if result(out) != GONE or not re.search(r"^sync +off", cli("a", "status"), re.M):
        raise Fail("after sync-off: %s" % out)
    print("sync_e2e: turn off: ok")


if __name__ == "__main__":
    sys.exit(main())
