#!/usr/bin/env python3
"""Puts gdl-relay (server/) on the Oracle VM as a systemd service, with its
health check and journal limits, checks it, and rolls back if it fails.

    python server/deploy/deploy_relay.py                     # deploy, if no one is playing
    python server/deploy/deploy_relay.py --wait-empty 30     # wait up to 30 minutes for that
    python server/deploy/deploy_relay.py --force-now         # deploy even with rooms open
    python server/deploy/deploy_relay.py --check             # the checks only (safe any time)
    python server/deploy/deploy_relay.py --rollback          # gdl-relay.prev back in
    python server/deploy/deploy_relay.py --dry-run           # say what it would do; no VM contact
    python server/deploy/deploy_relay.py --env-file ~/.oci/gdl-spare.env   # another VM

A deploy:

1. Pre-check: `gdl-relay -status` at the VM. While it reports rooms or
   players open it refuses (a restart drops every room: they live in
   memory), unless --force-now, or --wait-empty MINUTES polls every 30 s
   until none are open. A relay that doesn't answer has no one on it.
2. Builds server/ for linux/arm64 (VM.Standard.A1.Flex; --arch amd64 for an
   E2.1.Micro) with its build string (server/'s git tree hash, -dirty with
   uncommitted changes), warns when this machine's Go is too old for security
   fixes (vmenv.GO_FIXED), and copies the binary, gdl-relay.service, the
   health check (relay_health.py, gdl-relay-health.service and .timer) and
   the journal's limits over SSH (vmenv.py: straight, or through the Oracle
   Bastion once the env file names one). vm_install.sh installs them,
   keeps the running binary and unit as /opt/gdl-online/gdl-relay.prev and
   gdl-relay.service.prev, and restarts gdl-relay.
3. Post-check: gdl-relay active; -status at the VM answering with the new
   build; -status by the public DNS name (legacy-unbound.duckdns.org, a UDP
   round trip on 47475 the way consoles come) with the new build too; the
   health timer active.
4. A failed post-check, or a new relay that doesn't start, puts
   gdl-relay.prev and its unit back (the failed binary is kept as
   gdl-relay.failed), restarts it and checks again.

--check runs step 3 alone and changes nothing. --rollback runs step 4 alone.
--no-dns-check leaves out the DNS name (a spare VM, or a rebuild before
DNS moves). Reads the address from the local env file create_vm.py wrote
(~/.oci/gdl-online.env) and never prints it.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
SERVER = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import vmenv  # noqa: E402

FILES = ["gdl-relay.service", "relay_health.py", "gdl-relay-health.service", "gdl-relay-health.timer",
         "oci-requirements.txt", "journald-gdl-online.conf", "vm_install.sh"]
PORT = 47475
DNS_NAME = "legacy-unbound.duckdns.org"     # the game's default server (include/gdl_server.h)
OPT = "/opt/gdl-online"
POLL_S = 30
STATUS_RE = re.compile(r"up (\d+) s, (\d+) rooms, (\d+) players, (\d+) packets relayed(?:; build (\w+))?")

# On the VM: the previous binary and its unit back in, the failed binary kept
# beside it.
ROLLBACK_CMD = ("sudo sh -c 'set -e; test -x %(o)s/gdl-relay.prev; "
                "cp -p %(o)s/gdl-relay %(o)s/gdl-relay.failed; "
                "install -m 755 %(o)s/gdl-relay.prev %(o)s/gdl-relay.new; "
                "mv -f %(o)s/gdl-relay.new %(o)s/gdl-relay; "
                "if [ -e %(o)s/gdl-relay.service.prev ]; then install -m 644 %(o)s/gdl-relay.service.prev "
                "/etc/systemd/system/gdl-relay.service; systemctl daemon-reload; fi; "
                "systemctl reset-failed gdl-relay; "
                "systemctl restart gdl-relay; sleep 1; systemctl is-active gdl-relay'") % {"o": OPT}


class DeployError(Exception):
    pass


class BusyError(DeployError):
    """Rooms or players open: nothing was changed."""


def active(rc, text):
    lines = text.strip().splitlines()
    return rc == 0 and bool(lines) and lines[-1].strip() == "active"


def build_id(version):
    """main.go's BuildID: the CRC32 TStatus carries for the build string."""
    import zlib
    return "%08x" % (zlib.crc32(version.encode()) & 0xFFFFFFFF)


