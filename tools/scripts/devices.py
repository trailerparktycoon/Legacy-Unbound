#!/usr/bin/env python3
"""Device runners for the game-side checks (docs/screen-tour.md, "Devices"):
the same runs the checks make on this machine, on another one, with the
same pad scripts, settings and checks, the run's files brought back here.

    --device android                 the attached emulator or device (adb; ANDROID_SERIAL)
    --device android:<serial>        that one: an RG552 over Wi-Fi is android:<ip>:5555
                                     (`adb connect` first, here)
    --device android-ext[:<serial>]  the same, the run files in the app's external files
                                     folder (a release APK: no run-as)
    --device ssh:<user@host>         a Steam Deck (or any Linux machine) over ssh: the
                                     game in GDL_SSH_GAME (default ~/gdl/gdl), the disc in
                                     GDL_SSH_DISC (default ~/legacy-unbound/disc), runs in
                                     ~/gdl-tour; GDL_SSH_KEY (-i) and GDL_SSH_OPTS (more
                                     ssh options) when the login needs them
    --device switch:<console>        a Switch through tools/hw/hw.py (its test profile, as
                                     test-1): files over sys-ftpd, the run through nxlink
    --device rg552 | odin2 | deck | switch
                                     the same, by the names in devices.env (below)

devices.env next to this script (git-ignored: the LAN's addresses and keys
never go in the repository; GDL_DEVICES_ENV names another) holds NAME=value
lines the environment doesn't already set: GDL_RG552 (an adb serial, e.g.
<ip>:5555; rg552 is android-ext:<it>), GDL_ODIN2 (an AYN Odin 2's, the
same way: <ip>:5555, or its USB serial), GDL_DECK (user@host; deck is
ssh:<it>), GDL_SWITCH_CONSOLE (hw.py's profile; switch is switch:<it>),
GDL_SSH_KEY, GDL_SSH_OPTS, GDL_SSH_DISC, GDL_SSH_GAME.

Every device run sets GDL_HD_TEXTURES=off (a device's own pack would change
the pictures) and GDL_SHOT_CELLS=1 (the window's pictures as the screen
tour's 80x60 cells, 14 KB: what a Switch's sys-ftpd brings back), turns the
device's screen on for the run and off after it, on a failure too (finish()
at the end of all a device's runs), and counts a crash after the clean stop
(the log or the device's crash report) as a failure.

A release check keeps its devices awake from start to end, reruns too:
`devices.py session start|end|status [SPEC ...]` (rc_check starts one per
--device and ends it once the check passed; see SESSIONS below). Inside a
session finish() only darkens the screen and never sleeps the device.

Each check (gamecheck.py, fighthash.py, screentour.py, screentour_long.py,
netcheck.py, dropin_check.py) takes --device SPEC and hands every run to
gamecheck.run_android, which runs it here through the device:

    install(staged)      the release under test (rc_check.py's staging folder)
                         onto the device: the APK, the Linux tarball, gdl.nro
    push(path)           a file the game reads (a pad or start-screen script):
                         the path the game reads it by
    run(d, pad, frames, settings, fetch)
                         the game with gamecheck.settings and these, the pad
                         script pushed first; gdl.log, each file a setting
                         names by a bare name, and fetch, back into d. 0 at
                         the frame limit, None when it hung, 1 otherwise
    reach(port)          the address the game uses for a port on this machine
                         (the mock services, a netplay host): adb reverse, an
                         ssh reverse tunnel, or this machine's LAN address
    address()            the device's LAN address, for a game it hosts (the
                         late join: joiners here go out to it, so this
                         machine's firewall needs no rule); None when this
                         machine can't reach it (an emulator)
    close()              undo reach's tunnels

--dry-run (GDL_DEVICE_DRY_RUN=1) prints every command and runs none, and
--self-test checks each runner's commands that way (ci.py's unit step). No
device is touched by either.
"""
import os
import re
import shlex
import socket
import subprocess
import sys
import time
import json

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
sys.path.insert(1, os.path.join(ROOT, "tools"))  # release.py's asset names

DRY = os.environ.get("GDL_DEVICE_DRY_RUN") == "1"
BARE = re.compile(r"^[\w.-]+\.(txt|log|dump|ppm)$")


def load_env(path=None):
    """devices.env's NAME=value lines into the environment, where it
    doesn't set them already (it wins)."""
    path = path or os.environ.get("GDL_DEVICES_ENV") or os.path.join(SCR, "devices.env")
    try:
        with open(path, encoding="utf-8") as f:
            for line in f:
                line = line.strip()
                if line and not line.startswith("#") and "=" in line:
                    k, v = line.split("=", 1)
                    os.environ.setdefault(k.strip(), v.strip())
    except OSError:
        pass


load_env()


def unmsys(value):
    """A path Git Bash on Windows rewrote on its way into a native program
    (an environment value starting with / becomes C:/Program Files/Git/...,
    unless MSYS2_ENV_CONV_EXCL names it): the remote path it was."""
    m = re.match(r"^[A-Za-z]:[/\\].*?[/\\]Git(?:[/\\]usr)?(/.*)$", value or "")
    return m.group(1).replace("\\", "/") if m and os.name == "nt" else value


def sh(cmd, dry_out="", **kw):
    """Run cmd (a list), or print it in a dry run: (returncode, output)."""
    if DRY:
        print("dry: " + " ".join(shlex.quote(c) for c in cmd))
        return 0, dry_out
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **kw)
    out = p.stdout if isinstance(p.stdout, bytes) else (p.stdout or "").encode()
    return p.returncode, out


def lan_address():
    """This machine's address on the LAN (the route out, no packet sent)."""
    if DRY:
        return "192.0.2.10"
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.0.2.1", 1))  # TEST-NET-1: the default route's way out
        return s.getsockname()[0]
    finally:
        s.close()


def host_address(name):
    """A host name or address as an IPv4 address (the game takes numbers)."""
    if DRY or re.match(r"^\d+\.\d+\.\d+\.\d+$", name):
        return name
    return socket.gethostbyname(name)


CRASHES = ("gdl: crash", "Fatal signal", "new crash report", "FATAL EXCEPTION")


def frame_limit(d, also=()):
    """0 when the run stopped at its frame limit and nothing crashed after
    (gdl.log, and the device's own reports in also: files in d), else 1."""
    try:
        with open(os.path.join(d, "gdl.log"), encoding="utf-8", errors="replace") as f:
            log = f.read()
    except OSError:
        return 1
    if "gdl: stop: frame limit" not in log:
        return 1
    after = log.split("gdl: stop: frame limit", 1)[1]
    for n in also:
        try:
            with open(os.path.join(d, n), encoding="utf-8", errors="replace") as f:
                after += f.read()
        except OSError:
            pass
    for c in CRASHES:
        if c in after:
            with open(os.path.join(d, "crash-after-stop.txt"), "w") as f:
                f.write("a crash after the clean stop: %r (gdl.log, %s)\n" % (c, ", ".join(also)))
            return 1
    return 0


def settings_for(pad, frames, extra, pad_path):
    """gamecheck.settings and extra (None: not set), with the pad script."""
    import gamecheck
    env = dict(gamecheck.settings(None, pad, frames), GDL_HD_TEXTURES="off", GDL_SHOT_CELLS="1",
               **(extra or {}))
    if pad_path:
        env["GDL_PAD_SCRIPT"] = pad_path
    return {k: v for k, v in env.items() if v is not None}


