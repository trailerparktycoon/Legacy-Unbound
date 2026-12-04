#!/usr/bin/env python3
"""Terminates a VM the deploy scripts made, with its boot volume, by its env
file (a spare after a practice rebuild, or the old server after a real one).

    ~/.oci-cli/Scripts/python.exe server/deploy/terminate_vm.py --env-file ~/.oci/gdl-spare.env

Refuses the live server's env file (~/.oci/gdl-online.env) and any VM named
gdl-online unless --live is given too. Waits until it is gone, then removes
the env file. Prints names only.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vmenv  # noqa: E402

try:
    import oci
except ImportError:
    sys.exit("terminate_vm: needs the oci package (run it with ~/.oci-cli's Python)")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--env-file", required=True)
    ap.add_argument("--live", action="store_true", help="it really is the server named gdl-online")
    a = ap.parse_args()
    env = vmenv.read_env(a.env_file)
    cfg = oci.config.from_file(os.environ.get("OCI_CONFIG_FILE", oci.config.DEFAULT_LOCATION),
                               os.environ.get("OCI_CONFIG_PROFILE", oci.config.DEFAULT_PROFILE))
    compute = oci.core.ComputeClient(cfg)
    inst = compute.get_instance(env["GDL_ONLINE_INSTANCE"]).data
    live = inst.display_name == "gdl-online" or os.path.abspath(a.env_file) == os.path.abspath(vmenv.DEFAULT_ENV)
    if live and not a.live:
        sys.exit("terminate_vm: that is the live server (%s); nothing done" % inst.display_name)
    if inst.lifecycle_state not in ("TERMINATED", "TERMINATING"):
        compute.terminate_instance(inst.id, preserve_boot_volume=False)
        print("terminate_vm: terminating %s and its boot volume" % inst.display_name, flush=True)
    oci.wait_until(compute, compute.get_instance(inst.id), "lifecycle_state", "TERMINATED", max_wait_seconds=1200,
                   succeed_on_not_found=True)
    os.remove(a.env_file)
    print("terminate_vm: %s is gone; removed its env file" % inst.display_name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
