#!/usr/bin/env python3
"""Points the online server's DNS names at the VM: legacy-unbound.duckdns.org
(DuckDNS) and the backup legacy-unbound.webredirect.org (Dynu), the two
names in the game's server list (include/gdl_server.h).

    python server/deploy/dns_update.py                     # the env file's VM
    python server/deploy/dns_update.py --env-file ~/.oci/gdl-spare.env --only dynu

Each name's secret is a local file outside the repo, one line:
- %USERPROFILE%\\.oci\\duckdns.token: the token shown at the top of
  duckdns.org when signed in;
- %USERPROFILE%\\.oci\\dynu.token: a Dynu API key (Control Panel > API
  Credentials), or `username:IP-update-password`.
A name whose file is missing is skipped with a note. rebuild.py calls this.
Prints names only: no address, token or id.
"""
import argparse
import json
import os
import sys
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vmenv  # noqa: E402

OCI = os.path.join(vmenv.HOME, ".oci")
DUCKDNS = "legacy-unbound"                   # .duckdns.org
DYNU = "legacy-unbound.webredirect.org"


def secret(name):
    path = os.path.join(OCI, name)
    if not os.path.exists(path):
        return None
    return open(path, encoding="utf-8-sig").read().strip()


def duckdns(ip):
    token = secret("duckdns.token")
    if not token:
        return "skipped (no %s)" % os.path.join(OCI, "duckdns.token")
    q = urllib.parse.urlencode({"domains": DUCKDNS, "token": token, "ip": ip})
    with urllib.request.urlopen("https://www.duckdns.org/update?" + q, timeout=30) as r:
        body = r.read().decode().strip()
    if body != "OK":
        raise RuntimeError("DuckDNS said %r" % body[:20])
    return "ok"


def dynu(ip):
    token = secret("dynu.token")
    if not token:
        return "skipped (no %s)" % os.path.join(OCI, "dynu.token")
    if ":" in token:
        # A username and the account's IP update password: the members' API.
        user, pw = token.split(":", 1)
        q = urllib.parse.urlencode({"hostname": DYNU, "myip": ip, "username": user, "password": pw})
        with urllib.request.urlopen("https://api.dynu.com/nic/update?" + q, timeout=30) as r:
            body = r.read().decode().strip()
        if not body.startswith(("good", "nochg")):
            raise RuntimeError("Dynu said %r" % body[:20])
        return "ok"
    # An API key: find the name's record, set its IPv4 address.
    h = {"API-Key": token, "accept": "application/json", "Content-Type": "application/json"}
    with urllib.request.urlopen(urllib.request.Request("https://api.dynu.com/v2/dns", headers=h), timeout=30) as r:
        doms = [d for d in json.load(r).get("domains", []) if d.get("name") == DYNU]
    if not doms:
        raise RuntimeError("Dynu has no %s on that account" % DYNU)
    d = doms[0]
    body = json.dumps({"name": d["name"], "group": d.get("group", ""), "ipv4Address": ip, "ipv4": True,
                       "ipv6": d.get("ipv6", False), "ttl": d.get("ttl", 120),
                       "ipv4WildcardAlias": d.get("ipv4WildcardAlias", False),
                       "ipv6WildcardAlias": d.get("ipv6WildcardAlias", False)}).encode()
    req = urllib.request.Request("https://api.dynu.com/v2/dns/%d" % d["id"], data=body, headers=h, method="POST")
    with urllib.request.urlopen(req, timeout=30) as r:
        if json.load(r).get("statusCode") != 200:
            raise RuntimeError("Dynu refused the update")
    return "ok"


def update(env_file, only=None):
    """Both names (or `only`) to env_file's VM; False when one failed."""
    ip = vmenv.read_env(env_file)["GDL_ONLINE_HOST"]
    ok = True
    for what, fn, name in (("duckdns", duckdns, DUCKDNS + ".duckdns.org"), ("dynu", dynu, DYNU)):
        if only and what != only:
            continue
        try:
            print("dns_update: %s: %s" % (name, fn(ip)), flush=True)
        except Exception as e:  # noqa: BLE001 - report each name, go on with the other
            print("dns_update: %s: FAILED: %s" % (name, str(e).replace(ip, "<the VM>")[:200]), flush=True)
            ok = False
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--env-file", default=vmenv.DEFAULT_ENV)
    ap.add_argument("--only", choices=["duckdns", "dynu"])
    a = ap.parse_args()
    return 0 if update(a.env_file, a.only) else 1


if __name__ == "__main__":
    sys.exit(main())