# ---- a session: the devices awake across a whole release check ----
#
# rc_check opens one per --device before its first run and ends it only
# when the whole check has passed. While it's open, a run's finish() only
# darkens the screen (Android: brightness 0 with `svc power stayon true`
# kept; Switch: sys-botbase screenOff; Deck: dpms off): nothing sleeps, so
# a rerun finds the device as the last run left it (an RG552 asleep drops
# adb over Wi-Fi, and nobody may be there to wake it). A failed check
# leaves it open for its rerun. `devices.py session end` ends it by hand;
# one untouched for SESSION_HOURS ends on the next devices.py use.
SESSIONS = os.environ.get("GDL_DEVICE_SESSIONS") or os.path.join(ROOT, "build", "device-sessions")
SESSION_HOURS = 12


def session_path(spec):
    return os.path.join(SESSIONS, re.sub(r"[^\w.-]", "_", spec) + ".json")


def session_read(spec):
    try:
        with open(session_path(spec), encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def session_write(spec, data):
    os.makedirs(SESSIONS, exist_ok=True)
    data = dict(data, spec=spec, touched=time.time())
    tmp = session_path(spec) + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=1)
    os.replace(tmp, session_path(spec))
    return data


def session_open(spec):
    return session_read(spec) is not None


def session_start(spec):
    """Opens spec's session, or keeps the open one (a rerun): what the
    device had before the first start (Android's stay-on setting and
    brightness) stays recorded, so the end puts that back."""
    old = session_read(spec)
    dev = from_spec(spec, expire=False)
    begun = dev.session_begin() or {}   # stay on, again on a rerun: it may have been changed between runs
    data = old or dict(begun, started=time.time())
    session_write(spec, data)
    print("devices: %s awake for this release check (session %s)" % (spec, "kept" if old else "started"))
    return data


def session_end(spec):
    """Ends spec's session: what the device had put back, then the screen
    off as after any run (an Android device asleep). False when none was
    open."""
    data = session_read(spec)
    if data is None:
        return False
    try:
        os.remove(session_path(spec))
    except OSError:
        pass
    dev = from_spec(spec, expire=False)
    dev.session_restore(data)
    dev.finish()
    print("devices: %s session ended" % spec)
    return True


def expire_sessions(now=None):
    """Ends every session untouched for SESSION_HOURS (a release check that
    was given up on); the specs ended."""
    now = time.time() if now is None else now
    ended = []
    if not os.path.isdir(SESSIONS):
        return ended
    for n in sorted(os.listdir(SESSIONS)):
        if not n.endswith(".json"):
            continue
        try:
            with open(os.path.join(SESSIONS, n), encoding="utf-8") as f:
                data = json.load(f)
        except (OSError, ValueError):
            continue
        if now - data.get("touched", 0) > SESSION_HOURS * 3600 and data.get("spec"):
            print("devices: %s's session is %d h old; ending it" % (data["spec"], (now - data["touched"]) / 3600))
            try:
                session_end(data["spec"])
            except SystemExit as e:
                print("devices: ending %s's session failed: %s" % (data["spec"], e))
            ended.append(data["spec"])
    return ended


