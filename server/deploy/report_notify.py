#!/usr/bin/env python3
"""Sends the report service's alerts, on the VM, once a minute
(gdl-report-notify.timer, as the gdl-report user).

gdl-report writes each alert as a JSON file {"title", "body"} in
/var/lib/gdl-report/outbox. This publishes them, oldest first and at most
MAX_PER_RUN a run, to the Notifications topic gdl-relay-alerts, the same
topic (and so the same email) as the relay's alarms, signed as the instance
(an instance principal, as relay_health.py). A file goes when Oracle took
it. When Oracle can't be reached, is busy or turns the VM away, all of them
stay for the next run. A message Oracle won't take is tried TRIES times, a
run apart, then set aside in outbox/refused (the newest KEEP_REFUSED), and
never holds up the ones behind it. The topic's OCID comes from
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
TRIES = 3
KEEP_REFUSED = 20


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


def why(e):
    """An error's first line, short; its type when it says nothing."""
    return ((str(e).splitlines() or [""])[0] or type(e).__name__)[:200]


def message_refused(e):
    """True when it is this message that can't be sent: Oracle calls it bad
    or too large, or the oci package can't send it at all. False when any
    message would fail now: no connection, a timeout, Oracle busy or down,
    or the VM not allowed to publish (401, 403, 404)."""
    status = getattr(e, "status", None)
    if isinstance(status, int):
        return status in (400, 413, 422)
    return not isinstance(e, OSError)   # requests' and urllib's errors are OSErrors


def read_tries(outbox):
    try:
        with open(os.path.join(outbox, ".tries"), encoding="utf-8") as f:
            return {str(k): int(v) for k, v in json.load(f).items()}
    except (OSError, ValueError, TypeError, AttributeError):
        return {}


def write_tries(outbox, tries):
    path = os.path.join(outbox, ".tries")
    if not tries:
        if os.path.exists(path):
            os.remove(path)
        return
    with open(path + ".tmp", "w", encoding="utf-8") as f:
        json.dump(tries, f)
    os.replace(path + ".tmp", path)


def set_aside(outbox, path):
    refused = os.path.join(outbox, "refused")
    os.makedirs(refused, mode=0o700, exist_ok=True)
    os.replace(path, os.path.join(refused, os.path.basename(path)))
    for old in pending(refused)[:-KEEP_REFUSED]:
        os.remove(old)


def run(outbox, tid, publish, limit=MAX_PER_RUN):
    """Sends up to limit files; returns (sent, failed)."""
    sent = failed = tried = 0
    tries = read_tries(outbox)
    for path in pending(outbox):
        if tried >= limit:
            break
        name = os.path.basename(path)
        msg = read_message(path)
        if msg is None:
            say("%s is not a message; removing it" % name)
            os.remove(path)
            continue
        tried += 1
        try:
            publish(tid, *msg)
        except Exception as e:  # noqa: BLE001 - kept, or set aside
            say("publishing %s: %s" % (name, why(e)))
            failed += 1
            if not message_refused(e):
                break
            tries[name] = tries.get(name, 0) + 1
            if tries[name] >= TRIES:
                set_aside(outbox, path)
                say("%s was refused %d times; set aside in refused/" % (name, tries[name]))
            continue
        os.remove(path)
        sent += 1
    left = {os.path.basename(p) for p in pending(outbox)}
    write_tries(outbox, {n: c for n, c in tries.items() if n in left})
    return sent, failed


def self_test():
    import tempfile
    global say
    shown, say = say, lambda msg: None      # the failures below are meant
    with tempfile.TemporaryDirectory() as d:
        for i, m in enumerate([{"title": "a", "body": "1"}, "junk", {"title": "b", "body": "2"},
                               {"title": "c", "body": "3"}, {"title": "d", "body": "4"}]):
            with open(os.path.join(d, "2026%04d-%06d.json" % (i, i)), "w") as f:
                f.write(json.dumps(m) if isinstance(m, dict) else m)
        open(os.path.join(d, ".x.json.tmp"), "w").close()
        got = []
        assert run(d, "t", lambda t, ti, b: got.append(ti), limit=2) == (2, 0)  # the junk file went, not counted
        assert got == ["a", "b"], got

        # Oracle away, busy, or the VM not allowed: the first failure ends
        # the run, and every file stays, however often it happens.
        class Service(Exception):
            def __init__(self, status):
                super().__init__("status %d" % status)
                self.status = status

        def failing(e):
            def publish(t, ti, b):
                raise e
            return publish
        for e in (ConnectionError("down"), TimeoutError(), Service(401), Service(404), Service(429), Service(500),
                  Service(503)):
            for _ in range(TRIES + 1):
                assert run(d, "t", failing(e)) == (0, 1), e
            assert len(pending(d)) == 2 and not os.path.exists(os.path.join(d, ".tries")), e

        # One message Oracle won't take: the others go at once; it gets TRIES
        # runs, then is set aside.
        for n in ("e", "f"):
            with open(os.path.join(d, "20270101-%s.json" % n), "w") as f:
                json.dump({"title": n, "body": "x"}, f)

        def picky(t, ti, b):
            if ti == "c":
                raise Service(400)
            got.append(ti)
        assert run(d, "t", picky, limit=9) == (3, 1)
        assert got == ["a", "b", "d", "e", "f"] and len(pending(d)) == 1, got
        for _ in range(TRIES - 1):
            assert run(d, "t", picky) == (0, 1)
        assert run(d, "t", picky) == (0, 0) and not pending(d)
        assert len(pending(os.path.join(d, "refused"))) == 1 and not os.path.exists(os.path.join(d, ".tries"))

        # Every file refused (the oci package failing on each): none lost,
        # the newest KEEP_REFUSED kept.
        for i in range(KEEP_REFUSED + 3):
            with open(os.path.join(d, "2028-%03d.json" % i), "w") as f:
                json.dump({"title": str(i), "body": "x"}, f)
        for _ in range(TRIES):
            run(d, "t", failing(ValueError("can't encode")), limit=99)
        kept = [os.path.basename(p) for p in pending(os.path.join(d, "refused"))]
        assert not pending(d) and len(kept) == KEEP_REFUSED and kept[-1] == "2028-%03d.json" % (KEEP_REFUSED + 2)
    shown("self-test passed")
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
        say("signing as the instance: %s" % why(e))
        return 1
    sent, failed = run(OUTBOX, tid, publish)
    left = len(pending(OUTBOX))
    if sent or failed:
        say("sent %d to %s, %d failed, %d waiting" % (sent, TOPIC, failed, left))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
