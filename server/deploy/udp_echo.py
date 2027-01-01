#!/usr/bin/env python3
"""A placeholder for the online server: answers echo_test.py's datagrams, so
it proves the VM is reachable from a game's network. deploy_relay.py takes it
off the VM.

It answers one kind of datagram, "gdl-echo " and at most 55 bytes more, once,
with "gdl-back " and the same bytes: never more than it got, and never
anything this or another echo service answers in turn. Logs counts only,
never addresses."""
import os
import socket
import time

ASK, ANSWER, MAX = b"gdl-echo ", b"gdl-back ", 64


def answer(data):
    """The reply to a datagram, or None for one that isn't echo_test.py's."""
    if data.startswith(ASK) and len(data) <= MAX:
        return ANSWER + data[len(ASK):]
    return None


def main():
    port = int(os.environ.get("GDL_ECHO_PORT", "47475"))
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("0.0.0.0", port))
    count, last = 0, time.monotonic()
    print("udp echo on port %d" % port, flush=True)
    while True:
        data, src = s.recvfrom(2048)
        reply = answer(data)
        if reply:
            try:
                s.sendto(reply, src)
            except OSError:     # a source nothing can be sent to (port 0)
                continue
            count += 1
        if time.monotonic() - last > 3600:
            print("echoed %d datagrams in the last hour" % count, flush=True)
            count, last = 0, time.monotonic()


if __name__ == "__main__":
    main()