class Android:
    """adb: the emulator, a phone or an RG552 (android.py run). Every adb
    call names the device (-s; android.py gets ANDROID_SERIAL in its own
    environment), so several devices run side by side."""
    kind = "android"

    def __init__(self, serial=None, ext=False):
        self.serial, self.ext, self.reversed = serial, ext, []
        self.env = dict(os.environ, **({"ANDROID_SERIAL": serial} if serial else {}))
        self.brightness = None
        self.stay_on = False  # svc power stayon, from the first screen() to finish()
        self.spec = None      # from_spec's: its session (session_open) keeps it awake
        if serial and ":" in serial:  # over Wi-Fi: adb connect first
            sh([self.adb_path(), "connect", serial])

    def emulator(self):
        return (self.serial or self.env.get("ANDROID_SERIAL", "")).startswith("emulator-")

    def on_usb(self):
        """A named device whose adb a sleep doesn't drop: on USB, not over
        Wi-Fi (<ip>:<port>) and not an emulator."""
        return bool(self.serial) and ":" not in self.serial and not self.emulator()

    def adb_path(self):
        if DRY:
            return "adb"
        import android
        return android.adb_path()

    def adb(self, *args, **kw):
        return sh([self.adb_path()] + (["-s", self.serial] if self.serial else []) + list(args), **kw)

    def android_py(self, *args):
        return sh([sys.executable, os.path.join(SCR, "android.py")] + list(args), env=self.env)

    def install(self, staged):
        """The staged APK installed over what is there (install -r: the
        app's data and saves kept; it needs the same signer), and the disc
        pushed (--sync: a device keeps the copy an earlier run pushed when
        it is this disc). Only an emulator is wiped first (android.py
        uninstall: a fresh install, the disc sent again in seconds), since a
        CI AVD may hold another signer's app; a real
        device (an RG552 with a player's saves) never is: a refused install
        stops here and says so. The settings the checks need: {}."""
        import release
        apk = os.path.join(staged, release.ANDROID_APK)
        self.screen(False)  # awake (stay on) through the disc's push too, dark
        if self.emulator():
            self.android_py("uninstall")
        rc, out = self.adb("install", "-r", apk)
        if rc:
            raise SystemExit("devices: the staged APK didn't install over the one on %s (another signer? it is "
                             "never uninstalled on a real device, which would wipe its saves): %s"
                             % (self.serial or "the device", out.decode(errors="replace")[-200:]))
        self.android_py("push-disc", "--sync")
        return {}

    def ext_dir(self):
        import android
        return android.EXT

    def push(self, path):
        self.adb("push", path, self.ext_dir() + "/")
        return self.ext_dir() + "/" + os.path.basename(path)

    def screen(self, on):
        """On: woken, at the brightness it had. Off: the backlight at 0,
        the device awake: sleep drops adb over Wi-Fi on an RG552 (Android
        9), so between runs it only goes dark; finish() puts it to sleep.
        Dark isn't enough on its own: the screen timeout still put the
        RG552 to sleep between two checks (the 0.9.8 release check), so
        from the first call it stays on (`svc power stayon true`) until
        finish()."""
        if self.emulator():
            return
        if not self.stay_on:
            self.adb("shell", "svc", "power", "stayon", "true")
            self.stay_on = True
        if on:
            data = session_read(self.spec) if self.brightness is None and self.spec else None
            if data and data.get("brightness"):
                self.brightness = data["brightness"]   # a run after one that left it dark
            if self.brightness is None:
                rc, out = self.adb("shell", "settings", "get", "system", "screen_brightness", dry_out=b"128")
                self.brightness = out.decode(errors="replace").strip() or "128"
            self.adb("shell", "input", "keyevent", "KEYCODE_WAKEUP")
            self.adb("shell", "settings", "put", "system", "screen_brightness", self.brightness)
        else:
            self.adb("shell", "settings", "put", "system", "screen_brightness", "0")

    def finish(self):
        """At the end of all this device's runs: the game closed, the
        brightness back, and the screen off for real (sleep). On an RG552
        that drops adb over Wi-Fi: the next run needs the device woken and
        `adb tcpip 5555` again (with it on USB)."""
        self.adb("shell", "am", "force-stop", "org.legacyunbound.game")
        if self.emulator():
            return
        if self.spec and session_open(self.spec):
            # In a release check's session: dark, awake (stay on kept), adb
            # still connected for the next run or a rerun.
            self.adb("shell", "settings", "put", "system", "screen_brightness", "0")
            return
        if self.brightness is not None:
            self.adb("shell", "settings", "put", "system", "screen_brightness", self.brightness)
        # Always, not only when this object set it: a check that ran on its
        # own (or died) left it on, and the screen would stay lit once woken.
        self.adb("shell", "svc", "power", "stayon", "false")
        self.stay_on = False
        self.adb("shell", "input", "keyevent", "KEYCODE_SLEEP")
        if self.serial and ":" in self.serial:
            print("devices: %s is asleep, its screen off; adb over Wi-Fi drops with it. Before its next run: wake "
                  "it and run `adb tcpip 5555` with it on USB." % self.serial)
            sh([self.adb_path(), "disconnect", self.serial])

    def session_begin(self):
        """A session's start: the stay-on setting and the brightness before
        it (session_restore puts them back), then stay on."""
        if self.emulator():
            return {}
        rc, on = self.adb("shell", "settings", "get", "global", "stay_on_while_plugged_in", dry_out=b"0")
        rc, light = self.adb("shell", "settings", "get", "system", "screen_brightness", dry_out=b"128")
        self.adb("shell", "svc", "power", "stayon", "true")
        self.stay_on = True
        on, light = on.decode(errors="replace").strip(), light.decode(errors="replace").strip()
        return {"stay_on_while_plugged_in": on if on.isdigit() else "0",
                "brightness": light if light.isdigit() and light != "0" else "128"}

    def session_restore(self, data):
        """A session's end, before finish(): the stay-on setting it had and
        its brightness."""
        if self.emulator():
            return
        self.adb("shell", "settings", "put", "global", "stay_on_while_plugged_in",
                 str(data.get("stay_on_while_plugged_in") or "0"))
        self.stay_on = False
        if data.get("brightness"):
            self.brightness = str(data["brightness"])

    def user_dir(self):
        """The runs' own user folder, never the app's: a real device (an
        RG552) keeps a player's saves in that."""
        import android
        return (self.ext_dir() if self.ext else "/data/data/%s/files" % android.PACKAGE) + "/tour-user"

    def fresh_saves(self):
        """The runs' user folder emptied (fresh_saves below)."""
        import android
        if self.ext:
            self.adb("shell", "rm", "-rf", self.user_dir())
        else:
            self.adb("shell", "run-as", android.PACKAGE, "rm", "-rf", "files/tour-user")

    def run(self, d, pad, frames, extra=None, fetch=()):
        cmd = ["run", "--out", d, "--timeout", "600"]
        env = settings_for(pad, frames, extra, None)
        env["GDL_USER_DIR"] = self.user_dir()
        if pad:
            cmd += ["--push", os.path.join(SCR, pad) if not os.path.isabs(pad) else pad,
                    "--env", "GDL_PAD_SCRIPT=$EXT/" + os.path.basename(pad)]
        for k, v in env.items():
            cmd += ["--env", "%s=%s" % (k, v)]
        for n in fetch:
            cmd += ["--fetch", n]
        if self.ext:
            cmd.append("--ext")
        self.screen(True)
        try:
            rc, out = self.android_py(*cmd)
        finally:
            self.screen(False)
        if not DRY:
            os.makedirs(d, exist_ok=True)
            with open(os.path.join(d, "android-run.txt"), "wb") as f:
                f.write(out)
            if b"still running after" in out:
                return None
        if DRY:
            return 0
        crash = self.app_crash(d)
        if crash:
            with open(os.path.join(d, "crash-after-stop.txt"), "w") as f:
                f.write("the game's process died: %s (logcat.txt)\n" % crash)
            return 1
        return frame_limit(d)

    @staticmethod
    def app_crash(d):
        """The game's own process dying by a signal in the run's logcat (its
        pid from "Start proc <pid>:org.legacyunbound.game"; other apps'
        crashes don't count): the line, or None."""
        try:
            with open(os.path.join(d, "logcat.txt"), encoding="utf-8", errors="replace") as f:
                text = f.read()
        except OSError:
            return None
        for pid in set(re.findall(r"Start proc (\d+):org\.legacyunbound\.game", text)):
            m = re.search(r"^.*(?:Fatal signal \d+.*pid %s\b|Process %s exited due to signal).*$" % (pid, pid), text,
                          re.M)
            if m:
                return m.group(0).strip()[:200]
        return None

    def address(self):
        """An adb-over-Wi-Fi device's address (serial <ip>:<port>); None for
        an emulator or USB, which a joiner here can't reach."""
        m = re.match(r"^(\d+\.\d+\.\d+\.\d+):\d+$", self.serial or "")
        return m.group(1) if m else None

    def reach(self, port):
        self.adb("reverse", "tcp:%d" % port, "tcp:%d" % port)
        self.reversed.append(port)
        return "127.0.0.1"

    def close(self):
        for port in self.reversed:
            self.adb("reverse", "--remove", "tcp:%d" % port)
        self.reversed = []


