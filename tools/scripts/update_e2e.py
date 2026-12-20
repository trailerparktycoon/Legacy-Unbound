#!/usr/bin/env python3
"""The launcher's update end to end against tools/update_mock_server.py, with
no window and no network beyond localhost (docs/updater.md).

    python tools/scripts/update_e2e.py --launcher build/.../gdl-launcher.exe --work DIR

In DIR (emptied first) it makes an install of an "older" build (the launcher
under test, GDL_UPDATE_CURRENT=1.0.0 standing in for its version), a user
folder with a planted gdl.ini, save, first-run data and texture pack, a
gdl.ini, save and first-run data planted in the install folder too, and a v1.1.0 release whose files differ,
in its Windows zip (tools/release.py's write_zip). Then:

  - a dev build never asks the feed;
  - `update check` sees v1.1.0, and nothing newer at 1.1.0;
  - against the bad feed (a wrong hash in SHA256SUMS) `update apply` fails
    and changes nothing;
  - in notify mode `update apply` only names the release page;
  - a release whose zip holds a file off the launcher's list, or one that
    climbs out of the folder, is refused and changes nothing;
  - `update apply` swaps in exactly the zip's PC files, leaves the
    running launcher as gdl-launcher.exe.old and the planted files alone;
  - the new launcher's next start removes the .old;
  - gdl.canon comes inside gdl.exe (tools/scripts/canon_embed.py), so the
    swap carries the new table; a gdl.canon the old install had beside it
    stays as it was (the game skips one for another build);
  - with --old-launcher (a released launcher, e.g. 0.9.7's from
    C:/repos/gdl-symbols), the same release applied by that launcher's
    own file list installs the new gdl.exe and its table;
  - a token set in the environment never reaches the mock (it is not
    https://api.github.com), on any hop.

Prints PASS or the first failure, and exits 0 or 1.
"""

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import struct
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import release  # noqa: E402
import canon_embed  # noqa: E402
NOWINDOW = {"creationflags": 0x08000000} if os.name == "nt" else {}


