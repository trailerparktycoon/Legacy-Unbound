"""Headless netplay checks on one PC (docs/netplay.md, docs/online.md).

Runs a pc64 host and one to three joiners, optionally through badnet.py
and (online) the relay server, then a one-console reference run of the
same pads at the delay the host picked, and compares the state hashes.

    python tools/scripts/netrun.py lan100 --proxy "--rtt 100 --jitter 5 --loss 2"
    python tools/scripts/netrun.py on3s --online --join-extra GDL_NET_CUT=1500:3000
    python tools/scripts/netrun.py drop30 --online --joiners 2 --join2-extra GDL_NET_CUT=1500:30000 --no-ref

LAN: badnet sits between the joiners and the host. Online: between every
console and the server (a direct path between consoles bypasses it).
Output goes to scratch/runs/<name>/ (host/, join1/, ..., ref/).
"""
import argparse
import os
import re
import shlex
import subprocess
import sys
import time

WT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCR = os.path.join(WT, "tools", "scripts")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("name")
    ap.add_argument("--online", action="store_true", help="through gdl-relay (host-online, join-online)")
    ap.add_argument("--joiners", type=int, default=1, choices=(1, 2, 3))
    ap.add_argument("--frames", type=int, default=6000)
    ap.add_argument("--proxy", default=None, metavar="BADNET_ARGS")
    ap.add_argument("--port", type=int, default=47700, help="the host's (LAN) or the server's (online) port")
    ap.add_argument("--delay", default=None, help="GDL_NET_DELAY for the host (default: auto)")
    ap.add_argument("--host-extra", default="", metavar="K=V,...")
    ap.add_argument("--join-extra", default="", metavar="K=V,...", help="for joiner 1")
    ap.add_argument("--join2-extra", default="", metavar="K=V,...")
    ap.add_argument("--join3-extra", default="", metavar="K=V,...")
    ap.add_argument("--no-ref", action="store_true")
    ap.add_argument("--timeout", type=int, default=900, help="seconds for the whole run")
    ap.add_argument("--exe", default=os.path.join(WT, "build", "pc64", "RelWithDebInfo", "gdl.exe"))
    ap.add_argument("--relay", default=os.path.join(WT, "scratch", "gdl-relay.exe"))
    ap.add_argument("--disc", default=os.environ.get("GDL_DISC_DIR", r"C:\repos\gdl-port\assets\disc"))
    a = ap.parse_args()

    out = os.path.join(WT, "scratch", "runs", a.name)
    os.makedirs(out, exist_ok=True)
    pads = [os.path.join(SCR, "four_players_pad.txt"), os.path.join(SCR, "net_join_pad.txt")]

    def env_for(role, extra):
        d = os.path.join(out, role)
        os.makedirs(os.path.join(d, "user"), exist_ok=True)
        for f in ("gdl.log", "statehash.txt"):
            if os.path.exists(os.path.join(d, f)):
                os.remove(os.path.join(d, f))
        e = dict(os.environ)
        e.update({
            "GDL_HEADLESS": "1", "SDL_AUDIODRIVER": "dummy", "GDL_DISC_DIR": a.disc,
            "GDL_USER_DIR": os.path.join(d, "user"), "GDL_STUBS": "continue",
            "GDL_STATEHASH": os.path.join(d, "statehash.txt"), "GDL_FRAMES": str(a.frames),
            "GDL_LOG": os.path.join(d, "gdl.log"), "GDL_NET_PACE": "0",
        })
        for kv in filter(None, extra.split(",")):
            k, v = kv.split("=", 1)
            e[k] = v
        return d, e

    helpers = []
    target = a.port
    if a.online:
        srv = subprocess.Popen([a.relay, "-listen", "127.0.0.1:%d" % a.port, "-log-every", "5s"],
                               stdout=open(os.path.join(out, "relay.log"), "w"), stderr=subprocess.STDOUT)
        helpers.append(srv)
    if a.proxy is not None:
        target = a.port + 1
        px = subprocess.Popen([sys.executable, os.path.join(SCR, "badnet.py"), "--listen", "127.0.0.1:%d" % target,
                               "--to", "127.0.0.1:%d" % a.port, "--stats", os.path.join(out, "badnet.json")]
                              + shlex.split(a.proxy),
                              stdout=open(os.path.join(out, "badnet.log"), "w"), stderr=subprocess.STDOUT)
        helpers.append(px)

    hd, he = env_for("host", "")
    he.update({"GDL_NET_BIND": "127.0.0.1", "GDL_NET_PLAYERS": str(a.joiners + 1), "GDL_PAD_SCRIPT": pads[0]})
    if a.delay:
        he["GDL_NET_DELAY"] = a.delay
    if a.online:
        he.update({"GDL_NET": "host-online", "GDL_NET_SERVER": "127.0.0.1:%d" % target})
    else:
        he.update({"GDL_NET": "host", "GDL_NET_PORT": str(a.port)})
    for kv in filter(None, a.host_extra.split(",")):
        k, v = kv.split("=", 1)
        he[k] = v
    t0 = time.time()
    procs = [("host", subprocess.Popen([a.exe], cwd=hd, env=he))]
    code = None
    if a.online:
        for _ in range(300):
            time.sleep(0.1)
            try:
                m = re.search(r"room code ([A-Z0-9]{6})", open(os.path.join(hd, "gdl.log"), errors="replace").read())
            except OSError:
                m = None
            if m:
                code = m.group(1)
                break
        print("room code", code, flush=True)
    extras = [a.join_extra, a.join2_extra, a.join3_extra]
    for j in range(a.joiners):
        jd, je = env_for("join%d" % (j + 1), "")
        je["GDL_NET_BIND"] = "127.0.0.1"
        if j == 0:
            je["GDL_PAD_SCRIPT"] = pads[1]
        else:
            je.pop("GDL_PAD_SCRIPT", None)
        if a.online:
            je.update({"GDL_NET": "join-online", "GDL_NET_SERVER": "127.0.0.1:%d" % target,
                       "GDL_NET_ROOM": code or "XXXXXX"})
        else:
            je.update({"GDL_NET": "join", "GDL_NET_ADDRESS": "127.0.0.1:%d" % target})
        for kv in filter(None, extras[j].split(",")):
            k, v = kv.split("=", 1)
            je[k] = v
        procs.append(("join%d" % (j + 1), subprocess.Popen([a.exe], cwd=jd, env=je)))
        time.sleep(0.3)  # in order: joiner 1 is player 2
    codes = {}
    for name, p in procs:
        try:
            codes[name] = p.wait(timeout=max(1, a.timeout - (time.time() - t0)))
        except subprocess.TimeoutExpired:
            p.kill()
            codes[name] = "timeout"
    wall = time.time() - t0
    for p in helpers:
        p.terminate()
        try:
            p.wait(timeout=10)
        except subprocess.TimeoutExpired:
            p.kill()

    log = open(os.path.join(hd, "gdl.log"), errors="replace").read()
    m = re.search(r"net: delay (\d+) frames", log)
    delay = int(m.group(1)) if m else None
    print("exit codes", codes, "wall %.1f s" % wall)
    print("delay", delay)
    names = [n for n, _ in procs]
    if not a.no_ref and delay:
        rd, re_ = env_for("ref", "")
        refpad = os.path.join(out, "ref_pad.txt")
        with open(refpad, "w") as f:
            subprocess.run([sys.executable, os.path.join(SCR, "net_ref_pad.py"), "--delay", str(delay)] + pads,
                           stdout=f, check=True)
        re_.update({"GDL_FRAME_US": "34000", "GDL_PAD_SCRIPT": refpad})
        re_.pop("GDL_NET_PACE", None)
        subprocess.run([a.exe], cwd=rd, env=re_, timeout=600)
        names.append("ref")
    diff = os.path.join(SCR, "statehash_diff.py")
    for i, x in enumerate(names):
        for y in names[i + 1:]:
            if a.joiners > 1 and "ref" in (x, y):
                continue  # the reference has no third console's port
            r = subprocess.run([sys.executable, diff, os.path.join(out, x, "statehash.txt"),
                                os.path.join(out, y, "statehash.txt")], capture_output=True, text=True)
            lines = (r.stdout + r.stderr).strip().splitlines()
            print("%s vs %s: %s" % (x, y, lines[-1] if lines else r.returncode))
    keys = re.compile(r"round trip|delay \d|lost|is back|introduc|direct path|relayed|dropped|left|GDL_NET_|woke|"
                      r"now sends|session is over|gone")
    for n, _ in procs:
        print("--- %s" % n)
        for line in open(os.path.join(out, n, "gdl.log"), errors="replace"):
            if line.startswith("gdl: net:") and keys.search(line):
                print("  " + line.rstrip()[10:])


if __name__ == "__main__":
    main()
