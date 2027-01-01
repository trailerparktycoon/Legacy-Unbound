#!/usr/bin/env python3
"""The Linux folder build's update end to end (docs/updater.md) against
tools/update_mock_server.py, through test_update's linux-apply mode, which
runs gdl_update_linux_apply as the launcher and the start screen do.

    python3 tools/scripts/update_e2e_linux.py --test-update BUILD/src/update/test_update
                                              --tarball legacy-unbound-linux-x86_64.tar.gz [--work DIR]

An older install (the tarball unpacked, its gdl, gdl-launcher and one
library replaced by stand-ins) with the player's things planted beside
it: disc/Default.xbe, gdl.iso, gdl.ini, a save, a file of their own and
images in folders called update/ and lib/Discs/ (none of them game data: a
few bytes each). Then:
  - a start (gdl_update_linux_cleanup): nothing changes;
  - a bad hash in SHA256SUMS: refused, the install as it was, nothing of
    the update's left;
  - a tarball whose lib/ holds a link out of the folder: refused the same;
  - the release's tarball: gdl, gdl-launcher and lib/ are the release's,
    everything planted is untouched, nothing left behind;
  - the same version again: nothing to do;
  - what a broken-off update of 0.9.8 left in the player's own update/: the
    next start removes that and nothing else;
  - no request carried the token.
Prints "update_e2e_linux: PASS" or FAIL.
"""

import argparse
import hashlib
import io
import json
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
import canon_embed  # noqa: E402
ASSET = "legacy-unbound-linux-x86_64.tar.gz"
TOP = "legacy-unbound-linux-x86_64"
OWN = ".legacy-unbound-update"  # the update's own folder in the install


class Fail(Exception):
    pass


def check(cond, what):
    print("%s  %s" % ("ok  " if cond else "FAIL", what), flush=True)
    if not cond:
        raise Fail(what)


