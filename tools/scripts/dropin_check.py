#!/usr/bin/env python3
"""Online drop-in checked (docs/netplay.md, "Joining mid-game"; docs/screen-tour.md
"Drop-in"): a player joining a game under way, and one taking their seat
back after a drop.

    python3 tools/scripts/dropin_check.py --exe <gdl> --disc <disc> [--relay <gdl-relay>]

1. Late join (netrun.py --late, LAN, paced to the fixed clock's 30 frames a
   second): a host and joiner 1 start together; joiner 2 says hello LATE
   seconds in and joins the game under way as player 3, catches up from the
   session's start and plays live. Every console must stop at its frame
   limit, all three state hashes must MATCH, and from LATE_SETTLE frames
   after it caught up joiner 2 must draw the host's screens (GDL_SCREENLOG,
   sampled every 30 frames: the words, then the pictures' names). The host
   and joiner 1 must say on screen that player 3 joined the game.
2. Seat reclaim (net_reclaim.py, online through a local gdl-relay): a
   joiner dropped by the host's timeout takes its seat back; another
   profile can't; after a deliberate leave the seat stays closed. Needs
   --relay (ci.py builds it with Go); without one, skipped and said so.

--device SPEC: the same with the game hosted on a Switch, a Deck or an
RG552 (tools/scripts/devices.py) at its LAN address, both joiners here,
joiner 2 late (netplay is UDP: no adb reverse; only this machine's own
packets go out, so its firewall needs no rule for a new gdl.exe). An
emulator, which a joiner here can't reach, joins a host here instead.

--android: the late join with the game on the attached emulator or device
as joiner 2 (host and joiner 1 here, --exe; through --address, the
emulator's alias for this machine), its hashes and screens the host's.
Joiner 1 leaves at the end, and the game on Android must say so.

Logs in scratch/runs/<run>/ (netrun.py's folders). PASS, or every failure;
exits 0 or 1.
"""
import argparse
import os
import re
import subprocess
import sys

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
import screentour  # noqa: E402

RUN = "ci-dropin"
FRAMES, LATE = 2400, 30
LATE_SETTLE = 60  # frames after catching up before the screens must agree
PACED = "GDL_NET_PACE=1,GDL_SCREENLOG=screen.txt"


def state_at(entries, frame):
    """(game_mode, words) on screen at frame, from screentour.screens."""
    e = screentour.on_screen(entries, frame)
    return (e[1], sorted(e[2])) if e else None


def shown(d, line, what, fails):
    """The console in folder d put line on its screen (quick_chat.c logs it)."""
    try:
        with open(os.path.join(d, "gdl.log"), encoding="utf-8", errors="replace") as f:
            ok = "gdl: net: shown: " + line in f.read()
    except OSError:
        ok = False
    print("%s: %s '%s'" % (what, "said" if ok else "never said", line))
    if not ok:
        fails.append("%s: the screen never said '%s' (%s)" % (what, line, d))