class Ssh:
    """A Linux machine over ssh (the Steam Deck): the game's folder there,
    runs in their own folder, files by scp."""
    kind = "ssh"

    def __init__(self, host):
        self.host = host
        self.game = unmsys(os.environ.get("GDL_SSH_GAME", "~/gdl/gdl"))
        self.disc = unmsys(os.environ.get("GDL_SSH_DISC", "~/legacy-unbound/disc"))
        self.root = unmsys(os.environ.get("GDL_SSH_ROOT", "~/gdl-tour"))
        # The login: a key (-i) and more options when the default ssh
        # setup doesn't reach the device (devices.env).
        self.opts = ["-o", "BatchMode=yes"] + shlex.split(os.environ.get("GDL_SSH_OPTS", ""))
        if os.environ.get("GDL_SSH_KEY"):
            self.opts += ["-i", os.path.expanduser(os.environ["GDL_SSH_KEY"])]
        # The game's window for the pictures: the Deck's own display
        # (Xwayland in either mode); none headless.
        self.display = os.environ.get("GDL_SSH_DISPLAY", ":0")
        self.tunnels = []

    def install(self, staged):
        """The staged Linux tarball unpacked in ~/gdl-rc/game there (never
        the player's own folder); GDL_SSH_GAME names its gdl for every run
        after, this process's and the checks it starts."""
        import release
        tar = os.path.join(staged, release.LINUX_ASSET)
        sh(["scp", "-q"] + self.opts + [tar, "%s:%s" % (self.host, "~/gdl-rc.tar.gz")])
        # A fresh run folder for the release's runs: an earlier tour's saves
        # in its user folder would show in this one's save slots.
        rc, out = self.ssh("rm -rf " + self.root + "/run ~/gdl-rc && mkdir -p ~/gdl-rc/game "
                           "&& tar xzf ~/gdl-rc.tar.gz -C ~/gdl-rc/game "
                           "&& rm ~/gdl-rc.tar.gz && find ~/gdl-rc/game -maxdepth 2 -name gdl -type f",
                           dry_out=b"/srv/test/gdl-rc/game/legacy-unbound/gdl\n")
        found = out.decode(errors="replace").strip().splitlines()
        if rc or not found:
            raise SystemExit("devices: the Linux tarball didn't unpack on %s: %s" % (self.host, out[-200:]))
        self.game = found[0]
        return {"GDL_SSH_GAME": found[0]}

    def fresh_saves(self):
        """The runs' user folder emptied (fresh_saves below): only the
        tour's run folder, never the player's own."""
        self.ssh("rm -rf %s/run/user" % self.root)

    def ssh(self, command, **kw):
        return sh(["ssh"] + self.opts + [self.host, command], **kw)

    def push(self, path):
        remote = "%s/%s" % (self.root, os.path.basename(path))
        self.ssh("mkdir -p %s" % self.root)
        sh(["scp", "-q"] + self.opts + [path, "%s:%s" % (self.host, remote)])
        return remote

    # The desktop session's login for a command over ssh, which has none:
    # its runtime folder, its Wayland socket and Xwayland's cookie (KDE
    # names the cookie /run/user/<uid>/xauth_<random> per login), or X
    # refuses DISPLAY ("Authorization required") and kscreen-doctor
    # finds no compositor.
    SESSION = ('export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}" '
               'WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-wayland-0}"; '
               'export XAUTHORITY="${XAUTHORITY:-$(ls "$XDG_RUNTIME_DIR"/xauth_* 2>/dev/null | head -n 1)}"; ')

    def screen(self, on):
        """The panel's power: on for a run's pictures (a swap blocks with
        it off), off after. SteamOS has no xset: Desktop Mode's KWin takes
        kscreen-doctor --dpms; xset where a desktop has it. Under gamescope
        (Game Mode) neither may reach the panel; then the run still passes
        and the screen stays as Steam keeps it."""
        if self.display:
            state = "on" if on else "off"
            self.ssh("%skscreen-doctor --dpms %s >/dev/null 2>&1 || DISPLAY=%s xset dpms force %s 2>/dev/null "
                     "|| true" % (self.SESSION, state, self.display, state))

    def finish(self):
        self.screen(False)

    # A session (session_start) changes nothing here: finish() only turns
    # the screen off (dpms off), which never sleeps the device.
    def session_begin(self):
        return {}

    def session_restore(self, data):
        pass

    def run(self, d, pad, frames, extra=None, fetch=()):
        os.makedirs(d, exist_ok=True)
        work = "%s/run" % self.root
        pad_path = self.push(os.path.join(SCR, pad) if pad and not os.path.isabs(pad) else pad) if pad else None
        env = settings_for(pad, frames, extra, pad_path)
        env.pop("SDL_VIDEODRIVER", None)
        env.update(GDL_DISC_DIR=self.disc, GDL_USER_DIR=work + "/user", GDL_LOG=work + "/gdl.log")
        if self.display:
            env["DISPLAY"] = self.display
        names = {"gdl.log"} | set(fetch) | {v for v in env.values() if BARE.match(v)}
        # ~ only expands unquoted: the paths that start with it stay bare.
        assign = " ".join("%s=%s" % (k, v if v.startswith("~/") else shlex.quote(v)) for k, v in env.items())
        # The last run's files go, its user folder stays: the save run's
        # saves are what the start screen's Saves pages show after it.
        clear = " ".join(shlex.quote(n) for n in sorted(names | {"crash-*.txt"}) if "/" not in n)
        self.screen(True)
        try:
            rc, out = self.ssh("%smkdir -p %s/user && cd %s && rm -f %s && timeout 600 env %s %s" % (
                self.SESSION if self.display else "", work, work, clear, assign, self.game))
        finally:
            self.screen(False)
        if not DRY:
            with open(os.path.join(d, "ssh-run.txt"), "wb") as f:
                f.write(out)
        for n in sorted(names):
            sh(["scp", "-q"] + self.opts + ["%s:%s/%s" % (self.host, work, n), os.path.join(d, n)])
        if rc == 124:
            return None
        return 0 if DRY else frame_limit(d, ("ssh-run.txt",))

    def address(self):
        """The device's LAN address, for a game hosted there (UDP: the
        joiners here go out to it, which no firewall here stops)."""
        return host_address(self.host.split("@")[-1])

    def reach(self, port):
        if DRY:
            print("dry: ssh -N -R %d:127.0.0.1:%d %s" % (port, port, self.host))
        else:
            self.tunnels.append(subprocess.Popen(["ssh"] + self.opts + ["-N", "-R", "%d:127.0.0.1:%d" % (port, port),
                                                                     self.host]))
            time.sleep(2)
        return "127.0.0.1"

    def close(self):
        for t in self.tunnels:
            t.terminate()
        self.tunnels = []


