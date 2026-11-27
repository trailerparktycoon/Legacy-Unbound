#!/usr/bin/env python3
"""A placeholder for the online server: every UDP datagram on the port goes
back to its sender as it came. Proves the VM is reachable from a game's
network. Logs counts only, never addresses."""
import os
import socket
import time

port = int(os.environ.get("GDL_ECHO_PORT", "47475"))
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(("0.0.0.0", port))
count, last = 0, time.monotonic()
print("udp echo on port %d" % port, flush=True)
while True:
    data, src = s.recvfrom(2048)
    if len(data) <= 1200:
        s.sendto(data, src)
        count += 1
    if time.monotonic() - last > 3600:
        print("echoed %d datagrams in the last hour" % count, flush=True)
        count, last = 0, time.monotonic()