def build_version():
    """server/'s git tree hash, -dirty when server/ has uncommitted changes."""
    def git(*args):
        return subprocess.run(["git", "-C", SERVER] + list(args), capture_output=True, text=True)
    r = git("rev-parse", "HEAD:server")
    if r.returncode != 0:
        return "dev"
    v = "srv-" + r.stdout.strip()[:12]
    if git("status", "--porcelain", "--", ".").stdout.strip():
        v += "-dirty"
    return v


def parse_status(text):
    """{'up', 'rooms', 'players', 'relayed', 'build'} from -status, or None."""
    m = STATUS_RE.search(text or "")
    if not m:
        return None
    return {"up": int(m.group(1)), "rooms": int(m.group(2)), "players": int(m.group(3)),
            "relayed": int(m.group(4)), "build": m.group(5) or "unknown"}


class Remote:
    """The VM over SSH, and -status from here, with the address taken out
    of everything shown."""

    def __init__(self, vm):
        self.vm = vm
        self._status_exe = None

    def say(self, text):
        return self.vm.redact(text)

    def ssh(self, command, timeout=600):
        r = subprocess.run(self.vm.ssh(command), capture_output=True, text=True, timeout=timeout)
        return r.returncode, self.say(r.stdout + r.stderr)

    def scp(self, files, dest):
        r = subprocess.run(self.vm.scp(files, dest), capture_output=True, text=True, timeout=600)
        return r.returncode, self.say(r.stdout + r.stderr)

    def status(self, where):
        """-status at 'vm' (its address) or a DNS name: (parsed or None, text)."""
        if self._status_exe is None:
            self._status_exe = os.path.join(tempfile.gettempdir(),
                                            "gdl-relay-status" + (".exe" if os.name == "nt" else ""))
            subprocess.run(["go", "build", "-o", self._status_exe, "."], cwd=SERVER, check=True)
        host = self.vm.host if where == "vm" else where
        try:
            r = subprocess.run([self._status_exe, "-status", "%s:%d" % (host, PORT)], capture_output=True,
                               text=True, timeout=30)
        except subprocess.TimeoutExpired:
            return None, "no answer (timed out)"
        text = self.say(r.stdout + r.stderr).strip()
        return (parse_status(text) if r.returncode == 0 else None), text

    def build(self, arch, version, out):
        env = dict(os.environ, GOOS="linux", GOARCH=arch, CGO_ENABLED="0")
        r = subprocess.run(["go", "build", "-trimpath", "-ldflags", "-X main.BuildVersion=" + version, "-o", out,
                            "."], cwd=SERVER, env=env, capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr


class DryRemote(Remote):
    """Says what it would do; never reaches the VM. The build is local."""

    def ssh(self, command, timeout=600):
        print("  dry run: ssh <the VM> %s" % self.say(command))
        return 0, ""

    def scp(self, files, dest):
        print("  dry run: scp %s <the VM>:%s" % (" ".join(os.path.basename(f) for f in files), dest))
        return 0, ""

    def status(self, where):
        print("  dry run: gdl-relay -status %s:%d" % ("<the VM>" if where == "vm" else where, PORT))
        return None, "dry run"


def log(msg):
    print("deploy_relay: " + msg, flush=True)


def status_tries(remote, where, tries, sleep, wait_s=5):
    for i in range(tries):
        st, text = remote.status(where)
        if st or i == tries - 1:
            return st, remote.say(text)
        sleep(wait_s)


def precheck(remote, a, sleep=time.sleep, clock=time.time):
    """Refuses (DeployError) while rooms or players are open, unless
    --force-now or --wait-empty sees them go."""
    deadline = clock() + 60 * (a.wait_empty or 0)
    while True:
        st, text = remote.status("vm")
        text = remote.say(text)
        if a.dry_run:
            log("pre-check: would refuse while rooms or players are open")
            return
        if st is None:
            log("pre-check: the relay doesn't answer (%s): no one is on it" % text)
            return
        log("pre-check: %d rooms, %d players open, build %s, up %d s"
            % (st["rooms"], st["players"], st["build"], st["up"]))
        if st["rooms"] == 0 and st["players"] == 0:
            return
        if a.force_now:
            log("pre-check: --force-now: %d players lose their rooms" % st["players"])
            return
        if not a.wait_empty:
            raise BusyError("%d rooms and %d players are open; deploying would drop them. --wait-empty "
                              "MINUTES to wait, or --force-now" % (st["rooms"], st["players"]))
        if clock() >= deadline:
            raise BusyError("still %d rooms and %d players open after %d minutes; nothing deployed"
                              % (st["rooms"], st["players"], a.wait_empty))
        sleep(POLL_S)


def postcheck(remote, a, want=None, sleep=time.sleep):
    """[(check, ok, detail)]; want is the build id the relay must answer
    with (None: any)."""
    out = []
    rc, text = remote.ssh("systemctl is-active gdl-relay")
    out.append(("gdl-relay active", active(rc, text) or a.dry_run, text.strip()))
    places = [("vm", "-status at the VM")]
    if not a.no_dns_check:
        places.append((a.dns_name, "-status by %s (UDP %d)" % (a.dns_name, PORT)))
    for where, name in places:
        st, text = status_tries(remote, where, 3 if not a.dry_run else 1, sleep)
        if a.dry_run:
            out.append((name, True, "dry run"))
        elif st is None:
            out.append((name, False, text))
        elif want and st["build"] != want:
            out.append((name, False, "build %s, not %s" % (st["build"], want)))
        else:
            out.append((name, True, "build %s, %d rooms, %d players" % (st["build"], st["rooms"], st["players"])))
    rc, text = remote.ssh("systemctl is-active gdl-relay-health.timer")
    out.append(("health timer active", active(rc, text) or a.dry_run, text.strip()))
    for name, ok, detail in out:
        log("  %s %s%s" % ("ok  " if ok else "FAIL", name, (": " + remote.say(detail)) if detail else ""))
    return out


def rollback(remote, a, sleep=time.sleep):
    log("rolling back: gdl-relay.prev in, the failed binary kept as gdl-relay.failed")
    rc, text = remote.ssh(ROLLBACK_CMD)
    if rc != 0:
        raise DeployError("the rollback failed (no gdl-relay.prev on the VM?): %s" % text.strip()[-300:])
    checks = postcheck(remote, a, None, sleep)
    if not all(ok for _, ok, _ in checks):
        raise DeployError("rolled back, but the checks still fail: see above")
    log("rolled back; the previous relay is serving")


def deploy(remote, a, sleep=time.sleep, clock=time.time):
    precheck(remote, a, sleep, clock)
    version = build_version()
    want = build_id(version)
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "gdl-relay")
        go = vmenv.go_version(SERVER)
        log("building gdl-relay %s (build %s) for linux/%s with %s" % (version, want, a.arch, go or "go"))
        if vmenv.go_warning(go):
            log("WARNING: " + vmenv.go_warning(go))
        rc, text = remote.build(a.arch, version, exe)
        if rc != 0:
            raise DeployError("the build failed:\n" + text)
        for what, step in (("reaching the VM", lambda: remote.ssh("rm -rf /tmp/gdl-deploy && mkdir -m 700 "
                                                                    "/tmp/gdl-deploy")),
                           ("copying to the VM", lambda: remote.scp([exe] + [os.path.join(HERE, f) for f in FILES],
                                                                    "/tmp/gdl-deploy/"))):
            log(what)
            rc, text = step()
            if rc != 0:
                raise DeployError("%s failed: %s" % (what, text.strip()[-300:]))
    log("installing (the running binary kept as gdl-relay.prev) and restarting")
    rc, text = remote.ssh("sudo sh /tmp/gdl-deploy/vm_install.sh" + (" --no-restart" if a.no_restart else ""))
    sys.stdout.write(text)
    if rc != 0:
        # It stops at the first failure: before the restart, with the old
        # relay still serving, or at it, because the new one doesn't start.
        up = active(*remote.ssh("systemctl is-active gdl-relay"))
        if up or a.no_rollback:
            raise DeployError("vm_install.sh failed (exit %d); %s" % (
                rc, "gdl-relay is still up" if up else "gdl-relay is down; --no-rollback: left as it is"))
        log("vm_install.sh failed (exit %d) and gdl-relay is down" % rc)
        rollback(remote, a, sleep)
        raise DeployError("vm_install.sh failed; the previous relay is back")
    log("post-check")
    checks = postcheck(remote, a, None if a.no_restart else want, sleep)
    if all(ok for _, ok, _ in checks):
        log("dry run done; nothing reached the VM" if a.dry_run else
            "gdl-relay %s is serving on UDP %d" % (version, PORT))
        return 0
    if a.no_rollback:
        raise DeployError("the post-check failed; --no-rollback: left as it is")
    rollback(remote, a, sleep)
    raise DeployError("the post-check failed; the previous relay is back")