class Switch:
    """A test Switch through tools/hw/hw.py (its profile: --console). The
    run's settings go in sdmc:/switch/gdl/env.txt (the one there is kept
    and put back), its files in sdmc:/switch/gdl/tour/; the run itself is
    hw.py's settle, takeover and launch (nxlink), ending at the frame limit
    (exit-state.txt). Only sdmc:/switch/gdl/ is written, as hw.py allows."""
    kind = "switch"
    REMOTE = "/switch/gdl"
    TOUR = "/switch/gdl/tour"

    def __init__(self, console):
        self.console = console
        self.hw = os.path.join(ROOT, "tools", "hw", "hw.py")

    def install(self, staged):
        """The staged gdl.nro as hw.py's launch sends it (its sd/gdl.nro, to
        sdmc:/switch/gdl/gdl.nro through nxlink): the test console's own
        copy is replaced, as every hw.py run does."""
        import shutil
        sys.path.insert(0, os.path.dirname(self.hw))
        if DRY:
            print("dry: copy %s -> hw.py's sd/gdl.nro" % os.path.join(staged, "gdl.nro"))
            return
        import hw
        os.makedirs(hw.SD, exist_ok=True)
        shutil.copy(os.path.join(staged, "gdl.nro"), os.path.join(hw.SD, "gdl.nro"))
        return {}

    def ftp(self):
        """hw.py's Ftp (put and get by path, retries) for this console."""
        sys.path.insert(0, os.path.dirname(self.hw))
        import hw
        cfg = hw.settings(self.console, quiet=True)
        return hw.Ftp(cfg), cfg

    @staticmethod
    def done(f):
        if f.ftp:
            try:
                f.ftp.quit()
            except Exception:
                f.ftp.close()

    def hwcmd(self, *args, **kw):
        return sh([sys.executable, self.hw, "--console", self.console] + list(args), **kw)

    def put(self, path, remote):
        if DRY:
            print("dry: ftp put %s -> sdmc:%s" % (path, remote))
            return
        f, _ = self.ftp()
        try:
            f.mkdirs(self.TOUR)
            f.put(path, remote)
        finally:
            self.done(f)

    def push(self, path):
        remote = "%s/%s" % (self.TOUR, os.path.basename(path))
        self.put(path, remote)
        return "sdmc:" + remote

    def run(self, d, pad, frames, extra=None, fetch=()):
        os.makedirs(d, exist_ok=True)
        pad_path = self.push(os.path.join(SCR, pad) if pad and not os.path.isabs(pad) else pad) if pad else None
        env = settings_for(pad, frames, extra, pad_path)
        for k in ("SDL_VIDEODRIVER", "SDL_AUDIODRIVER", "GDL_HEADLESS"):  # a console draws on its screen
            env.pop(k, None)
        names = {"gdl.log"} | set(fetch)
        tour = "sdmc:" + self.TOUR
        for k, v in list(env.items()):
            if BARE.match(v):
                names.add(v)
                env[k] = tour + "/" + v
        env.update(GDL_USER_DIR=tour + "/user", GDL_SHOT_DIR=tour, GDL_LOG=tour + "/gdl.log")
        lines = ["GDL_USER_DIR=" + env.pop("GDL_USER_DIR")] + ["%s=%s" % kv for kv in sorted(env.items())]
        envtxt = os.path.join(d, "env.txt")
        with open(envtxt, "w") as f:
            f.write("# the screen tour's run (tools/scripts/devices.py); put back after\n" + "\n".join(lines) + "\n")
        kept = self.swap_env(envtxt)
        out = b""
        try:
            self.hwcmd("settle")
            self.hwcmd("takeover")  # the screen on (hw.py)
            # The last run's exit-state.txt would end this one at once.
            self.delete(self.REMOTE + "/exit-state.txt")
            rc, out = self.hwcmd("launch", *self.launch_args(), "--secs", str(max(120, frames // 20)))
        finally:
            # HOME, nothing running, the screen off (hw.py settle): sys-ftpd
            # stalls while Sphaira is up, and answers at once after.
            self.hwcmd("settle")
            self.restore_env(kept)
        if not DRY:
            with open(os.path.join(d, "hw-launch.txt"), "wb") as f:
                f.write(out)
        self.fetch(d, names)
        self.nxlink_log(d, out)
        if not DRY and b"stopped after" in out and b"timeout" in out.split(b"stopped after")[-1]:
            return None
        return 0 if DRY else frame_limit(d, ("hw-launch.txt",))

    def fresh_saves(self):
        """The runs' user folder, sdmc:/switch/gdl/tour/user, emptied
        (fresh_saves below). Nothing outside the tour's folder: never the
        console's own saves, never sdmc:/switch/gdlrc/."""
        user = self.TOUR + "/user"
        if DRY:
            print("dry: ftp rmtree sdmc:%s" % user)
            return
        f, _ = self.ftp()
        try:
            self.rmtree(f, user)
        finally:
            self.done(f)

    def rmtree(self, f, path):
        import ftplib
        if not path.startswith(self.TOUR + "/"):
            raise SystemExit("devices: refused to delete %s, outside %s" % (path, self.TOUR))
        for n in f.listdir(path):
            name = n if n.startswith("/") else path + "/" + n
            base = name.rstrip("/").rsplit("/", 1)[-1]
            if base in (".", "..") or name.rstrip("/") == path:
                continue
            try:
                f.do("CWD " + name, lambda x: x.cwd(name))
                self.rmtree(f, name)
            except ftplib.error_perm:
                f.delete(name)
        try:
            f.do("RMD " + path, lambda x: x.rmd(path))
        except ftplib.error_perm:
            pass

    @staticmethod
    def nxlink_log(d, out):
        """A game started through nxlink logs there, not to GDL_LOG: hw.py's
        copy of that log (its launch says "log in <path>") is the run's
        gdl.log, which the checks read (the frame limit, netcheck's lines)."""
        if DRY or os.path.exists(os.path.join(d, "gdl.log")):
            return
        m = re.search(rb"log in (.+?nxlink\.log)", out)
        if m and os.path.exists(m.group(1).decode(errors="replace").strip()):
            import shutil
            shutil.copy(m.group(1).decode(errors="replace").strip(), os.path.join(d, "gdl.log"))

    @staticmethod
    def launch_args():
        """hw.py launch's own options: --sphaira (the test consoles' launcher;
        GDL_SWITCH_LAUNCH says otherwise, "" for hbmenu)."""
        return shlex.split(os.environ.get("GDL_SWITCH_LAUNCH", "--sphaira"))

    def delete(self, remote):
        if DRY:
            print("dry: ftp delete sdmc:%s" % remote)
            return
        f, _ = self.ftp()
        try:
            f.delete(remote)
        finally:
            self.done(f)

    def finish(self):
        self.hwcmd("settle")  # HOME and the screen off

    # A session (session_start) changes nothing here: finish() only turns
    # the screen off (sys-botbase screenOff), which never sleeps the device.
    def session_begin(self):
        return {}

    def session_restore(self, data):
        pass

    def swap_env(self, envtxt):
        """env.txt in place of the console's own; where the old one is kept
        here (or None: there was none)."""
        if DRY:
            print("dry: ftp get sdmc:%s/env.txt (kept); put %s" % (self.REMOTE, envtxt))
            return None
        kept = envtxt + ".console"
        f, _ = self.ftp()
        try:
            old = kept if f.get(self.REMOTE + "/env.txt", kept) else None
            f.put(envtxt, self.REMOTE + "/env.txt")
        finally:
            self.done(f)
        return old

    def restore_env(self, old):
        if DRY:
            print("dry: ftp put back sdmc:%s/env.txt" % self.REMOTE)
            return
        f, _ = self.ftp()
        try:
            if old is None:
                f.delete(self.REMOTE + "/env.txt")
            else:
                f.put(old, self.REMOTE + "/env.txt")
        finally:
            self.done(f)

    def fetch(self, d, names):
        if DRY:
            for n in sorted(names):
                print("dry: ftp get sdmc:%s/%s" % (self.TOUR, n))
            return
        # One file at a time, each with its own connection and tries:
        # sys-ftpd drops a transfer now and then (WinError 10054 on the PC).
        for n in sorted(names):
            for attempt in range(4):
                f, _ = self.ftp()
                try:
                    if f.get("%s/%s" % (self.TOUR, n), os.path.join(d, n)):
                        break
                    break  # not there: the game didn't write it
                except (OSError, EOFError, SystemExit) as e:
                    print("devices: %s: getting %s failed (%s), try %d of 4" % (self.console, n, e, attempt + 1))
                    time.sleep(3 * (attempt + 1))
                finally:
                    try:
                        self.done(f)
                    except Exception:
                        pass

    def address(self):
        cfg = {} if DRY else self.ftp()[1]
        return cfg.get("SWITCH_IP", "192.0.2.9")

    def reach(self, port):
        return lan_address()

    def close(self):
        pass


def from_spec(spec, expire=True):
    """A runner for --device SPEC (see the module's doc). Sessions left
    open past SESSION_HOURS end first (expire_sessions)."""
    if expire:
        expire_sessions()
    dev = make_device(spec)
    dev.spec = spec
    return dev


def make_device(spec):
    named = {"rg552": ("GDL_RG552", "android-ext:"), "odin2": ("GDL_ODIN2", "android-ext:"),
             "deck": ("GDL_DECK", "ssh:"), "switch": ("GDL_SWITCH_CONSOLE", "switch:")}
    if spec in named:
        var, kind = named[spec]
        if not os.environ.get(var):
            raise SystemExit("devices: %s needs %s in devices.env (%s)" % (spec, var, os.path.join(SCR, "devices.env")))
        spec = kind + os.environ[var]
    kind, _, rest = spec.partition(":")
    if kind == "android":
        return Android(rest or None)
    if kind == "android-ext":
        return Android(rest or None, ext=True)
    if kind == "ssh" and rest:
        return Ssh(rest)
    if kind == "switch" and rest:
        return Switch(rest)
    raise SystemExit("devices: no device %r (android[:serial], android-ext[:serial], ssh:<host>, switch:<console>)"
                     % spec)


def use(spec):
    """Every run of gamecheck.run_android on this device from now on. A
    device on USB sleeps when the check exits, a failure too: adb stays
    connected, and rc_check's session keeps it awake between its checks.
    Over Wi-Fi it is only dark until finish(): sleep can drop adb."""
    import atexit
    import gamecheck
    dev = gamecheck.DEVICE = from_spec(spec)
    if dev.kind == "android" and dev.on_usb() and not getattr(dev, "at_exit", False):
        dev.at_exit = True
        atexit.register(dev.finish)
        import signal
        if signal.getsignal(signal.SIGTERM) == signal.SIG_DFL:  # stopped from outside: exit, so atexit runs
            signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    return dev


def self_test():
    """Each runner's commands, dry: nothing runs, no device is touched."""
    global DRY
    import contextlib
    import io
    import tempfile
    DRY = True
    fails = []
    d = tempfile.mkdtemp(prefix="gdl-devices-")

    def dry(f):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = f()
        return rc, buf.getvalue()

    rc, out = dry(lambda: from_spec("android:192.0.2.7:5555").run(d, "gamecheck_idle_pad.txt", 100,
                                                                   {"GDL_SCREENLOG": "screen.txt"},
                                                                   ["window-5.ppm"]))
    # A Windows path is quoted in the dry lines: 'C:/.../android.py' run.
    out = out.replace("android.py' ", "android.py ")
    for want in ("adb connect 192.0.2.7:5555", "android.py run", "--push", "GDL_PAD_SCRIPT=$EXT/gamecheck_idle_pad.txt",
                 "GDL_SCREENLOG=screen.txt", "--fetch window-5.ppm", "GDL_HD_TEXTURES=off", "GDL_SHOT_CELLS=1",
                 "adb -s 192.0.2.7:5555 shell input keyevent KEYCODE_WAKEUP",
                 "adb -s 192.0.2.7:5555 shell settings put system screen_brightness 0"):
        if want not in out:
            fails.append("android: no %r in %s" % (want, out))
    if "--ext" in out:
        fails.append("android: --ext without android-ext")
    if "GDL_USER_DIR=/data/data/org.legacyunbound.game/files/tour-user" not in out:
        fails.append("android: the runs' user folder isn't the tour's own: %s" % out)
    rc, out = dry(lambda: from_spec("android:192.0.2.7:5555").fresh_saves())
    if "run-as org.legacyunbound.game rm -rf files/tour-user" not in out or out.count("rm ") != 1:
        fails.append("android: fresh saves: %s" % out)
    rc, out = dry(lambda: from_spec("android-ext").fresh_saves())
    if "rm -rf /storage/emulated/0/Android/data/org.legacyunbound.game/files/tour-user" not in out:
        fails.append("android-ext: fresh saves: %s" % out)
    rc, out = dry(lambda: from_spec("ssh:deck@192.0.2.8").fresh_saves())
    if "rm -rf ~/gdl-tour/run/user" not in out:
        fails.append("ssh: fresh saves: %s" % out)
    rc, out = dry(lambda: from_spec("android-ext").run(d, None, 100, {"GDL_START_WAVE": None}))
    if "--ext" not in out or "GDL_START_WAVE" in out:
        fails.append("android-ext: %s" % out)
    rc, out = dry(lambda: from_spec("ssh:deck@192.0.2.8").run(d, "gamecheck_idle_pad.txt", 100,
                                                              {"GDL_SCREENLOG": "screen.txt", "GDL_SHOT_WINDOW": "5"},
                                                              ["window-5.ppm"]))
    for want in ("scp -q", "deck@192.0.2.8:~/gdl-tour/gamecheck_idle_pad.txt", "GDL_PAD_SCRIPT=~/gdl-tour/",
                 "GDL_DISC_DIR=~/legacy-unbound/disc", "DISPLAY=:0", "timeout 600 env", "~/gdl/gdl",
                 "xset dpms force on", "xset dpms force off", "kscreen-doctor --dpms on",
                 "kscreen-doctor --dpms off", "XAUTHORITY=", "mkdir -p ~/gdl-tour/run/user",
                 "deck@192.0.2.8:~/gdl-tour/run/screen.txt", "deck@192.0.2.8:~/gdl-tour/run/window-5.ppm"):
        if want not in out:
            fails.append("ssh: no %r in %s" % (want, out))
    if "SDL_VIDEODRIVER" in out:
        fails.append("ssh: a video driver forced")
    if "rm -rf ~/gdl-tour/run" in out:
        fails.append("ssh: the run folder wiped (the save run's saves would go)")
    os.environ.update(GDL_SSH_KEY="~/.ssh/test_key", GDL_SSH_OPTS="-o ConnectTimeout=5")
    rc, out = dry(lambda: from_spec("ssh:deck@192.0.2.8").push("/tmp/x.txt"))
    os.environ.pop("GDL_SSH_KEY")
    os.environ.pop("GDL_SSH_OPTS")
    if "-o ConnectTimeout=5" not in out or "-i " + shlex.quote(os.path.expanduser("~/.ssh/test_key")) not in out:
        fails.append("ssh: the key or options not used: %s" % out)
    rc, out = dry(lambda: from_spec("switch:test-1").run(d, "gamecheck_idle_pad.txt", 100,
                                                         {"GDL_SCREENLOG": "screen.txt"}, ["window-5.ppm"]))
    for want in ("ftp put", "sdmc:/switch/gdl/tour/gamecheck_idle_pad.txt", "env.txt (kept)",
                 "--console test-1 settle", "--console test-1 takeover", "--console test-1 launch --sphaira",
                 "ftp delete sdmc:/switch/gdl/exit-state.txt",
                 "put back sdmc:/switch/gdl/env.txt", "ftp get sdmc:/switch/gdl/tour/screen.txt",
                 "ftp get sdmc:/switch/gdl/tour/window-5.ppm"):
        if want not in out:
            fails.append("switch: no %r in %s" % (want, out))
    with open(os.path.join(d, "env.txt")) as f:
        env = f.read().splitlines()
    first = [l for l in env if not l.startswith("#")][0]
    if not first.startswith("GDL_USER_DIR=sdmc:/switch/gdl/tour/user"):
        fails.append("switch: env.txt doesn't start with its own GDL_USER_DIR: %s" % first)
    if out.index("ftp get sdmc:/switch/gdl/tour/screen.txt") < out.rindex("--console test-1 settle"):
        fails.append("switch: files fetched before the settle (sys-ftpd stalls under Sphaira)")
    for want in ("GDL_SCREENLOG=sdmc:/switch/gdl/tour/screen.txt", "GDL_SHOT_DIR=sdmc:/switch/gdl/tour",
                 "GDL_HD_TEXTURES=off", "GDL_SHOT_CELLS=1",
                 "GDL_PAD_SCRIPT=sdmc:/switch/gdl/tour/gamecheck_idle_pad.txt", "GDL_FIXED_CLOCK=1",
                 "GDL_SCALE=1", "GDL_ANISOTROPY=1", "GDL_MSAA=0"):  # the headless look, with no headless
        if want not in env:
            fails.append("switch: env.txt has no %s" % want)
    if any(l.startswith(("GDL_HEADLESS", "SDL_")) for l in env):
        fails.append("switch: env.txt keeps a desktop setting: %s" % env)
    rc, out = dry(lambda: [from_spec(x).install("/staged") for x in ("android:192.0.2.7:5555", "ssh:deck@192.0.2.8",
                                                                      "switch:test-1")])
    if "uninstall" in out:
        fails.append("install: a real device uninstalled (its saves would be gone): %s" % out)
    rc2, out2 = dry(lambda: from_spec("android-ext:emulator-5588").install("/staged"))
    if "android.py uninstall" not in out2.replace("android.py' ", "android.py "):
        fails.append("install: the emulator not wiped first: %s" % out2)
    # The staged files as this system joins and quotes them ('/staged\x' on Windows).
    out = out.replace("android.py' ", "android.py ")
    staged = lambda n: shlex.quote(os.path.join("/staged", n))
    for want in ("adb -s 192.0.2.7:5555 install -r " + staged("legacy-unbound-android-arm64.apk"),
                 "android.py push-disc --sync",
                 staged("legacy-unbound-linux-x86_64.tar.gz") + " 'deck@192.0.2.8:~/gdl-rc.tar.gz'", "tar xzf",
                 os.path.join("/staged", "gdl.nro") + " -> hw.py's sd/gdl.nro"):
        if want not in out:
            fails.append("install: no %r in %s" % (want, out))
    got = from_spec("ssh:deck@192.0.2.8")
    with contextlib.redirect_stdout(io.StringIO()):
        named = got.install("/staged")
    if named != {"GDL_SSH_GAME": "/srv/test/gdl-rc/game/legacy-unbound/gdl"} or "GDL_SSH_GAME" in os.environ:
        fails.append("install: the Deck's game not named for the runs after, or set for every device: %s" % named)
    rc, out = dry(lambda: (from_spec("ssh:deck@192.0.2.8").reach(4000), from_spec("android").reach(4001)))
    if "ssh -N -R 4000:127.0.0.1:4000 deck@192.0.2.8" not in out or "reverse tcp:4001 tcp:4001" not in out:
        fails.append("reach: %s" % out)
    if from_spec("switch:test-1").reach(4002) != "192.0.2.10":
        fails.append("reach: the Switch doesn't get this machine's LAN address")
    # A crash after the clean stop fails the run; a clean stop passes.
    d3 = tempfile.mkdtemp(prefix="gdl-devices-")
    with open(os.path.join(d3, "gdl.log"), "w") as f:
        f.write("gdl: stop: frame limit (100 frames, GDL_FRAMES)\n")
    if frame_limit(d3) != 0:
        fails.append("frame_limit: a clean stop failed")
    with open(os.path.join(d3, "hw-launch.txt"), "w") as f:
        f.write("launch: stopped after 40 s: new crash report\n")
    if frame_limit(d3, ("hw-launch.txt",)) != 1:
        fails.append("frame_limit: a crash report after the stop passed")
    with open(os.path.join(d3, "logcat.txt"), "w") as f:
        f.write("I ActivityManager: Start proc 5112:org.legacyunbound.game/u0a209 for x\n"
                "F libc    : Fatal signal 6 (SIGABRT), code -1 in tid 5131 (SDLThread), pid 5112 (SDLActivity)\n")
    if not Android.app_crash(d3):
        fails.append("android: the game's crash in logcat not seen")
    with open(os.path.join(d3, "logcat.txt"), "w") as f:
        f.write("I ActivityManager: Start proc 5112:org.legacyunbound.game/u0a209 for x\n"
                "F libc    : Fatal signal 6 (SIGABRT), code -1 in tid 77 (other), pid 6000 (com.other.app)\n")
    if Android.app_crash(d3):
        fails.append("android: another app's crash counted as the game's")
    # Git Bash's rewriting of a /path on its way into Windows' Python.
    if os.name == "nt" and unmsys("C:/Program Files/Git/srv/test/gdl") != "/srv/test/gdl":
        fails.append("unmsys: %s" % unmsys("C:/Program Files/Git/srv/test/gdl"))
    if unmsys("~/gdl/gdl") != "~/gdl/gdl":
        fails.append("unmsys changed a path it shouldn't")
    # The address a game hosted on the device is joined at.
    if from_spec("ssh:deck@192.0.2.8").address() != "192.0.2.8" or from_spec("android:192.0.2.7:5555").address() \
            != "192.0.2.7" or from_spec("android:emulator-5554").address() is not None:
        fails.append("address: a device's LAN address not read from its spec")
    # The names devices.env gives.
    os.environ.update(GDL_RG552="192.0.2.7:5555", GDL_ODIN2="0a1b2c3d", GDL_DECK="deck@192.0.2.8",
                      GDL_SWITCH_CONSOLE="test-1")
    with contextlib.redirect_stdout(io.StringIO()):
        named = [from_spec(n) for n in ("rg552", "deck", "switch", "odin2")]
    for k in ("GDL_RG552", "GDL_ODIN2", "GDL_DECK", "GDL_SWITCH_CONSOLE"):
        os.environ.pop(k)
    if not (named[0].kind == "android" and named[0].ext and named[0].serial == "192.0.2.7:5555" and
            named[1].host == "deck@192.0.2.8" and named[2].console == "test-1" and
            named[3].ext and named[3].serial == "0a1b2c3d" and named[3].address() is None):
        fails.append("names: rg552, odin2, deck and switch not read from devices.env's settings")

    fails += session_self_test(d, dry)

    # The Switch's files against a stand-in for hw.py's Ftp, not dry: the
    # console's env.txt is swapped for the run's and put back after.
    import types
    DRY = False
    store = {"/switch/gdl/env.txt": b"GDL_USER_DIR=sdmc:/switch/gdl/user\n"}

    class FakeFtp:
        def __init__(self, cfg):
            self.ftp = None

        def mkdirs(self, path):
            pass

        def put(self, local, remote):
            with open(local, "rb") as fh:
                store[remote] = fh.read()

        def get(self, remote, local):
            if remote not in store:
                return False
            with open(local, "wb") as fh:
                fh.write(store[remote])
            return True

        def delete(self, remote):
            store.pop(remote, None)

        def listdir(self, path):
            kids = {k[len(path) + 1:].split("/")[0] for k in store if k.startswith(path + "/")}
            return [path + "/" + k for k in sorted(kids)]

        def do(self, what, fn):
            return fn(self)

        def cwd(self, path):
            if not any(k.startswith(path + "/") for k in store):
                raise ftplib.error_perm("550 not a folder")

        def rmd(self, path):
            removed.append(path)

    import ftplib
    removed = []
    hw = types.ModuleType("hw")
    hw.Ftp, hw.settings = FakeFtp, lambda console, quiet=False: {}
    real_hw, sys.modules["hw"] = sys.modules.get("hw"), hw
    seen = []

    def launch(*args, **kw):
        seen.append(args[0])
        if args[0] == "launch":
            seen.append(store["/switch/gdl/env.txt"].startswith(b"# the screen tour"))
            store["/switch/gdl/tour/gdl.log"] = b"gdl: stop: frame limit (100 frames, GDL_FRAMES)\n"
            store["/switch/gdl/tour/screen.txt"] = b"frame 1 screen 0x0\n"
        return 0, b"launch: stopped after 40 s: exit-state.txt written (clean exit)"
    try:
        sw = Switch("test-1")
        sw.hwcmd = launch
        d2 = tempfile.mkdtemp(prefix="gdl-devices-")
        rc = sw.run(d2, "gamecheck_idle_pad.txt", 100, {"GDL_SCREENLOG": "screen.txt"})
        if rc != 0 or seen != ["settle", "takeover", "launch", True, "settle"]:
            fails.append("switch: the run went %s (rc %s)" % (seen, rc))
        if not os.path.exists(os.path.join(d2, "screen.txt")):
            fails.append("switch: screen.txt not brought back")
        if store["/switch/gdl/env.txt"] != b"GDL_USER_DIR=sdmc:/switch/gdl/user\n":
            fails.append("switch: the console's env.txt not put back: %r" % store["/switch/gdl/env.txt"])
        # Fresh saves: the tour's user folder goes, nothing else.
        kept = ["/switch/gdl/user/slot0.sav", "/switch/gdlrc/user/slot0.sav", "/switch/gdl/tour/gdl.log"]
        for k in kept + ["/switch/gdl/tour/user/gdl.ini", "/switch/gdl/tour/user/saves/slot0.sav"]:
            store[k] = b"x"
        sw.fresh_saves()
        left = [k for k in store if k.startswith("/switch/gdl/tour/user/")]
        if left or any(k not in store for k in kept) or removed != ["/switch/gdl/tour/user/saves",
                                                                    "/switch/gdl/tour/user"]:
            fails.append("switch: fresh saves left %s, kept %s, removed folders %s"
                         % (left, [k for k in kept if k in store], removed))
        try:
            sw.rmtree(FakeFtp({}), "/switch/gdlrc/user")
            fails.append("switch: rmtree outside the tour's folder not refused")
        except SystemExit:
            pass
    finally:
        if real_hw is None:
            sys.modules.pop("hw", None)
        else:
            sys.modules["hw"] = real_hw
    for f in fails:
        print("FAIL " + f)
    print("devices self-test: " + ("FAIL" if fails else "PASS"))
    return 1 if fails else 0


def session_self_test(d, dry):
    """Sessions, dry: a run's finish() inside one only darkens an Android
    device (no KEYCODE_SLEEP, stay on kept, adb kept), outside one it
    sleeps as before; a rerun's start keeps the first start's values; the
    end puts them back and sleeps; a stale one ends on the next from_spec;
    the Switch's and the Deck's finish() is the same either way."""
    global SESSIONS
    fails = []
    was = SESSIONS
    SESSIONS = os.path.join(d, "sessions")
    rg = "android-ext:192.0.2.9:5555"
    try:
        rc, out = dry(lambda: from_spec(rg).finish())
        if "KEYCODE_SLEEP" not in out or "svc power stayon false" not in out:
            fails.append("session: without one, finish() doesn't sleep, or leaves stay on set: %s" % out)
        usb = [from_spec(n).on_usb() for n in ("android-ext:0a1b2c3d", rg, "android:emulator-5554", "android")]
        if usb != [True, False, False, False]:
            fails.append("on_usb: %s" % usb)
        rc, out = dry(lambda: session_start(rg))
        for want in ("settings get global stay_on_while_plugged_in", "svc power stayon true"):
            if want not in out:
                fails.append("session start: no %r: %s" % (want, out))
        first = session_read(rg)
        if not first or first.get("stay_on_while_plugged_in") != "0" or first.get("brightness") != "128":
            fails.append("session start: recorded %s" % first)
        rc, out = dry(lambda: from_spec(rg).finish())
        if ("KEYCODE_SLEEP" in out or "stayon false" in out or "disconnect" in out or
                "screen_brightness 0" not in out):
            fails.append("session: a run's finish() slept the device or didn't darken it: %s" % out)
        # A rerun: the first start's values stay, stay on again.
        session_write(rg, dict(first, brightness="77"))
        rc, out = dry(lambda: session_start(rg))
        if session_read(rg).get("brightness") != "77" or "svc power stayon true" not in out or "kept" not in out:
            fails.append("session: a rerun's start lost the first start's values: %s %s" % (session_read(rg), out))
        dev = from_spec(rg)
        rc, out = dry(lambda: dev.screen(True))
        if "screen_brightness 77" not in out:
            fails.append("session: a run's screen on didn't use the recorded brightness: %s" % out)
        rc, out = dry(lambda: session_end(rg))
        for want in ("settings put global stay_on_while_plugged_in 0", "screen_brightness 77", "KEYCODE_SLEEP"):
            if want not in out:
                fails.append("session end: no %r: %s" % (want, out))
        if session_open(rg):
            fails.append("session end: still open")
        rc, out = dry(lambda: session_end(rg))
        if rc:
            fails.append("session end: none open, yet it said it ended one")
        # Stale: ended on the next from_spec.
        session_write(rg, {"stay_on_while_plugged_in": "1", "brightness": "100"})
        with open(session_path(rg), encoding="utf-8") as f:
            stale = json.load(f)
        stale["touched"] -= (SESSION_HOURS + 1) * 3600
        with open(session_path(rg), "w", encoding="utf-8") as f:
            json.dump(stale, f)
        rc, out = dry(lambda: from_spec("android:192.0.2.7:5555"))
        if session_open(rg) or "stay_on_while_plugged_in 1" not in out or "KEYCODE_SLEEP" not in out:
            fails.append("session: a %d h old one didn't end on the next use: %s" % (SESSION_HOURS + 1, out))
        session_write(rg, {})
        if expire_sessions() or not session_open(rg):
            fails.append("session: a fresh one was ended as stale")
        session_end_quiet = dry(lambda: session_end(rg))
        del session_end_quiet
        # The Deck and the Switch: the same finish in a session or not, never a sleep.
        rc, plain = dry(lambda: from_spec("ssh:deck@192.0.2.8").finish())
        dry(lambda: session_start("ssh:deck@192.0.2.8"))
        rc, inside = dry(lambda: from_spec("ssh:deck@192.0.2.8").finish())
        if plain != inside or "dpms off" not in inside or "suspend" in inside:
            fails.append("session: the Deck's finish %r differs or sleeps (%r)" % (inside, plain))
        dry(lambda: session_end("ssh:deck@192.0.2.8"))
    finally:
        SESSIONS = was
    return fails


def session_cli(args):
    """devices.py session start|end|status [SPEC ...]: status and end with
    no SPEC take every open session."""
    if not args or args[0] not in ("start", "end", "status"):
        raise SystemExit("devices: session start|end|status [SPEC ...]")
    load_env()
    what, specs = args[0], args[1:]
    if what == "start" and not specs:
        raise SystemExit("devices: session start needs a device")
    if not specs and os.path.isdir(SESSIONS):
        specs = [d.get("spec") for d in (session_read_file(os.path.join(SESSIONS, n))
                                         for n in sorted(os.listdir(SESSIONS)) if n.endswith(".json")) if d]
    for spec in specs:
        if what == "start":
            session_start(spec)
        elif what == "end":
            if not session_end(spec):
                print("devices: %s has no session open" % spec)
        else:
            d = session_read(spec)
            print("%s: %s" % (spec, "no session" if not d else "awake since %s, last used %.1f h ago" % (
                time.strftime("%Y-%m-%d %H:%M", time.localtime(d.get("started", 0))),
                (time.time() - d.get("touched", 0)) / 3600)))
    return 0


def session_read_file(path):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


if __name__ == "__main__":
    if "--self-test" in sys.argv[1:]:
        sys.exit(self_test())
    if sys.argv[1:2] == ["session"]:
        sys.exit(session_cli(sys.argv[2:]))
    print(__doc__)
