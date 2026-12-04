#!/usr/bin/env python3
"""Rebuilds the online server in one command: a new Always Free VM, the
relay and its health check on it, its weekly backups, and the DNS names
pointed at it.

    ~/.oci-cli/Scripts/python.exe server/deploy/rebuild.py --retry-for 480
    ~/.oci-cli/Scripts/python.exe server/deploy/rebuild.py --name gdl-online-spare \
        --env-file ~/.oci/gdl-spare.env --no-dns --no-backups          # a practice run

Steps, each timed: create_vm.py (finds the VM if --name already has one),
waiting for cloud-init over SSH, deploy_relay.py, setup_backups.py, then
dns_update.py: legacy-unbound.duckdns.org (DuckDNS) and the backup
legacy-unbound.webredirect.org (Dynu) set to the new VM's address, each
with its secret from a local file outside the repo (~/.oci/duckdns.token,
~/.oci/dynu.token; dns_update.py says what goes in them). Last,
`gdl-relay -status` by the DuckDNS name. The old VM, if any, is left alone:
terminate it (terminate_vm.py --live, or the console) once the new one
serves. Prints no address or token.
"""
import argparse
import os
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import dns_update  # noqa: E402
import vmenv  # noqa: E402

NAME = "legacy-unbound.duckdns.org"  # the game's first server


def step(name, fn):
    t = time.time()
    print("rebuild: --- %s" % name, flush=True)
    fn()
    took = time.time() - t
    print("rebuild: %s took %d s" % (name, took), flush=True)
    return took


def py(script, *args):
    r = subprocess.run([sys.executable, os.path.join(HERE, script)] + list(args))
    if r.returncode != 0:
        sys.exit("rebuild: %s failed (exit %d)" % (script, r.returncode))


def wait_ssh(a):
    env_args = argparse.Namespace(env_file=a.env_file, key=a.key, user="ubuntu", direct=False)
    give_up = time.time() + 900
    while True:
        vm = vmenv.VM(env_args)
        r = subprocess.run(vm.ssh("cloud-init status --wait"), capture_output=True, text=True, timeout=900)
        if r.returncode == 0 or "done" in r.stdout:
            print("rebuild: cloud-init done", flush=True)
            return
        if time.time() > give_up:
            sys.exit("rebuild: no SSH to the new VM after 15 minutes: %s" % vm.redact(r.stderr.strip())[-300:])
        time.sleep(10)


def dns(a):
    if not dns_update.update(a.env_file):
        sys.exit("rebuild: a DNS name wasn't updated (above)")


def status_by_name(a):
    import deploy_relay
    vm = vmenv.VM(argparse.Namespace(env_file=a.env_file, key=a.key, user="ubuntu", direct=False))
    give_up = time.time() + 600
    while True:
        # A 60 s TTL; resolvers may hold the old address a while.
        try:
            now = socket.gethostbyname(NAME)
        except OSError:
            now = ""
        if now == vm.host:
            break
        if time.time() > give_up:
            sys.exit("rebuild: %s still doesn't resolve to the new VM after 10 minutes" % NAME)
        time.sleep(15)
    code, out = deploy_relay.status(vm, NAME, tries=3)
    print(out)
    if code != 0:
        sys.exit("rebuild: no -status answer by the name")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], epilog=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--name", default="gdl-online")
    ap.add_argument("--env-file", default=vmenv.DEFAULT_ENV)
    ap.add_argument("--key", default=vmenv.DEFAULT_KEY)
    ap.add_argument("--retry-for", default="0", help="minutes to keep trying for A1 capacity (create_vm.py)")
    ap.add_argument("--no-dns", action="store_true", help="leave the DNS names alone (a practice run)")
    ap.add_argument("--no-backups", action="store_true", help="no backup policy (a practice run)")
    ap.add_argument("--dns-only", action="store_true",
                    help="only point the names at the env file's VM (no VM made or deployed)")
    a = ap.parse_args()
    if a.dns_only:
        return 0 if dns_update.update(a.env_file) else 1
    if not a.no_dns and not dns_update.secret("duckdns.token"):
        sys.exit("rebuild: no DuckDNS token in ~/.oci/duckdns.token; make it first (or --no-dns)")

    times = []
    t0 = time.time()
    times.append(("create the VM", step("create the VM", lambda: py(
        "create_vm.py", "--ssh-key", a.key + ".pub", "--name", a.name, "--env-file", a.env_file,
        "--retry-for", a.retry_for))))
    # The VM is in the server's subnet: SSH goes through its bastion too (a
    # spare's env file gets the bastion from the server's).
    if not vmenv.read_env(a.env_file).get("GDL_ONLINE_BASTION"):
        b = vmenv.read_env(vmenv.DEFAULT_ENV).get("GDL_ONLINE_BASTION")
        if b:
            vmenv.write_env(a.env_file, {"GDL_ONLINE_BASTION": b})
    times.append(("wait for cloud-init", step("wait for cloud-init", lambda: wait_ssh(a))))
    times.append(("deploy the relay", step("deploy the relay", lambda: py(
        "deploy_relay.py", "--env-file", a.env_file, "--key", a.key, "--no-dns-check"))))
    if not a.no_backups:
        times.append(("backups", step("backups", lambda: py("setup_backups.py", "--env-file", a.env_file))))
    if not a.no_dns:
        times.append(("DNS", step("DNS", lambda: dns(a))))
        times.append(("status by name", step("status by name", lambda: status_by_name(a))))
    print("rebuild: done in %d s (%s)" % (time.time() - t0, ", ".join("%s %d s" % t for t in times)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
