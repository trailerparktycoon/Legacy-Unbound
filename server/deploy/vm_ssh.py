#!/usr/bin/env python3
"""Runs one command on the online server's VM over SSH and prints what it
printed, with the VM's address taken out.

    python server/deploy/vm_ssh.py "systemctl is-active gdl-relay"
    python server/deploy/vm_ssh.py --env-file ~/.oci/gdl-spare.env "uptime"
    python server/deploy/vm_ssh.py --put build/thing /tmp/          # copy a file there

Reads the address (and, once set up, the bastion: deploy README, "SSH") from
the local env file create_vm.py wrote (~/.oci/gdl-online.env), never from
the repo, and never prints it.
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vmenv  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    vmenv.add_args(ap)
    ap.add_argument("--put", metavar="FILE", action="append", default=[],
                    help="copy FILE to the VM first, into the folder the command names (scp)")
    ap.add_argument("command", help="the command line to run on the VM, or with --put the folder there")
    a = ap.parse_args()
    vm = vmenv.VM(a)
    if a.put:
        r = subprocess.run(vm.scp(a.put, a.command), capture_output=True, text=True, timeout=600)
    else:
        r = subprocess.run(vm.ssh(a.command), capture_output=True, text=True, timeout=600)
    sys.stdout.write(vm.redact(r.stdout))
    sys.stderr.write(vm.redact(r.stderr))
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