def sha(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


class Fail(Exception):
    pass


def check(cond, what):
    if not cond:
        raise Fail(what)
    print("ok      " + what, flush=True)


def nro_with_canon(body, canon):
    """A stand-in gdl.nro: an NRO header, then an asset section whose romfs
    holds gdl.canon alone, as release.py's check_nro wants."""
    name = b"gdl.canon"
    meta = struct.pack("<IIQQII", 0, 0xFFFFFFFF, 0, len(canon), 0xFFFFFFFF, len(name)) + name + b"\0" * 3
    romfs = struct.pack("<10Q", 0x50, 0x50, 0, 0x50, 0, 0x50, 0, 0x50, len(meta), 0x50 + len(meta)) + meta + canon
    head = bytearray(0x80)
    head[0x10:0x14] = b"NRO0"
    image = bytearray(bytes(head) + body)
    struct.pack_into("<I", image, 0x18, len(image))
    aset = b"ASET" + struct.pack("<I", 0) + struct.pack("<6Q", 0x38, 0, 0x38, 0, 0x38, len(romfs))
    return bytes(image) + aset + romfs


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--launcher", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--switch-apply", help="test_update, which runs gdl.nro's update steps (src/update/tests)")
    ap.add_argument("--old-launcher", help="a released gdl-launcher.exe (e.g. 0.9.7's) to apply the release with too")
    args = ap.parse_args()
    work = os.path.abspath(args.work)
    shutil.rmtree(work, ignore_errors=True)
    install, user, rel = (os.path.join(work, d) for d in ("install", "user", "release"))
    log = os.path.join(work, "mock.log")

    with open(args.launcher, "rb") as f:
        launcher = f.read()
    # The older install.
    write(os.path.join(install, "gdl-launcher.exe"), launcher)
    write(os.path.join(install, "gdl.exe"), b"game 1.0.0\n")
    write(os.path.join(install, "LICENSE.txt"), b"licence 1.0.0\n")
    write(os.path.join(install, "gdl.canon"), b"canon 2\nanchor 1000\nbuild 0100\n")
    planted = {os.path.join(user, "gdl.ini"): b"[video]\nfullscreen = 1\n",
               os.path.join(user, "xbox", "u", "slot0.sav"): b"\x01save\x02",
               os.path.join(install, "gdl.ini"): b"[video]\nvsync = 1\n",
               os.path.join(install, "saves", "slot1.sav"): b"\x03save\x04",
               os.path.join(install, "gdl-launcher.exe.keep"): b"not an update file\n",
               # Data built from the player's disc on first run, wherever it
               # lands (the user folder, or beside a portable install), and
               # an HD texture pack.
               os.path.join(user, "data", "tables.bin"): b"\x05generated from the disc\x06",
               os.path.join(user, "hd-textures.gtp"): b"GTP pack",
               os.path.join(install, "data", "tables.bin"): b"\x07generated beside the install\x08"}
    for p, data in planted.items():
        write(p, data)
    # The release: a launcher that still runs (bytes after a PE image are
    # ignored), a new game and licence in the Windows zip, as release.py
    # makes it, and the Switch's file, which the PC must not install.
    pcsrc = os.path.join(work, "pc-1.1.0")
    write(os.path.join(pcsrc, "gdl-launcher.exe"), launcher + b"\n#gdl-port update test 1.1.0\n")
    new_table = b"canon 2\nanchor 1000\nbuild 0110\n"
    write(os.path.join(pcsrc, "gdl.exe"), canon_embed.join(b"game 1.1.0\n", new_table))
    write(os.path.join(pcsrc, "LICENSE.txt"), b"licence 1.1.0\n")
    os.makedirs(rel)
    release.write_zip(os.path.join(rel, release.WIN_ZIP), release.WIN_TOP,
                      {n: os.path.join(pcsrc, n) for n in os.listdir(pcsrc)}, deflate=False)
    write(os.path.join(rel, "gdl.nro"), nro_with_canon(b"switch 1.1.0\n", b"canon 2\nanchor 1000\nbuild 1100\n"))
    # Releases whose zip holds more than the launcher installs.
    evil = {}
    for kind, extra in (("extra", release.WIN_TOP + "/evil.dll"), ("climb", release.WIN_TOP + "/../evil.exe")):
        d = os.path.join(work, "release-" + kind)
        os.makedirs(d)
        shutil.copy(os.path.join(rel, release.WIN_ZIP), os.path.join(d, release.WIN_ZIP))
        with zipfile.ZipFile(os.path.join(d, release.WIN_ZIP), "a", zipfile.ZIP_STORED) as z:
            z.writestr(zipfile.ZipInfo(extra, release.ZIP_TIME), b"not a release file\n")
        evil[kind] = d
    before = {p: sha(p) for p in planted}
    old_install = {n: sha(os.path.join(install, n)) for n in ("gdl-launcher.exe", "gdl.exe", "gdl.canon",
                                                              "LICENSE.txt")}

    def start_mock(assets, logfile):
        m = subprocess.Popen([sys.executable, os.path.join(ROOT, "tools", "update_mock_server.py"),
                              "--assets", assets, "--tag", "v1.1.0", "--log", logfile],
                             stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, **NOWINDOW)
        line = m.stdout.readline().split()
        if len(line) != 2 or line[0] != "listening":
            m.kill()
            raise Fail("the mock server didn't start")
        return m, "http://127.0.0.1:%s" % line[1]

    def stop_mock(m):
        try:
            m.stdin.close()
            m.wait(timeout=10)
        except Exception:
            m.kill()

    mock = None
    try:
        mock, base = start_mock(rel, log)
        env = dict(os.environ, GDL_HEADLESS="1", GDL_USER_DIR=user, GDL_UPDATE_TOKEN="test-token-never-sent",
                   GDL_UPDATE_URL=base + "/good/releases/latest", SDL_AUDIODRIVER="dummy")
        for k in ("GDL_CONFIG", "GDL_UPDATE_CURRENT", "GDL_EXE", "GDL_UPDATE_MODE"):
            env.pop(k, None)

        def run(exe, cmd, **extra):
            e = dict(env, **extra)
            p = subprocess.run([exe, "--cli"] + cmd, env=e, cwd=work, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, text=True, timeout=120, **NOWINDOW)
            print("$ %s %s\n%s%s" % (os.path.basename(exe), " ".join(cmd), p.stdout, p.stderr), flush=True)
            return p

        exe = os.path.join(install, "gdl-launcher.exe")
        requests = lambda: open(log, encoding="utf-8").read().splitlines() if os.path.exists(log) else []

        p = run(exe, ["update", "check"], GDL_UPDATE_CURRENT="dev")
        check(p.returncode == 0 and "never updates" in p.stdout and not requests(),
              "a dev build never asks the feed")

        p = run(exe, ["update", "check"], GDL_UPDATE_CURRENT="1.0.0")
        check(p.returncode == 0 and "update available: v1.1.0" in p.stdout, "check: v1.1.0 is newer than 1.0.0")
        p = run(exe, ["update", "check"], GDL_UPDATE_CURRENT="1.1.0")
        check(p.returncode == 0 and "up to date" in p.stdout, "check: nothing newer than 1.1.0")
        p = run(exe, ["update", "check"], GDL_UPDATE_CURRENT="1.0.0", GDL_UPDATE_URL=base + "/none/releases/latest")
        check(p.returncode == 1 and "HTTP 404" in p.stderr, "check: a missing feed is an error")

        p = run(exe, ["update", "apply"], GDL_UPDATE_CURRENT="1.0.0",
                GDL_UPDATE_URL=base + "/bad/releases/latest")
        check(p.returncode == 1 and "doesn't match SHA256SUMS" in p.stderr, "apply: a bad hash is refused")
        check({n: sha(os.path.join(install, n)) for n in old_install} == old_install,
              "apply: after a bad hash the install is unchanged")
        check(not os.path.exists(os.path.join(install, "update")) and
              not any(n.endswith(".old") for n in os.listdir(install)),
              "apply: after a bad hash no update folder or .old is left")

        for kind, d in sorted(evil.items()):
            m, b = start_mock(d, os.path.join(work, "mock-%s.log" % kind))
            try:
                p = run(exe, ["update", "apply"], GDL_UPDATE_CURRENT="1.0.0", GDL_UPDATE_MODE="apply",
                        GDL_UPDATE_URL=b + "/good/releases/latest")
            finally:
                stop_mock(m)
            check(p.returncode == 1 and "isn't a file the launcher installs" in p.stderr and
                  "nothing was changed" in p.stderr, "apply: a zip with a file off the list (%s) is refused" % kind)
            check({n: sha(os.path.join(install, n)) for n in old_install} == old_install and
                  not os.path.exists(os.path.join(install, "update")) and
                  not any(n.endswith(".old") or n.startswith("evil") for n in os.listdir(install)) and
                  not os.path.exists(os.path.join(work, "evil.exe")),
                  "apply: after a refused zip (%s) the install is unchanged, nothing left" % kind)

        n_before = len(requests())
        p = run(exe, ["update", "apply"], GDL_UPDATE_CURRENT="1.0.0", GDL_UPDATE_MODE="notify")
        check(p.returncode == 0 and "only points at the release page" in p.stdout and "/good/page/v1.1.0" in p.stdout,
              "notify mode: apply only names the release page")
        check({n: sha(os.path.join(install, n)) for n in old_install} == old_install and
              not any("/dl/" in r for r in requests()[n_before:]),
              "notify mode: nothing downloaded, the install unchanged")

        p = run(exe, ["update", "apply"], GDL_UPDATE_CURRENT="1.0.0", GDL_UPDATE_MODE="apply")
        check(p.returncode == 0 and "updated to v1.1.0" in p.stdout, "apply: updated to v1.1.0")
        for n in ("gdl-launcher.exe", "gdl.exe", "LICENSE.txt"):
            check(sha(os.path.join(install, n)) == sha(os.path.join(pcsrc, n)), "apply: %s is the release's" % n)
        # The live copy's table comes with gdl.exe; the old one beside it
        # is left, and the game skips it (another build's).
        check(canon_embed.table_of(os.path.join(install, "gdl.exe")) == new_table,
              "apply: the new gdl.exe carries the new build's gdl.canon")
        check(sha(os.path.join(install, "gdl.canon")) == old_install["gdl.canon"],
              "apply: the old install's loose gdl.canon is left as it was")
        check(not os.path.exists(os.path.join(install, "gdl.nro")), "apply: the Switch's gdl.nro isn't installed")
        check(not os.path.exists(os.path.join(install, release.WIN_ZIP)), "apply: the zip itself isn't left")
        check(os.path.exists(os.path.join(install, "gdl-launcher.exe.old")),
              "apply: the running launcher was moved aside as .old")
        check(not os.path.exists(os.path.join(install, "update")), "apply: the update folder is gone")
        check({p: sha(p) for p in planted} == before,
              "apply: saves, gdl.ini and first-run data, both folders, untouched")

        p = run(exe, ["version"])
        check(p.returncode == 0 and not os.path.exists(os.path.join(install, "gdl-launcher.exe.old")),
              "the new launcher's start removes gdl-launcher.exe.old")
        check(sorted(os.listdir(install)) == sorted(["gdl-launcher.exe", "gdl.exe", "gdl.canon", "LICENSE.txt",
                                                     "gdl.ini",
                                                     "saves", "data", "gdl-launcher.exe.keep"]),
              "the install holds only its files: " + ", ".join(sorted(os.listdir(install))))

        if args.old_launcher:
            # The same release, applied by a released launcher with its own
            # (older) file list, as a player's 0.9.7 install updates.
            old = os.path.join(work, "install-old")
            write(os.path.join(old, "gdl-launcher.exe"), open(args.old_launcher, "rb").read())
            write(os.path.join(old, "gdl.exe"), b"game 1.0.0\n")
            write(os.path.join(old, "LICENSE.txt"), b"licence 1.0.0\n")
            oexe = os.path.join(old, "gdl-launcher.exe")
            p = run(oexe, ["update", "apply"], GDL_UPDATE_CURRENT="1.0.0", GDL_UPDATE_MODE="apply")
            check(p.returncode == 0 and "updated to v1.1.0" in p.stdout,
                  "old launcher: applies the release (no file off its list)")
            check(sha(os.path.join(old, "gdl.exe")) == sha(os.path.join(pcsrc, "gdl.exe")) and
                  canon_embed.table_of(os.path.join(old, "gdl.exe")) == new_table,
                  "old launcher: installs the new gdl.exe with its gdl.canon inside")
            check(not os.path.exists(os.path.join(old, "update")), "old launcher: the update folder is gone")

        if args.switch_apply:
            # gdl.nro's steps on a copy of the SD card's layout, the NRO
            # inside sdmc:/switch/gdl/ beside the player's files.
            sd = os.path.join(work, "sd", "switch", "gdl")
            nro = os.path.join(sd, "gdl.nro")
            write(nro, b"switch 1.0.0\n")
            sd_planted = {os.path.join(sd, "env.txt"): b"GDL_GLYPHS=switch\n",
                          os.path.join(sd, "user", "gdl.ini"): b"[update]\ncheck = 1\n",
                          os.path.join(sd, "user", "xbox", "u", "slot0.sav"): b"\x09save\x0a",
                          os.path.join(sd, "data", "tables.bin"): b"\x0bgenerated from the disc\x0c",
                          os.path.join(sd, "disc", "game.dat"): b"the player's disc",
                          os.path.join(sd, "hd-textures.gtp"): b"GTP pack"}
            for p, data in sd_planted.items():
                write(p, data)
            sd_before = {p: sha(p) for p in sd_planted}
            sd_names = sorted(os.listdir(sd))

            def nx(feed):
                e = dict(env, GDL_UPDATE_CURRENT="1.0.0")
                p = subprocess.run([args.switch_apply, "switch-apply", nro, base + feed], env=e,
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=120,
                                   **NOWINDOW)
                print("$ switch-apply %s\n%s" % (feed, p.stdout), flush=True)
                return p

            p = nx("/bad/releases/latest")
            check(p.returncode == 1 and "doesn't match" in p.stdout and sha(nro) == hashlib.sha256(
                b"switch 1.0.0\n").hexdigest() and sorted(os.listdir(sd)) == sd_names,
                "Switch: a bad gdl.nro hash is refused; gdl.nro unchanged, nothing left beside it")
            p = nx("/good/releases/latest")
            check(p.returncode == 0 and "updated to v1.1.0" in p.stdout and
                  sha(nro) == sha(os.path.join(rel, "gdl.nro")), "Switch: gdl.nro replaced by the release's")
            check(sorted(os.listdir(sd)) == sd_names, "Switch: no .new, .old or .part left beside gdl.nro")
            check(release.nro_romfs_files(nro).get(release.CANON) == b"canon 2\nanchor 1000\nbuild 1100\n",
                  "Switch: the new gdl.nro carries its own gdl.canon in its romfs")
            check({p: sha(p) for p in sd_planted} == sd_before,
                  "Switch: env.txt, gdl.ini, saves, first-run data, disc and texture pack untouched")

        reqs = [json.loads(r) for r in requests()]
        check(reqs and not any(r["auth"] for r in reqs), "no request carried the token (%d requests)" % len(reqs))
        check(any("/dl/" in r["path"] and r["host"].startswith("localhost") for r in reqs),
              "downloads followed the redirect to the download host")
    except Fail as e:
        print("FAIL    " + str(e))
        print("update_e2e: FAIL")
        return 1
    finally:
        if mock:
            stop_mock(mock)
    print("update_e2e: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
