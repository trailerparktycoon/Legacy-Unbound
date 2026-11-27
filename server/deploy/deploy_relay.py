#!/usr/bin/env python3
"""Puts gdl-relay (server/) on the Oracle VM as a systemd service, in place
of the echo placeholder, and asks it for its counts.

    python server/deploy/deploy_relay.py [--key ~/.ssh/gdl-online]

Builds server/ for linux/arm64 (VM.Standard.A1.Flex; --arch amd64 for an
E2.1.Micro), copies the binary and gdl-relay.service over SSH, installs
them under /opt/gdl-online, stops and disables gdl-online-echo, and starts
gdl-relay. Then `gdl-relay -status` from here must answer. Reads the
address from the local env file create_vm.py wrote (~/.oci/gdl-online.env)
or GDL_ONLINE_HOST, and never prints it.
"""
import argparse
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SERVER = os.path.dirname(HERE)


def host_from(env_file):
    host = os.environ.get("GDL_ONLINE_HOST")
    if not host and os.path.exists(env_file):
        for line in open(env_file):
            if line.startswith("GDL_ONLINE_HOST="):
                host = line.split("=", 1)[1].strip()
    if not host:
        sys.exit("deploy_relay: no address (GDL_ONLINE_HOST or %s)" % env_file)
    return host


def run(args, what, **kw):
    print("deploy_relay: %s" % what, flush=True)
    r = subprocess.run(args, **kw)
    if r.returncode != 0:
        sys.exit("deploy_relay: %s failed (exit %d)" % (what, r.returncode))
    return r


def main():
    home = os.path.expanduser("~")
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--env-file", default=os.path.join(home, ".oci", "gdl-online.env"))
    ap.add_argument("--key", default=os.path.join(home, ".ssh", "gdl-online"))
    ap.add_argument("--user", default="ubuntu")
    ap.add_argument("--arch", default="arm64", choices=["arm64", "amd64"])
    a = ap.parse_args()
    host = host_from(a.env_file)
    ssh_opts = ["-i", a.key, "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=accept-new", "-o", "LogLevel=ERROR"]
    target = "%s@%s" % (a.user, host)

    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "gdl-relay")
        env = dict(os.environ, GOOS="linux", GOARCH=a.arch, CGO_ENABLED="0")
        run(["go", "build", "-trimpath", "-o", exe, "."], "building gdl-relay for linux/%s" % a.arch,
            cwd=SERVER, env=env)
        run(["scp", "-q"] + ssh_opts + [exe, os.path.join(HERE, "gdl-relay.service"), target + ":/tmp/"],
            "copying it to the VM")
    script = "; ".join([
        "set -e",
        "sudo install -d -m 755 /opt/gdl-online",
        "sudo install -m 755 /tmp/gdl-relay /opt/gdl-online/gdl-relay",
        "sudo install -m 644 /tmp/gdl-relay.service /etc/systemd/system/gdl-relay.service",
        "rm -f /tmp/gdl-relay /tmp/gdl-relay.service",
        "sudo systemctl daemon-reload",
        "sudo systemctl disable --now gdl-online-echo 2>/dev/null || true",
        "sudo systemctl enable --now gdl-relay",
        "sudo systemctl restart gdl-relay",
        "sleep 1",
        "systemctl is-active gdl-relay",
    ])
    run(["ssh"] + ssh_opts + [target, script], "installing and starting the service")
    exe = os.path.join(tempfile.gettempdir(), "gdl-relay-status" + (".exe" if os.name == "nt" else ""))
    run(["go", "build", "-o", exe, "."], "building gdl-relay here for -status", cwd=SERVER)
    r = subprocess.run([exe, "-status", "%s:47475" % host], capture_output=True, text=True, timeout=30)
    out = (r.stdout + r.stderr).replace(host, "<the VM>").strip()
    print(out)
    if r.returncode != 0:
        sys.exit("deploy_relay: the server didn't answer -status")
    print("deploy_relay: gdl-relay is serving on the VM's UDP 47475")


if __name__ == "__main__":
    main()
