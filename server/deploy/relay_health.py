#!/usr/bin/env python3
"""The relay's health check, on the VM, once a minute (gdl-relay-health.timer),
in two steps the unit runs one after the other:

--check, as root, with the system's Python and nothing outside its standard
library: asks the relay on this machine for its counts (gdl-relay -status
127.0.0.1:47475) and leaves them in /var/lib/gdl-relay-health/counts.json.
After 3 checks in a row without an answer it restarts gdl-relay and writes
the time to restarts.log there.

--post, as a user of its own that can change nothing on the VM, with the oci
package: posts relay_up (1 or 0), rooms and players to Oracle Monitoring
(namespace gdl_relay), signed as the instance (an instance principal: the
dynamic group and policy setup_alerts.py makes), so the alarm there can
mail when the relay is down or the VM stops posting. Posting failing never
stops the check. Counts only: no addresses or codes.
"""
import datetime
import json
import os
import re
import subprocess
import sys
import urllib.request

RELAY = "/opt/gdl-online/gdl-relay"
STATE = "/var/lib/gdl-relay-health"
FAILS = os.path.join(STATE, "fails")
RESTARTS = os.path.join(STATE, "restarts.log")
COUNTS = os.path.join(STATE, "counts.json")
RESTART_AFTER = 3
NAMESPACE = "gdl_relay"


def check():
    """(up, rooms, players)."""
    try:
        r = subprocess.run([RELAY, "-status", "127.0.0.1:47475"], capture_output=True, text=True, timeout=15)
    except (OSError, subprocess.TimeoutExpired):
        return False, 0, 0
    m = re.search(r"(\d+) rooms, (\d+) players", r.stdout)
    if r.returncode != 0 or not m:
        return False, 0, 0
    return True, int(m.group(1)), int(m.group(2))


def read_fails():
    try:
        return int(open(FAILS).read().strip() or 0)
    except (OSError, ValueError):
        return 0


def write_fails(n):
    with open(FAILS + ".tmp", "w") as f:
        f.write("%d\n" % n)
    os.replace(FAILS + ".tmp", FAILS)


def instance():
    req = urllib.request.Request("http://169.254.169.254/opc/v2/instance/",
                                 headers={"Authorization": "Bearer Oracle"})
    with urllib.request.urlopen(req, timeout=5) as r:
        return json.load(r)


def post(up, rooms, players):
    import oci  # the venv's (deploy_relay.py installs it)

    meta = instance()
    signer = oci.auth.signers.InstancePrincipalsSecurityTokenSigner()
    region = meta.get("canonicalRegionName") or meta["region"]
    client = oci.monitoring.MonitoringClient(
        {"region": region}, signer=signer,
        service_endpoint="https://telemetry-ingestion.%s.oraclecloud.com" % region)
    now = datetime.datetime.now(datetime.timezone.utc)
    dims = {"vm": meta.get("displayName", "gdl-online")}
    data = []
    for name, v in (("relay_up", 1.0 if up else 0.0), ("rooms", float(rooms)), ("players", float(players))):
        data.append(oci.monitoring.models.MetricDataDetails(
            namespace=NAMESPACE, compartment_id=meta["compartmentId"], name=name, dimensions=dims,
            datapoints=[oci.monitoring.models.Datapoint(timestamp=now, value=v)]))
    r = client.post_metric_data(oci.monitoring.models.PostMetricDataDetails(metric_data=data))
    if r.data.failed_metrics_count:
        raise RuntimeError("%d metrics refused" % r.data.failed_metrics_count)


def check_step():
    os.makedirs(STATE, exist_ok=True)
    up, rooms, players = check()
    fails = 0 if up else read_fails() + 1
    if fails >= RESTART_AFTER:
        print("gdl-relay-health: no answer %d times in a row; restarting gdl-relay" % fails, flush=True)
        subprocess.run(["systemctl", "restart", "gdl-relay"], timeout=60)
        with open(RESTARTS, "a") as f:
            f.write(datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ") + "\n")
        fails = 0
    elif not up:
        print("gdl-relay-health: no answer (%d in a row)" % fails, flush=True)
    write_fails(fails)
    with open(COUNTS + ".tmp", "w") as f:
        json.dump({"up": up, "rooms": rooms, "players": players}, f)
    os.chmod(COUNTS + ".tmp", 0o644)    # --post reads it as another user
    os.replace(COUNTS + ".tmp", COUNTS)


def post_step():
    try:
        with open(COUNTS) as f:
            c = json.load(f)
        post(bool(c["up"]), int(c["rooms"]), int(c["players"]))
    except Exception as e:  # noqa: BLE001 - the check goes on without Monitoring
        print("gdl-relay-health: posting to Monitoring: %s" % ((str(e).splitlines() or [""])[0] or
                                                               type(e).__name__)[:200], flush=True)


def main():
    args = sys.argv[1:]
    if args not in (["--check"], ["--post"]):
        sys.exit("relay_health: --check or --post")
    (check_step if args == ["--check"] else post_step)()
    return 0


if __name__ == "__main__":
    sys.exit(main())