def status(vm, host, tries=1):
    """(exit code, text) of -status at host (rebuild.py)."""
    r = Remote(vm)
    st, text = status_tries(r, "vm" if host == vm.host else host, tries, time.sleep)
    return (0 if st else 1), text


def add_args(ap):
    vmenv.add_args(ap)
    ap.add_argument("--arch", default="arm64", choices=["arm64", "amd64"])
    ap.add_argument("--no-restart", action="store_true", help="install but leave a running relay as it is")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="only the health checks; changes nothing")
    mode.add_argument("--rollback", action="store_true", help="put gdl-relay.prev back and check it")
    wait = ap.add_mutually_exclusive_group()
    wait.add_argument("--force-now", action="store_true", help="deploy even with rooms or players open")
    wait.add_argument("--wait-empty", type=int, metavar="MINUTES", default=0,
                      help="wait up to MINUTES for no rooms and no players, then deploy")
    ap.add_argument("--dns-name", default=DNS_NAME)
    ap.add_argument("--no-dns-check", action="store_true",
                    help="leave the DNS name out of the checks (a spare VM, or before DNS moves)")
    ap.add_argument("--no-rollback", action="store_true", help="leave a failed deploy as it is")
    ap.add_argument("--dry-run", action="store_true", help="say what it would do; nothing reaches the VM")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0], epilog=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    add_args(ap)
    a = ap.parse_args(argv)
    if a.dry_run and not (os.environ.get("GDL_ONLINE_HOST") or vmenv.read_env(a.env_file).get("GDL_ONLINE_HOST")):
        os.environ["GDL_ONLINE_HOST"] = "192.0.2.1"     # a documentation address: never contacted
    vm = vmenv.VM(a)
    remote = DryRemote(vm) if a.dry_run else Remote(vm)
    try:
        if a.check:
            checks = postcheck(remote, a)
            return 0 if all(ok for _, ok, _ in checks) else 1
        if a.rollback:
            rollback(remote, a)
            return 0
        return deploy(remote, a)
    except BusyError as e:
        log(str(e))
        return 3
    except DeployError as e:
        log(str(e))
        return 1


if __name__ == "__main__":
    sys.exit(main())