def sha(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def tree(dirpath):
    """relative path -> sha256 (files), "->target" (links), "dir" (folders)."""
    out = {}
    for d, dirs, files in os.walk(dirpath):
        for n in dirs + files:
            p = os.path.join(d, n)
            rel = os.path.relpath(p, dirpath)
            if os.path.islink(p):
                out[rel] = "->" + os.readlink(p)
            elif os.path.isdir(p):
                out[rel] = "dir"
            else:
                out[rel] = sha(p)
    return out


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


class Mock:
    def __init__(self, assets, log, bad=""):
        self.p = subprocess.Popen([sys.executable, os.path.join(ROOT, "tools", "update_mock_server.py"),
                                   "--assets", assets, "--tag", "v0.9.0", "--log", log, "--bad", bad or "none"],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        line = self.p.stdout.readline().split()
        if len(line) != 2 or line[0] != "listening":
            raise Fail("the mock server didn't start")
        self.base = "http://127.0.0.1:%s" % line[1]

    def close(self):
        try:
            self.p.stdin.close()
            self.p.wait(timeout=10)
        except Exception:
            self.p.kill()


def stand_in_tarball(path):
    """A release tarball's shape with a few bytes in each file (ctest)."""
    def add(t, name, data=b"", mode=0o644, link=None):
        info = tarfile.TarInfo(TOP + "/" + name)
        info.mode = mode
        if link:
            info.type = tarfile.SYMTYPE
            info.linkname = link
            t.addfile(info)
        else:
            info.size = len(data)
            t.addfile(info, io.BytesIO(data))

    with tarfile.open(path, "w:gz") as t:
        d = tarfile.TarInfo(TOP)
        d.type = tarfile.DIRTYPE
        d.mode = 0o755
        t.addfile(d)
        # gdl.canon inside gdl, as package_linux.py builds it in.
        add(t, "gdl", canon_embed.join(b"#!/bin/sh\necho gdl 0.9.0\nexit 0\n",
                                       b"canon 2\nanchor 1000\nbuild 0900\n"), 0o755)
        add(t, "gdl-launcher", b"#!/bin/sh\necho launcher 0.9.0\n", 0o755)
        add(t, "README-linux.txt", b"readme 0.9.0\n")
        add(t, "LICENSE.txt", b"licence\n")
        add(t, "lib/libavutil.so.59.39.100", b"\x7fELF stand-in 0.9.0", 0o755)
        add(t, "lib/libavutil.so.59", link="libavutil.so.59.39.100")
        add(t, "lib/libavutil.so", link="libavutil.so.59.39.100")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--test-update", required=True)
    ap.add_argument("--tarball", help="a package_linux.py tarball (default: a small stand-in)")
    ap.add_argument("--work")
    args = ap.parse_args()
    work = os.path.abspath(args.work or tempfile.mkdtemp(prefix="gdl-update-linux-"))
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    if not args.tarball:
        args.tarball = os.path.join(work, "stand-in.tar.gz")
        stand_in_tarball(args.tarball)
    log = os.path.join(work, "mock.log")
    mocks = []
    try:
        # The release: the real tarball, and one whose lib/ links out.
        rel = os.path.join(work, "release")
        evil = os.path.join(work, "release-evil")
        os.makedirs(rel)
        os.makedirs(evil)
        shutil.copyfile(args.tarball, os.path.join(rel, ASSET))
        with tarfile.open(args.tarball) as src, tarfile.open(os.path.join(evil, ASSET), "w:gz") as dst:
            for m in src.getmembers():
                dst.addfile(m, src.extractfile(m) if m.isfile() else None)
            link = tarfile.TarInfo(TOP + "/lib/libz.so.1")
            link.type = tarfile.SYMTYPE
            link.linkname = "/etc/passwd"
            dst.addfile(link)

        # The install: the release unpacked, then made older, and the
        # player's things beside it.
        inst = os.path.join(work, "install")
        with tarfile.open(args.tarball) as t:
            t.extractall(work, filter="tar") if sys.version_info >= (3, 12) else t.extractall(work)
        os.rename(os.path.join(work, TOP), inst)
        lib = sorted(n for n in os.listdir(os.path.join(inst, "lib"))
                     if not os.path.islink(os.path.join(inst, "lib", n)))[0]
        # gdl.canon beside gdl: an older install's own, which the update
        # leaves (the game skips a table for another build).
        for n in ("gdl", "gdl-launcher", "gdl.canon", os.path.join("lib", lib)):
            write(os.path.join(inst, n), b"#!/bin/sh\necho old " + n.encode() + b"\n")
            os.chmod(os.path.join(inst, n), 0o755)
        planted = {"disc/Default.xbe": b"stand-in, not game data", "gdl.iso": b"stand-in image",
                   "gdl.ini": b"[video]\nfullscreen = 1\n", "user/U/save.dat": b"a save",
                   "my-notes.txt": b"the player's own file",
                   "update/My Disc (USA).iso": b"an image in a folder called update",
                   "update/backup/notes.txt": b"more of the player's own",
                   "lib/Discs/My Disc.iso": b"an image in lib/"}
        for n, data in planted.items():
            write(os.path.join(inst, n), data)
        before = tree(inst)
        mine = {n: before[n] for n in planted}

        def apply(feed, current="0.8.0", mock=None):
            env = dict(os.environ, GDL_UPDATE_CURRENT=current, GDL_UPDATE_TOKEN="test-token-never-sent")
            p = subprocess.run([args.test_update, "linux-apply", inst, (mock or good).base + feed], env=env,
                               capture_output=True, text=True, timeout=120)
            print("$ linux-apply %s\n%s" % (feed, p.stdout.strip()), flush=True)
            return p

        def start():
            subprocess.run([args.test_update, "linux-start", inst], check=True, timeout=120)

        def left_behind():
            return [n for n in os.listdir(inst) if n == OWN or n.endswith(".old")]

        start()
        check(tree(inst) == before, "a start leaves the player's update/ and everything else alone")

        good = Mock(rel, log, bad=ASSET)
        mocks.append(good)
        p = apply("/bad/releases/latest")
        check(p.returncode != 0 and "fail" in p.stdout, "a bad hash in SHA256SUMS is refused")
        check(tree(inst) == before and not left_behind(), "  the install as it was, nothing left behind")

        bad = Mock(evil, log)
        mocks.append(bad)
        p = apply("/good/releases/latest", mock=bad)
        check(p.returncode != 0 and "libz.so.1" in p.stdout, "a lib/ link out of the folder is refused")
        check(tree(inst) == before and not left_behind(), "  the install as it was, nothing left behind")

        p = apply("/good/releases/latest")
        check(p.returncode == 0 and "updated to v0.9.0" in p.stdout, "the release's tarball is applied")
        fresh = os.path.join(work, "fresh")
        with tarfile.open(args.tarball) as t:
            t.extractall(fresh, filter="tar") if sys.version_info >= (3, 12) else t.extractall(fresh)
        want = tree(os.path.join(fresh, TOP))
        after = tree(inst)
        check(all(after.get(n) == h for n, h in want.items()),
              "  gdl, gdl-launcher, lib/ and the licence texts are the release's")
        check(os.access(os.path.join(inst, "gdl"), os.X_OK), "  gdl is executable")
        check(canon_embed.table_of(os.path.join(inst, "gdl")) is not None and
              canon_embed.table_of(os.path.join(inst, "gdl")) == canon_embed.table_of(os.path.join(fresh, TOP, "gdl")),
              "  gdl carries the release's gdl.canon (the live copy's table)")
        check("gdl.canon" not in want and after.get("gdl.canon") == before.get("gdl.canon"),
              "  no loose gdl.canon in the release; the old install's is left as it was")
        check({n: after.get(n) for n in planted} == mine, "  disc/, gdl.iso, gdl.ini, the save and the player's "
              "own files are untouched, in update/ and lib/ too")
        check(set(after) == set(want) | set(before), "  nothing else added or removed")
        check(not left_behind(), "  no %s or .old left" % OWN)

        p = apply("/good/releases/latest", current="0.9.0")
        check(p.returncode == 0 and "nothing to do" in p.stdout, "the same version again: nothing to do")

        # 0.9.8 and older kept their files in update/ and beside the old ones.
        for n in ("update/" + ASSET, "update/stage/%s/gdl" % TOP, "update/stage/%s/lib/libavutil.so.59" % TOP,
                  "gdl.old", "lib.old/libavutil.so.58"):
            write(os.path.join(inst, n), b"0.9.8's")
        start()
        check(tree(inst) == after, "0.9.8's leftovers go, and nothing else in update/")
        for n in ("update/My Disc (USA).iso", "update/backup/notes.txt"):
            os.remove(os.path.join(inst, n))
        os.rmdir(os.path.join(inst, "update", "backup"))
        os.makedirs(os.path.join(inst, "update", "stage", TOP))
        start()
        check(not os.path.exists(os.path.join(inst, "update")), "  with none of the player's in it, update/ goes too")

        with open(log, encoding="utf-8") as f:
            reqs = [json.loads(ln) for ln in f if ln.strip()]
        check(reqs and not any(r["auth"] for r in reqs), "no request carried the token (%d requests)" % len(reqs))
    except Fail:
        print("update_e2e_linux: FAIL")
        return 1
    finally:
        for m in mocks:
            m.close()
    print("update_e2e_linux: PASS")
    shutil.rmtree(work, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