def late_join(exe, disc, fails):
    out = os.path.join(ROOT, "scratch", "runs", RUN)
    p = subprocess.run([sys.executable, os.path.join(SCR, "netrun.py"), RUN, "--joiners", "2", "--frames",
                        str(FRAMES), "--late", str(LATE), "--no-ref", "--timeout", "300", "--exe", exe, "--disc",
                        disc, "--host-extra", PACED, "--join-extra", PACED, "--join2-extra", PACED],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    text = p.stdout
    with open(os.path.join(out, "netrun.txt"), "w") as f:
        f.write(text)
    m = re.search(r"exit codes (\{.*\})", text)
    codes = m.group(1) if m else "none"
    if not m or re.search(r"'\w+': (?!0\b)", codes):
        fails.append("late join: not every console stopped at its frame limit: %s (%s)" % (codes, out))
    for pair in ("host vs join1", "host vs join2", "join1 vs join2"):
        mm = re.search(r"%s: (.*)" % pair, text)
        print("late join: %s: %s" % (pair, mm.group(1) if mm else "not compared"))
        if not mm or mm.group(1).strip() != "MATCH":
            fails.append("late join: %s: %s" % (pair, mm.group(1) if mm else "not compared"))
    try:
        with open(os.path.join(out, "join2", "gdl.log"), encoding="utf-8", errors="replace") as f:
            jlog = f.read()
    except OSError:
        jlog = ""
    seat = re.search(r"the game is under way: this console joins it as player (\d)", jlog)
    up = re.search(r"caught up at frame (\d+): playing live", jlog)
    print("late join: joiner 2 %s, %s" % ("joined as player %s" % seat.group(1) if seat else "didn't join under way",
                                          "caught up at frame %s" % up.group(1) if up else "never caught up"))
    if not seat or seat.group(1) != "3":
        fails.append("late join: joiner 2 didn't join the game under way as player 3 (%s)" % out)
    if not up:
        fails.append("late join: joiner 2 never caught up (%s)" % out)
        return
    for role in ("host", "join1"):
        shown(os.path.join(out, role), "player 3 joined the game", "late join: " + role, fails)
    compare_screens(os.path.join(out, "host", "screen.txt"), os.path.join(out, "join2", "screen.txt"),
                    int(up.group(1)), "late join", fails)


def android_late(exe, disc, address, fails, device=None):
    """The late joiner on the attached emulator or device: a host and
    joiner 1 here (exe, as netrun.py starts them), the game on Android
    joining through address (the emulator's alias for this machine) LATE
    seconds in. Its state hashes and screens must be the host's."""
    import time
    import android
    import gamecheck
    import netports
    out = os.path.join(ROOT, "scratch", "runs", RUN + ("-android" if device is None else ""))
    port, run_id = netports.free_udp_base(2), netports.test_id()
    pads = [os.path.join(SCR, "four_players_pad.txt"), os.path.join(SCR, "net_join_pad.txt")]
    procs = []

    def env_for(role):
        d = os.path.join(out, role)
        if os.path.isdir(d):
            for f in os.listdir(d):
                if os.path.isfile(os.path.join(d, f)):
                    os.remove(os.path.join(d, f))
        os.makedirs(os.path.join(d, "user"), exist_ok=True)
        env = dict(os.environ, GDL_HEADLESS="1", SDL_AUDIODRIVER="dummy", GDL_DISC_DIR=disc,
                   GDL_USER_DIR=os.path.join(d, "user"), GDL_STUBS="continue",
                   GDL_STATEHASH=os.path.join(d, "statehash.txt"), GDL_FRAMES=str(FRAMES),
                   GDL_LOG=os.path.join(d, "gdl.log"), GDL_NET_PACE="1", GDL_NET_TEST_ID=run_id,
                   GDL_SCREENLOG=os.path.join(d, "screen.txt"), GDL_NET_BIND="127.0.0.1")
        if device is not None:
            env.pop("GDL_NET_BIND")  # a device on the LAN joins: the host listens there too
        return d, env

    hd, he = env_for("host")
    he.update(GDL_NET="host", GDL_NET_PORT=str(port), GDL_NET_PLAYERS="2", GDL_PAD_SCRIPT=pads[0])
    jd, je = env_for("join1")
    # Joiner 1 leaves once the frames below are compared: the emulator says so.
    je.update(GDL_NET="join", GDL_NET_ADDRESS="127.0.0.1:%d" % port, GDL_PAD_SCRIPT=pads[1],
              GDL_NET_LEAVE_AT=str(FRAMES - 45))
    t0 = time.time()
    procs.append(subprocess.Popen([exe], cwd=hd, env=he, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT))
    time.sleep(0.3)
    procs.append(subprocess.Popen([exe], cwd=jd, env=je, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT))
    ad = os.path.join(out, "android" if device is None else device.kind)
    os.makedirs(ad, exist_ok=True)
    time.sleep(max(0.0, LATE - (time.time() - t0)))
    join = dict(GDL_FIXED_CLOCK="1", GDL_HEADLESS="1", SDL_AUDIODRIVER="dummy", GDL_STUBS="continue",
                GDL_FRAMES=str(FRAMES), GDL_NET="join", GDL_NET_ADDRESS="%s:%d" % (address, port),
                GDL_NET_PACE="1", GDL_NET_TEST_ID=run_id, GDL_STATEHASH="statehash.txt", GDL_SCREENLOG="screen.txt")
    if device is not None:
        # The runner's own way (devices.py), with no pad script or start wave.
        device.run(ad, None, FRAMES, dict(join, GDL_START_WAVE=None, GDL_PAD_SCRIPT=None))
    else:
        cmd = [sys.executable, os.path.join(SCR, "android.py"), "run", "--out", ad, "--timeout", "300"]
        for k, v in join.items():
            cmd += ["--env", "%s=%s" % (k, v)]
        r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        with open(os.path.join(ad, "android-run.txt"), "w") as f:
            f.write(r.stdout)
    for p in procs:
        try:
            p.wait(timeout=max(1, 300 - (time.time() - t0)))
        except subprocess.TimeoutExpired:
            p.kill()
            fails.append("android late join: a console here never stopped")
    try:
        with open(os.path.join(ad, "gdl.log"), encoding="utf-8", errors="replace") as f:
            jlog = f.read()
    except OSError:
        jlog = ""
    up = re.search(r"caught up at frame (\d+): playing live", jlog)
    seat = re.search(r"this console joins it as player (\d)", jlog)
    print("android late join: %s, %s" % ("joined as player %s" % seat.group(1) if seat else "didn't join under way",
                                         "caught up at frame %s" % up.group(1) if up else "never caught up"))
    if not seat or not up:
        fails.append("android late join: the emulator didn't join the game under way and catch up (%s)" % ad)
        return
    d = subprocess.run([sys.executable, os.path.join(SCR, "statehash_diff.py"), os.path.join(hd, "statehash.txt"),
                        os.path.join(ad, "statehash.txt"), "--upto", str(FRAMES - 60)], capture_output=True,
                       text=True)
    last = ((d.stdout + d.stderr).strip().splitlines() or ["?"])[-1]
    print("android late join: host vs android: %s" % last)
    if last.strip() != "MATCH":
        fails.append("android late join: host vs android: %s" % last)
    compare_screens(os.path.join(hd, "screen.txt"), os.path.join(ad, "screen.txt"), int(up.group(1)),
                    "android late join", fails)
    shown(ad, "player 2 left the game", "android late join", fails)


def device_hosts(exe, disc, device, address, fails):
    """The late join with the game hosted on a device (devices.py) at its
    LAN address: joiner 1 here at once, joiner 2 here LATE seconds in.
    Only this machine's own packets go out to the device, so no firewall
    rule is needed here (a host here was blocked: Windows Firewall blocks
    a new gdl.exe's inbound UDP, and rc_check unpacks a new one each
    run). Joiner 2's state hashes and screens must be the host's."""
    import threading
    import time
    import netports
    out = os.path.join(ROOT, "scratch", "runs", RUN)
    port, run_id = netports.free_udp_base(2), netports.test_id()
    hd = os.path.join(out, device.kind)
    os.makedirs(hd, exist_ok=True)
    host = dict(GDL_FIXED_CLOCK="1", GDL_HEADLESS="1", SDL_AUDIODRIVER="dummy", GDL_STUBS="continue",
                GDL_FRAMES=str(FRAMES), GDL_NET="host", GDL_NET_PORT=str(port), GDL_NET_PLAYERS="2",
                GDL_NET_PACE="1", GDL_NET_TEST_ID=run_id, GDL_STATEHASH="statehash.txt",
                GDL_SCREENLOG="screen.txt", GDL_START_WAVE=None)
    def read(d):
        try:
            with open(os.path.join(d, "gdl.log"), encoding="utf-8", errors="replace") as f:
                return f.read()
        except OSError:
            return ""

    ran = {}
    t = threading.Thread(target=lambda: ran.setdefault("rc", device.run(hd, "four_players_pad.txt", FRAMES, host)))
    t0 = time.time()
    t.start()
    procs, dirs = [], {}
    for role, pad, wait in (("join1", "net_join_pad.txt", 2), ("join2", None, LATE)):
        if role == "join2":
            # LATE seconds after the game started, not after this call: a
            # device takes its own time to start (a Switch's settle, takeover
            # and launch are a minute or more), and joiner 2 must come in
            # under way, not with joiner 1 before the start.
            while time.time() - t0 < 600 and t.is_alive() and "the game starts" not in read(dirs["join1"]):
                time.sleep(1)
            t0 = time.time()
        time.sleep(max(0.0, wait - (time.time() - t0)))
        d = os.path.join(out, role)
        if os.path.isdir(d):
            for f in os.listdir(d):
                if os.path.isfile(os.path.join(d, f)):
                    os.remove(os.path.join(d, f))
        os.makedirs(os.path.join(d, "user"), exist_ok=True)
        env = dict(os.environ, GDL_HEADLESS="1", SDL_AUDIODRIVER="dummy", GDL_DISC_DIR=disc,
                   GDL_USER_DIR=os.path.join(d, "user"), GDL_STUBS="continue", GDL_FIXED_CLOCK="1",
                   GDL_STATEHASH=os.path.join(d, "statehash.txt"), GDL_FRAMES=str(FRAMES),
                   GDL_LOG=os.path.join(d, "gdl.log"), GDL_NET="join", GDL_NET_ADDRESS="%s:%d" % (address, port),
                   GDL_NET_PACE="1", GDL_NET_TEST_ID=run_id, GDL_SCREENLOG=os.path.join(d, "screen.txt"))
        if pad:
            env["GDL_PAD_SCRIPT"] = os.path.join(SCR, pad)
        dirs[role] = d
        procs.append(subprocess.Popen([exe], cwd=d, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT))
    for p in procs:
        try:
            p.wait(timeout=max(1, 300 - (time.time() - t0)))
        except subprocess.TimeoutExpired:
            p.kill()
            fails.append("%s late join: a console here never stopped" % device.kind)
    t.join()
    if ran.get("rc") != 0:
        fails.append("%s late join: the host on the device didn't stop at its frame limit (%s)" % (device.kind, hd))
    try:
        with open(os.path.join(dirs["join2"], "gdl.log"), encoding="utf-8", errors="replace") as f:
            jlog = f.read()
    except OSError:
        jlog = ""
    up = re.search(r"caught up at frame (\d+): playing live", jlog)
    seat = re.search(r"this console joins it as player (\d)", jlog)
    what = "%s late join" % device.kind
    print("%s: joiner 2 %s, %s" % (what, "joined as player %s" % seat.group(1) if seat else "didn't join under way",
                                    "caught up at frame %s" % up.group(1) if up else "never caught up"))
    if not seat or not up:
        fails.append("%s: joiner 2 didn't join the device's game under way and catch up (%s)" % (what, out))
        return
    for other in ("join1", "join2"):
        d = subprocess.run([sys.executable, os.path.join(SCR, "statehash_diff.py"), os.path.join(hd, "statehash.txt"),
                            os.path.join(dirs[other], "statehash.txt"), "--upto", str(FRAMES - 60)],
                           capture_output=True, text=True)
        last = ((d.stdout + d.stderr).strip().splitlines() or ["?"])[-1]
        print("%s: host vs %s: %s" % (what, other, last))
        if last.strip() != "MATCH":
            fails.append("%s: host vs %s: %s" % (what, other, last))
    compare_screens(os.path.join(hd, "screen.txt"), os.path.join(dirs["join2"], "screen.txt"), int(up.group(1)),
                    what, fails)


def compare_screens(host_log, late_log, caught, what, fails):
    """The late joiner's screens are the host's from LATE_SETTLE frames
    after it caught up (sampled every 30 frames)."""
    host, late = screentour.screens(host_log), screentour.screens(late_log)
    start, n = caught + LATE_SETTLE, 0
    for f in range(start - start % 30 + 30, FRAMES - 60, 30):
        a, b = state_at(host, f), state_at(late, f)
        n += 1
        if a != b:
            fails.append("%s: at frame %d the joiner shows %s, the host %s" % (what, f, b, a))
            return
    print("%s: the joiner drew the host's screens at %d frames from %d" % (what, n, start))
    if n < 10:
        fails.append("%s: only %d frames to compare after catching up" % (what, n))


def reclaim(exe, disc, relay, fails):
    if not relay or not os.path.isfile(relay):
        print("reclaim: skipped (no gdl-relay; ci.py builds one with Go)")
        return
    p = subprocess.run([sys.executable, os.path.join(SCR, "net_reclaim.py"), "--exe", exe, "--relay", relay,
                        "--disc", disc], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=900)
    print("\n".join("reclaim: " + l for l in p.stdout.strip().splitlines()[-6:]))
    if p.returncode:
        fails.append("reclaim: net_reclaim.py failed (scratch/runs/reclaim)")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--disc", required=True)
    ap.add_argument("--relay", help="a gdl-relay for the reclaim (else skipped)")
    ap.add_argument("--android", action="store_true",
                    help="the late joiner on the attached emulator or device instead (--exe hosts here)")
    ap.add_argument("--address", default="10.0.2.2", help="--android: the emulator's address for this machine")
    ap.add_argument("--run-name", help="the run's folder name under scratch/runs (each device's its own when several "
                    "run at once)")
    ap.add_argument("--device", help="the host on another device (tools/scripts/devices.py), both joiners "
                    "here reaching it on the LAN")
    a = ap.parse_args()
    if a.run_name:
        global RUN
        RUN = a.run_name
    fails = []
    if a.device:
        import devices
        dev = devices.from_spec(a.device)
        address = dev.address()
        if address:
            device_hosts(os.path.abspath(a.exe), a.disc, dev, address, fails)
        else:  # an emulator: the host here, the device joining it
            android_late(os.path.abspath(a.exe), a.disc, devices.lan_address(), fails, dev)
    elif a.android:
        android_late(os.path.abspath(a.exe), a.disc, a.address, fails)
    else:
        late_join(os.path.abspath(a.exe), a.disc, fails)
        reclaim(os.path.abspath(a.exe), a.disc, a.relay, fails)
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
