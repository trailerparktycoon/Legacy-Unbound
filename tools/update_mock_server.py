#!/usr/bin/env python3
"""A stand-in for GitHub's release feed, for testing the updater
(docs/updater.md) without the internet: on localhost by default, or on the
PC's LAN address (--host) for a console to reach.

    python tools/update_mock_server.py --assets DIR [--tag v1.1.0] [--port 0]
                                        [--bad NAME] [--log FILE]
                                        [--host ADDR] [--download-host ADDR]
                                        [--secs N]

Serves every file in DIR as a release asset, plus a SHA256SUMS made from
them, under two feeds:

    /good/releases/latest   the release as GitHub sends it
    /bad/releases/latest    the same, but SHA256SUMS gives the --bad names
                            (default gdl.exe,gdl.nro) a wrong hash

Each asset's browser_download_url is a redirect hop on --host (127.0.0.1)
to the "download host" (--download-host: localhost when --host is
127.0.0.1, else --host itself, since a console can't reach the PC's
localhost), as GitHub sends a download to another host; the bad feed's hop
is a relative Location. Its "url" (the API copy) answers
application/octet-stream the same way. Every request goes to --log as a
JSON line, with whether it carried an Authorization header (the updater
must never send one here: only https://api.github.com gets a token) and
its User-Agent (which names the build's version). Prints "listening PORT"
once it is up; stops on stdin closing, after --secs seconds when given (a
shell with no stdin), or on Ctrl+C.
"""

import argparse
import hashlib
import json
import os
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import unquote


def build(assets, bad):
    files = {}
    for name in sorted(os.listdir(assets)):
        path = os.path.join(assets, name)
        if os.path.isfile(path) and name != "SHA256SUMS":
            with open(path, "rb") as f:
                files[name] = f.read()
    lines = ["%s  %s" % (hashlib.sha256(data).hexdigest(), name) for name, data in files.items()]
    good = ("\n".join(lines) + "\n").encode()
    bad_lines = [("0" * 64 + ln[64:]) if ln[66:] in bad.split(",") else ln for ln in lines]
    return files, good, ("\n".join(bad_lines) + "\n").encode()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--assets", required=True)
    ap.add_argument("--tag", default="v1.1.0")
    ap.add_argument("--port", type=int, default=0)
    ap.add_argument("--bad", default="gdl.exe,gdl.nro,legacy-unbound-windows-x64.zip", help="comma-separated names the bad feed corrupts")
    ap.add_argument("--log")
    ap.add_argument("--host", default="127.0.0.1", help="address to listen on and name in the feed")
    ap.add_argument("--download-host", help="the redirect's host (default: localhost, or --host if not loopback)")
    ap.add_argument("--secs", type=float, help="stop after this long instead of on stdin closing")
    args = ap.parse_args()
    files, sums_good, sums_bad = build(args.assets, args.bad)
    dl_host = args.download_host or ("localhost" if args.host == "127.0.0.1" else args.host)
    lock = threading.Lock()

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt, *a):
            pass

        def record(self, status):
            if args.log:
                with lock, open(args.log, "a", encoding="utf-8") as f:
                    f.write(json.dumps({"path": self.path, "host": self.headers.get("Host", ""),
                                        "auth": "Authorization" in self.headers,
                                        "accept": self.headers.get("Accept", ""),
                                        "ua": self.headers.get("User-Agent", ""),
                                        "status": status}) + "\n")

        def send(self, status, body=b"", ctype="application/octet-stream", location=None):
            self.record(status)
            self.send_response(status)
            if location:
                self.send_header("Location", location)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def asset(self, feed, name):
            if name == "SHA256SUMS":
                return sums_bad if feed == "bad" else sums_good
            return files.get(name)

        def do_GET(self):
            port = self.server.server_address[1]
            parts = [unquote(p) for p in self.path.split("?")[0].split("/") if p]
            if len(parts) < 2 or parts[0] not in ("good", "bad"):
                return self.send(404, b"no such feed")
            feed = parts[0]
            if parts[1:] == ["releases", "latest"]:
                api = "http://%s:%d/%s" % (args.host, port, feed)
                assets = [{"url": "%s/api/assets/%s" % (api, n), "name": n, "size": len(self.asset(feed, n)),
                           "uploader": {"url": "http://%s:%d/users/nobody" % (args.host, port)},
                           "browser_download_url": "%s/redirect/%s" % (api, n)}
                          for n in list(files) + ["SHA256SUMS"]]
                body = json.dumps({"url": api + "/releases/1", "tag_name": args.tag, "name": args.tag,
                                   "html_url": "http://%s:%d/%s/page/%s" % (args.host, port, feed, args.tag),
                                   "draft": False, "prerelease": False, "assets": assets,
                                   "body": "A mock release."}, indent=1).encode()
                return self.send(200, body, "application/json")
            if len(parts) == 3 and parts[1] in ("redirect", "api"):
                if parts[1] == "api" and self.headers.get("Accept") != "application/octet-stream":
                    return self.send(415, b"the API copy needs Accept: application/octet-stream")
                if feed == "bad":
                    loc = "/%s/dl/%s" % (feed, parts[2])
                else:
                    loc = "http://%s:%d/%s/dl/%s" % (dl_host, port, feed, parts[2])
                return self.send(302, b"", "text/plain", loc)
            if len(parts) == 3 and parts[1] == "dl":
                if "Authorization" in self.headers:
                    return self.send(403, b"a token reached the download host")
                data = self.asset(feed, parts[2])
                return self.send(404, b"no such asset") if data is None else self.send(200, data)
            return self.send(404, b"not found")

    server = ThreadingHTTPServer((args.host, args.port), Handler)
    print("listening %d" % server.server_address[1], flush=True)
    t = threading.Thread(target=server.serve_forever, daemon=True)
    t.start()
    try:
        if args.secs:
            time.sleep(args.secs)
        else:
            sys.stdin.read()
    except KeyboardInterrupt:
        pass
    server.shutdown()


if __name__ == "__main__":
    main()
