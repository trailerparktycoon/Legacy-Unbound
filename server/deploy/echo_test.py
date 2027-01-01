#!/usr/bin/env python3
"""Sends a few UDP datagrams to the online server's VM (port 47475) and
counts the echoes. Reads the address from the local env file create_vm.py
wrote (default ~/.oci/gdl-online.env) or GDL_ONLINE_HOST, and never prints
it."""
import argparse
import os
import socket
import sys
import time


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--env-file", default=os.path.join(os.path.expanduser("~"), ".oci", "gdl-online.env"))
    ap.add_argument("--port", type=int, default=47475)
    ap.add_argument("--count", type=int, default=5)
    a = ap.parse_args()
    host = os.environ.get("GDL_ONLINE_HOST")
    if not host and os.path.exists(a.env_file):
        for line in open(a.env_file):
            if line.startswith("GDL_ONLINE_HOST="):
                host = line.split("=", 1)[1].strip()
    if not host:
        sys.exit("echo_test: no GDL_ONLINE_HOST (run create_vm.py first)")
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(2.0)
    ok, rtts = 0, []
    for i in range(a.count):
        # udp_echo.py answers "gdl-echo ..." with "gdl-back ..." and the rest.
        rest = b"%d %f" % (i, time.time())
        t = time.monotonic()
        s.sendto(b"gdl-echo " + rest, (host, a.port))
        try:
            while True:
                data, _ = s.recvfrom(2048)
                if data == b"gdl-back " + rest:
                    ok += 1
                    rtts.append((time.monotonic() - t) * 1000)
                    break
        except socket.timeout:
            pass
    print("echo_test: %d of %d echoed%s" % (ok, a.count, ", round trip %.0f-%.0f ms" % (min(rtts), max(rtts))
                                            if rtts else ""))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
