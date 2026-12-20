#!/usr/bin/env python3
"""The game's own online features, checked against local stand-ins for the
report service and the release feed (docs/report.md, "Tests").

    python3 tools/scripts/netcheck.py --exe build/ci-mac/gdl [--work DIR] [--platform mac]
    python3 tools/scripts/netcheck.py --android [--work DIR]

--android runs the installed debug APK on the attached device or emulator
(ANDROID_SERIAL), which reaches the mocks here through adb reverse.
--device SPEC (tools/scripts/devices.py) runs it on a Switch, a Deck or an
RG552 instead, the mocks reached through the runner (on the LAN for a
Switch); --platform names the device's platform for the report.

Starts tools/scripts/mock_report_server.py (the report service's routes and
rules, read from server/report; its --self-test first) and tools/update_mock_server.py (the
release feed), then runs the game build with GDL_NETCHECK set to the mock
(src/game/netcheck.c): it sends a report, uploads saves for a one-off code
and redeems it, pushes, pulls, pairs and forgets a sync key, plays two
devices on one sync key (pairing, saves both ways, both changed, each choice
with its backup first), and checks the
feed, with the same calls as the start screen's pages. Needs no disc.

Passes when the game says PASS for each feature and the mocks logged each
request as valid: the report from this platform (--platform, by default
this machine's: windows, mac or linux) as version 1.0.0 (GDL_UPDATE_CURRENT,
so the feed's v99.0.0 is newer), each sync
request answered 200 (204 for the forget), and the feed asked. A build with
no HTTP fails at the first line ("http: FAILED").

Prints each feature's line, then PASS or every failure, and exits 0 or 1.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
NOWINDOW = {"creationflags": 0x08000000} if os.name == "nt" else {}
FEATURES = ("http", "report", "code", "key", "sync", "update")
# (method, path start, status) the mock must have logged, in this order.
WANT = (("POST", "/v1/report", 200), ("POST", "/v1/sync", 200), ("GET", "/v1/sync/", 200),
        ("PUT", "/v1/key/", 200), ("GET", "/v1/key/", 200), ("POST", "/v1/pair", 200),
        ("GET", "/v1/pair/", 200), ("DELETE", "/v1/key/", 204),
        # sync: two devices on one key.
        ("PUT", "/v1/key/", 200), ("POST", "/v1/pair", 200), ("GET", "/v1/pair/", 200), ("GET", "/v1/pair/", 404),
        ("GET", "/v1/key/", 200), ("DELETE", "/v1/key/", 204))


def this_platform():
    return "windows" if os.name == "nt" else "mac" if sys.platform == "darwin" else "linux"


def start(cmd, host="127.0.0.1"):
    """A mock on host (0.0.0.0: the LAN too, for a Switch); its process and
    URL as this machine reaches it."""
    p = subprocess.Popen(cmd + (["--host", host] if host != "127.0.0.1" else []), stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, text=True, **NOWINDOW)
    line = p.stdout.readline().split()
    if len(line) != 2 or line[0] != "listening":
        p.kill()
        raise SystemExit("netcheck: %s didn't start" % os.path.basename(cmd[1]))
    return p, "http://127.0.0.1:%s" % line[1]


def stop(p):
    try:
        p.stdin.close()
        p.wait(timeout=10)
    except Exception:
        p.kill()


def read_log(path):
    out = []
    try:
        with open(path, encoding="utf-8") as f:
            for line in f:
                try:
                    out.append(json.loads(line))
                except ValueError:
                    pass
    except OSError:
        pass
    return out


def run_here(a, rep_url, feed_url, user):
    """The game build on this machine: its output and exit code (None: hung)."""
    # As a release, 1.0.0 (or the build's own --version): the feed's v99.0.0
    # must read as newer.
    env = dict(os.environ, GDL_NETCHECK=rep_url, GDL_UPDATE_URL=feed_url + "/good/releases/latest",
               GDL_UPDATE_CURRENT=a.version or "1.0.0", GDL_USER_DIR=user, GDL_HEADLESS="1", SDL_AUDIODRIVER="dummy",
               GDL_LOG=os.path.join(a.work, "gdl.log"))
    if sys.platform == "darwin":
        env["SDL_VIDEODRIVER"] = "offscreen"
    for k in ("GDL_REPORT_URL", "GDL_SYNC_URL", "GDL_UPDATE_TOKEN", "GDL_FRAMES"):
        env.pop(k, None)
    try:
        p = subprocess.run([os.path.abspath(a.exe)], cwd=a.work, env=env, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, errors="replace", timeout=120, **NOWINDOW)
        return p.stdout, p.returncode
    except subprocess.TimeoutExpired:
        return "", None


def run_android(a, rep_url, feed_url):
    """The installed APK on the attached device or emulator (android.py
    run), which reaches the mocks through adb reverse at its own 127.0.0.1
    (the debug APK lets plain HTTP go there: android/app/src/debug). Its
    gdl.log comes back into --work; exit code 0 unless it hung (None)."""
    sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
    import android
    ports = [u.rsplit(":", 1)[1] for u in (rep_url, feed_url)]
    for port in ports:
        android.adb("reverse", "tcp:" + port, "tcp:" + port)
    try:
        cmd = [sys.executable, os.path.join(ROOT, "tools", "scripts", "android.py"), "run", "--out", a.work,
               "--timeout", "120", "--env", "GDL_NETCHECK=" + rep_url,
               "--env", "GDL_UPDATE_URL=" + feed_url + "/good/releases/latest",
               "--env", "GDL_UPDATE_CURRENT=" + (a.version or "1.0.0"),
               "--env", "GDL_START_SCREEN=0"]  # the start screen comes before the game's main there
        out = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout
    finally:
        for port in ports:
            android.adb("reverse", "--remove", "tcp:" + port, check=False)
    return "", None if "still running after" in out else 0


def run_device(a, rep_url, feed_url):
    """On a device runner (--device, tools/scripts/devices.py): the mocks
    reached through it (adb reverse, an ssh tunnel, or this machine's LAN
    address for a Switch); gdl.log back into --work."""
    import devices
    dev = devices.from_spec(a.device)
    urls = []
    for u in (rep_url, feed_url):
        port = int(u.rsplit(":", 1)[1])
        urls.append("http://%s:%d" % (dev.reach(port), port))
    try:
        rc = dev.run(a.work, None, 0, {"GDL_NETCHECK": urls[0], "GDL_UPDATE_URL": urls[1] + "/good/releases/latest",
                                       "GDL_UPDATE_CURRENT": a.version or "1.0.0", "GDL_START_SCREEN": "0",
                                       "GDL_FRAMES": None, "GDL_START_WAVE": None, "GDL_FIXED_CLOCK": None})
    finally:
        dev.close()
    return "", None if rc is None else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe")
    ap.add_argument("--android", action="store_true",
                    help="the APK on the attached emulator (ANDROID_SERIAL) instead; platform android")
    ap.add_argument("--device", help="on another device instead (tools/scripts/devices.py); --platform names it")
    ap.add_argument("--work", default=os.path.join(ROOT, "build", "netcheck"))
    ap.add_argument("--platform", help="the report's platform (any of a comma-separated list: a Steam Deck reports "
                    "steamdeck, another Linux machine linux)")
    ap.add_argument("--with", dest="with_files", action="append", default=[], metavar="FILE",
                    help="a file put in the game's folder first, which the report must carry (a desync dump: "
                         "tools/scripts/desync_check.py)")
    ap.add_argument("--version", help="a release build's own version, sent as is (default: 1.0.0 stands in, "
                                      "GDL_UPDATE_CURRENT)")
    a = ap.parse_args()
    want = a.version or "1.0.0"
    if not a.android and not a.exe and not a.device:
        ap.error("--exe, --android or --device")
    if a.device and not a.platform:
        ap.error("--device needs --platform (switch, linux, android: the report's platform)")
    a.platform = a.platform or ("android" if a.android else this_platform())
    # The mock first: it must refuse what the service refuses.
    st = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "scripts", "mock_report_server.py"),
                         "--self-test"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, **NOWINDOW)
    if st.returncode or "self-test: PASS" not in st.stdout:
        print("FAIL the report mock's self-test: " + st.stdout.strip())
        return 1
    shutil.rmtree(a.work, ignore_errors=True)
    user, assets = os.path.join(a.work, "user"), os.path.join(a.work, "assets")
    os.makedirs(user)
    os.makedirs(assets)
    for f in a.with_files:
        if a.android or a.device:
            ap.error("--with: this machine's game only")
        shutil.copy(f, user)
    with open(os.path.join(assets, "gdl-netcheck.txt"), "w") as f:
        f.write("a release asset for the netcheck feed\n")
    rlog, ulog = os.path.join(a.work, "report-mock.log"), os.path.join(a.work, "feed-mock.log")
    lan = "0.0.0.0" if (a.device or "").startswith("switch:") else "127.0.0.1"
    rep, rep_url = start([sys.executable, os.path.join(ROOT, "tools", "scripts", "mock_report_server.py"),
                          "--log", rlog], lan)
    feed, feed_url = start([sys.executable, os.path.join(ROOT, "tools", "update_mock_server.py"), "--assets", assets,
                            "--tag", "v99.0.0", "--log", ulog], lan)
    fails = []
    try:
        if a.device:
            out, rc = run_device(a, rep_url, feed_url)
        else:
            out, rc = run_android(a, rep_url, feed_url) if a.android else run_here(a, rep_url, feed_url, user)
        if rc is None:
            fails.append("the game hung")
    finally:
        stop(rep)
        stop(feed)
    try:
        with open(os.path.join(a.work, "gdl.log"), encoding="utf-8", errors="replace") as f:
            out += f.read()
    except OSError:
        pass
    lines = [l for l in out.splitlines() if l.startswith("gdl: netcheck: ")]
    for l in lines:
        print(l[len("gdl: "):])
    for feat in FEATURES:
        got = [l for l in lines if l.startswith("gdl: netcheck: %s: " % feat)]
        if not got:
            fails.append("%s: the game never tried it" % feat)
        elif ": ok" not in got[-1]:
            fails.append(got[-1][len("gdl: netcheck: "):])
        elif feat == "update" and "v99.0.0, newer than v%s" % want not in got[-1]:
            fails.append("update: the feed's v99.0.0 didn't read as newer than v%s" % want)
    if rc not in (0, None) and not fails:
        fails.append("the game exited %s" % rc)
    log = read_log(rlog)
    i = 0
    for method, path, status in WANT:
        while i < len(log) and not (log[i]["method"] == method and log[i]["path"].startswith(path)
                                    and (path.endswith("/") or log[i]["path"] == path)):
            i += 1
        if i == len(log):
            fails.append("the report mock never saw %s %s" % (method, path))
            break
        if log[i]["status"] != status:
            fails.append("the report mock answered %s %s with %s: %s" % (
                method, path, log[i]["status"], log[i].get("error", "")))
        elif path == "/v1/report" and (log[i]["report"]["platform"] not in a.platform.split(",") or
                                       log[i]["report"]["version"] != want):
            fails.append("the report said %s %s, not %s %s" % (log[i]["report"]["platform"],
                                                                  log[i]["report"]["version"], a.platform, want))
        elif path == "/v1/report":
            for f in a.with_files:
                if os.path.basename(f) not in log[i]["report"].get("files", []):
                    fails.append("the report didn't carry %s" % os.path.basename(f))
        i += 1
    if not any("/good/releases/latest" in json.dumps(r) for r in read_log(ulog)):
        fails.append("the feed mock was never asked")
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
