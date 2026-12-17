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
then a sync key (turn on, pair, push, pull, both sides changed with each
choice, a key typed by hand, turn off). Each time saves are replaced the
set they replace must be in <user>/backups first: the backup the run
names holds exactly the saves the device had, and with no way to write a
backup the device's saves stay as they were. Made-up characters only: no game
files. Prints PASS or the first step that failed. Needs no network
beyond 127.0.0.1.
"""
import argparse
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
    struct.pack_into("<i", b, 0x10 + cls * 0x18, exp)
    struct.pack_into("<i", b, 0x350 + cls * 0x254 + 0x30, gold)
    return bytes(b)


def lus(path, chars):
    """chars: {slot: (name, class, exp)}."""
    times = [0] * 8
    recs = b""
    for slot in sorted(chars):
        bd = body(*chars[slot])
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

    imp("a", {0: ("ARWEN", 1, 40000), 1: ("BRUNO", 2, 90000)})
    imp("b", {2: ("CASS", 4, 1000)})
    if hashof("a") == hashof("b"):
        raise Fail("two different sets hash the same")

    # A one-off code.
    code = field(cli("a", "upload"), "code")
    if not re.match(r"^[0-9A-HJKMNP-TV-Z]{4}-[0-9A-HJKMNP-TV-Z]{4}$", code):
        raise Fail("code %r" % code)
    cli("b", "download", code.lower())
    same("a", "b", "download")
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
    imp("a", {0: ("ARWEN", 1, 80000), 1: ("BRUNO", 2, 90000), 5: ("ELFIE", 6, 5)})
    if result(cli("a", "push")) != PUSHED:
        raise Fail("push")
    hb = hashof("b")
    out = cli("b", "sync")
    if result(out) != TOOK:
        raise Fail("pull")
    backed_up("b", out, hb, "pull")
    same("a", "b", "pull")
    if result(cli("b", "sync")) != SAME:
        raise Fail("a second sync")
    print("sync_e2e: push, pull: ok")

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
    imp("a", {1: ("BRUNO", 2, 12345)})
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

    # B turns sync off: the server's copy goes, A finds it gone.
    if result(cli("b", "sync-off")) != SAME:
        raise Fail("sync-off")
    out = cli("a", "sync")
    if result(out) != GONE or not re.search(r"^sync +off", cli("a", "status"), re.M):
        raise Fail("after sync-off: %s" % out)
    print("sync_e2e: turn off: ok")


if __name__ == "__main__":
    sys.exit(main())
