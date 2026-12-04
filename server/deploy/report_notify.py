#!/usr/bin/env python3
"""Sends the report service's alerts, on the VM, once a minute
(gdl-report-notify.timer, as the gdl-report user).

gdl-report writes each alert as a JSON file {"title", "body"} in
/var/lib/gdl-report/outbox. This publishes them, oldest first and at most
MAX_PER_RUN a run, to the Notifications topic gdl-relay-alerts, the same
topic (and so the same email) as the relay's alarms, signed as the instance
(an instance principal, as relay_health.py). A file goes when Oracle took
it and stays for the next run when not. The topic's OCID comes from
/etc/gdl-report/topic, which deploy_report.py writes, so the VM needs only
the publish permission (setup_alerts.py's policy), not one to list topics.

Notifications email is free up to 1,000 mails a month; the service sends at
most one digest per window (an hour by default) plus a daily abuse warning,
and this sends at most MAX_PER_RUN a minute. Never prints message text.
"""
import json
import os
import sys
import urllib.request

OUTBOX = "/var/lib/gdl-report/outbox"
TOPIC_FILE = "/etc/gdl-report/topic"
TOPIC = "gdl-relay-alerts"
MAX_PER_RUN = 3


def say(msg):
    print("gdl-report-notify: " + msg, flush=True)


def instance():
    req = urllib.request.Request("http://169.254.169.254/opc/v2/instance/",
                                 headers={"Authorization": "Bearer Oracle"})
    with urllib.request.urlopen(req, timeout=5) as r:
        return json.load(r)


def pending(outbox):
    try:
        names = sorted(n for n in os.listdir(outbox) if n.endswith(".json") and not n.startswith("."))
    except FileNotFoundError:
        return []
    return [os.path.join(outbox, n) for n in names]


def read_message(path):
    """(title, body), or None for a file that isn't a message."""
    try:
        with open(path, encoding="utf-8") as f:
            m = json.load(f)
        title, body = str(m["title"]), str(m["body"])
    except (OSError, ValueError, KeyError, TypeError):
        return None
    return title[:255], body[:60000]


def topic_id():
    try:
        t = open(TOPIC_FILE).read().strip()
    except OSError:
        t = ""
    return t if t.startswith("ocid1.onstopic.") else None


def publisher():
    import oci  # the venv's (deploy_relay.py installs it)

    meta = instance()
    signer = oci.auth.signers.InstancePrincipalsSecurityTokenSigner()
    region = meta.get("canonicalRegionName") or meta["region"]
    dp = oci.ons.NotificationDataPlaneClient({"region": region}, signer=signer)

    def publish(tid, title, body):
        dp.publish_message(tid, oci.ons.models.MessageDetails(title=title, body=body))
    return publish


def run(outbox, tid, publish, limit=MAX_PER_RUN):
    """Sends up to limit files; returns (sent, failed)."""
    sent = failed = 0
    for path in pending(outbox)[:limit]:
        msg = read_message(path)
        if msg is None:
            say("%s is not a message; removing it" % os.path.basename(path))
            os.remove(path)
            continue
        try:
            publish(tid, *msg)
        except Exception as e:  # noqa: BLE001 - kept for the next run
            say("publishing %s: %s" % (os.path.basename(path), str(e).splitlines()[0][:200]))
            failed += 1
            break
        os.remove(path)
        sent += 1
    return sent, failed


def self_test():
    import tempfile
    with tempfile.TemporaryDirectory() as d:
        for i, m in enumerate([{"title": "a", "body": "1"}, "junk", {"title": "b", "body": "2"},
                               {"title": "c", "body": "3"}, {"title": "d", "body": "4"}]):
            with open(os.path.join(d, "2026%04d-%06d.json" % (i, i)), "w") as f:
                f.write(json.dumps(m) if isinstance(m, dict) else m)
        open(os.path.join(d, ".x.json.tmp"), "w").close()
        got = []
        assert run(d, "t", lambda t, ti, b: got.append(ti)) == (2, 0)  # the junk file went, not counted
        assert got == ["a", "b"], got

        def broken(t, ti, b):
            raise RuntimeError("down")
        assert run(d, "t", broken) == (0, 1)
        assert len(pending(d)) == 2  # kept
        assert run(d, "t", lambda t, ti, b: got.append(ti)) == (2, 0)
        assert got == ["a", "b", "c", "d"] and not pending(d)
    say("self-test passed")
    return 0


def main():
    if "--self-test" in sys.argv:
        return self_test()
    if not pending(OUTBOX):
        return 0
    tid = topic_id()
    if not tid:
        say("no topic OCID in %s (deploy_report.py writes it); keeping the outbox" % TOPIC_FILE)
        return 1
    try:
        publish = publisher()
    except Exception as e:  # noqa: BLE001
        say("signing as the instance: %s" % str(e).splitlines()[0][:200])
        return 1
    sent, failed = run(OUTBOX, tid, publish)
    left = len(pending(OUTBOX))
    if sent or failed:
        say("sent %d to %s, %d failed, %d waiting" % (sent, TOPIC, failed, left))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
