#!/usr/bin/env python3
"""A forced desync and its report (docs/netplay.md, "A desync report").

A host and a joiner on a LAN, the joiner's state spoiled on purpose at
frame 2,500 (GDL_NET_SPOIL) with resyncs off (GDL_NET_RESYNC=0 on the
host, which asks for them), so the
session ends in a desync. Then:

- each console wrote desync-<frame>-<host|join>.txt with the session's
  inputs at its end (desync_replay.py extract checks the block, its crc32
  and that the log holds pads and START only), and the two logs agree on
  every frame both have;
- the host's log played again here (desync_replay.py run, GDL_NET_CATCHUP)
  gives the host's own state hashes from frame 0 to the split;
- a report made after it (tools/scripts/netcheck.py, the mock report
  service with the Go service's rules) carries the host's dump and its
  block.

    python3 tools/scripts/desync_check.py --exe <gdl> --disc <disc> [--work DIR] [--no-report]
    python3 tools/scripts/desync_check.py --android --exe <gdl> --disc <disc> [--address 10.0.2.2]

--android: the joiner is the game on the attached emulator or device
(android.py; the host here, exe), which it reaches at --address (the
emulator's alias for this machine); its dump comes back with adb, and the
log is also played on Android (desync_replay.py run --android).

Prints each check and PASS, or FAIL lines; exit 0 or 1.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
import desync_replay  # noqa: E402

FRAMES = 3200
SPOIL = 2500


def dumps(folder):
    out = {}
    for dirpath, _dirs, files in os.walk(folder):
        for n in files:
            m = re.fullmatch(r"desync-(\d+)-(host|join)\.txt", n)
            if m:
                out[m.group(2)] = (int(m.group(1)), os.path.join(dirpath, n))
    return out


def extract(path, fails, who):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            raw, lo, hi = desync_replay.extract_text(f.read())
        first, frames, _sim = desync_replay.parse(raw)
    except Exception as e:  # noqa: BLE001 (any bad block is a failure to report)
        fails.append("%s's dump %s: %s" % (who, path, e))
        return None
    print("%s: the dump has the inputs, frames %d-%d (%d bytes)" % (who, first, first + frames - 1, len(raw)))
    return raw


def lan(exe, disc, work):
    """The session on this machine: (host folder, joiner folder)."""
    runs = os.path.join(ROOT, "scratch", "runs", "ci-desync")
    # An earlier session's dumps would be taken for this one's: their names
    # hold the frame, which moves by one or two with the delay.
    shutil.rmtree(runs, ignore_errors=True)
    p = subprocess.run([sys.executable, os.path.join(SCR, "netrun.py"), "ci-desync", "--frames", str(FRAMES),
                        "--no-ref", "--exe", exe, "--disc", disc, "--timeout", "400",
                        "--host-extra", "GDL_STATEHASH_EVERY=1,GDL_NET_RESYNC=0",
                        "--join-extra", "GDL_NET_SPOIL=%d,GDL_NET_RESYNC=0" % SPOIL],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    with open(os.path.join(work, "netrun.txt"), "w") as f:
        f.write(p.stdout)
    return os.path.join(runs, "host"), os.path.join(runs, "join1")


def android_join(exe, disc, work, address):
    """The host here, the joiner on Android: (host folder, a folder with the
    joiner's dump and log)."""
    import android
    import netports
    port, run_id = netports.free_udp_base(2), netports.test_id()
    hd, ad = os.path.join(work, "host"), os.path.join(work, "android")
    for d in (hd, ad):
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(os.path.join(d, "user"))
    he = dict(os.environ, GDL_HEADLESS="1", SDL_AUDIODRIVER="dummy", GDL_DISC_DIR=disc,
              GDL_USER_DIR=os.path.join(hd, "user"), GDL_STUBS="continue", GDL_STATEHASH=os.path.join(hd, "statehash.txt"),
              GDL_STATEHASH_EVERY="1", GDL_FRAMES=str(FRAMES), GDL_LOG=os.path.join(hd, "gdl.log"), GDL_NET_PACE="1",
              GDL_NET_TEST_ID=run_id, GDL_NET="host", GDL_NET_PORT=str(port), GDL_NET_PLAYERS="2", GDL_NET_RESYNC="0",
              GDL_PAD_SCRIPT=os.path.join(SCR, "four_players_pad.txt"))
    # The screen on and unlocked: a paused activity would quit the game.
    android.adb("shell", "input", "keyevent", "KEYCODE_WAKEUP", check=False)
    android.adb("shell", "wm", "dismiss-keyguard", check=False)
    host = subprocess.Popen([exe], cwd=hd, env=he, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    # No pad script there: the joiner stands still, and the host's pads
    # start the game.
    # The time limit is only for a run that hangs. The emulator draws four or
    # five frames a second here: frame 2400 came at 364 s in a run that
    # passed, and at 394 s on a busier Mac.
    cmd = [sys.executable, os.path.join(SCR, "android.py"), "run", "--out", ad, "--timeout", "700"]
    for k, v in dict(GDL_FIXED_CLOCK="1", GDL_STUBS="continue", GDL_MOVIES="0",
                     GDL_FRAMES=str(FRAMES), GDL_NET="join", GDL_NET_ADDRESS="%s:%d" % (address, port),
                     GDL_NET_PACE="1", GDL_NET_TEST_ID=run_id, GDL_NET_SPOIL=str(SPOIL), GDL_NET_RESYNC="0").items():
        cmd += ["--env", "%s=%s" % (k, v)]
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    with open(os.path.join(ad, "android-run.txt"), "w") as f:
        f.write(r.stdout)
    try:
        host.wait(timeout=120)
    except subprocess.TimeoutExpired:
        host.kill()
    # The dump is in the game's user folder, under the app's files.
    found = android.adb("shell", "run-as", android.PACKAGE, "find", "files", "-name", "'desync-*-join.txt'",
                        check=False).stdout or ""
    for rel in found.split():
        data = android.run_as_cat(rel[len("files/"):] if rel.startswith("files/") else rel)
        if data is not None:
            with open(os.path.join(ad, "user", os.path.basename(rel)), "wb") as f:
                f.write(data)
    return hd, ad


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--disc", required=True)
    ap.add_argument("--work", default=os.path.join(ROOT, "scratch", "desync-check"))
    ap.add_argument("--android", action="store_true", help="the joiner on the attached emulator or device")
    ap.add_argument("--address", default="10.0.2.2", help="--android: the emulator's address for this machine")
    ap.add_argument("--no-report", action="store_true", help="skip the report through the mock service")
    a = ap.parse_args()
    exe, work = os.path.abspath(a.exe), os.path.abspath(a.work)
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    fails = []
    t0 = time.time()
    hd, jd = android_join(exe, a.disc, work, a.address) if a.android else lan(exe, a.disc, work)
    try:
        with open(os.path.join(hd, "gdl.log"), encoding="utf-8", errors="replace") as f:
            hlog = f.read()
    except OSError:
        hlog = ""
    split = re.search(r"DESYNC at frame (\d+)", hlog)
    if not split:
        print("FAIL the spoiled joiner's game never came apart from the host's (%s)" % hd)
        return 1
    split = int(split.group(1))
    print("the games came apart at frame %d (%.0f s)" % (split, time.time() - t0))
    have = {"host": dumps(hd).get("host"), "join": dumps(jd).get("join")}
    for who, d in have.items():
        if not d:
            fails.append("no desync-*-%s.txt from the %s (%s)" % (who, "host" if who == "host" else "joiner",
                                                                   hd if who == "host" else jd))
    logs = {who: extract(d[1], fails, who) for who, d in have.items() if d}
    if logs.get("host") and logs.get("join"):
        h, j = logs["host"], logs["join"]
        n = min(len(h), len(j))
        if h[:n] != j[:n]:
            fails.append("the host's and the joiner's logs differ in their common frames")
        else:
            print("the host's and the joiner's logs agree")
    if logs.get("host"):
        gdll = os.path.join(work, "host.gdll")
        with open(gdll, "wb") as f:
            f.write(logs["host"])
        cmd = [sys.executable, os.path.join(SCR, "desync_replay.py"), "run", gdll, "--disc", a.disc,
               "--work", os.path.join(work, "replay"), "--against", os.path.join(hd, "statehash.txt"),
               "--upto", str(split - 1)]
        cmd += ["--android"] if a.android else ["--exe", exe]
        p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        verdict = (p.stdout.strip().splitlines() or ["?"])[-1]
        print("the host's log played again%s: %s" % (" on Android" if a.android else "", verdict))
        if p.returncode or not verdict.startswith("SAME"):
            fails.append("the host's log played again doesn't give the host's state hashes: %s" % verdict)
    if not a.no_report and have.get("host"):
        p = subprocess.run([sys.executable, os.path.join(SCR, "netcheck.py"), "--exe", exe, "--work",
                            os.path.join(work, "netcheck"), "--with", have["host"][1]],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        bad = [l for l in p.stdout.splitlines() if l.startswith("FAIL")]
        print("a report with the host's dump: %s" % ("accepted by the mock service" if not p.returncode else
                                                     "; ".join(bad) or "netcheck.py failed"))
        if p.returncode:
            fails.append("the report with the host's dump: %s" % ("; ".join(bad) or "netcheck.py failed"))
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
