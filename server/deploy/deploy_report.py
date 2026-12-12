#!/usr/bin/env python3
"""Puts the report service (server/report) on the online server's VM, next
to the relay, with Caddy in front for HTTPS, and checks that it answers.

    ~/.oci-cli/Scripts/python.exe server/deploy/deploy_report.py --check        # look, change nothing
    ~/.oci-cli/Scripts/python.exe server/deploy/deploy_report.py
    ~/.oci-cli/Scripts/python.exe server/deploy/deploy_report.py --no-caddy     # the service only

It follows deploy_relay.py's rules for a live server: it refuses while the
relay has rooms open (players would notice the VM busy), it rolls the report
service back to the binary and units it replaced when the new one fails its
health check, and it never restarts, stops or changes gdl-relay.

Run deploy_relay.py first: this uses the venv it makes for the alerts. It
builds server/report for linux/arm64 (--arch amd64 for an E2.1.Micro),
looks up the topic gdl-relay-alerts with this machine's OCI config (the
VM gets its OCID in /etc/gdl-report/topic, so it needs no permission to
list topics), copies the binary, the units and timers, report_notify.py
and the Caddyfile over SSH (vmenv.py), and the install step there:

- makes the system user gdl-report, installs the binary and the notify
  script under /opt/gdl-online and the units under /etc/systemd;
- writes /etc/gdl-report/config.json if there is none (it never replaces
  one: that file is the kill switch);
- installs Caddy from its own apt repository (free, Apache 2.0) once, puts
  the Caddyfile in /etc/caddy, opens TCP 80 and 443 in the VM's iptables;
- (re)starts gdl-report and Caddy and starts the prune, cross-save prune and
  notify timers. An existing config.json without "sync_enabled" means it
  is on.

Oracle's security list must let TCP 80 and 443 in too (README, "The report
service"); Caddy gets the Let's Encrypt certificate itself once the name
points at the VM and both ports answer. Always Free: nothing new in the
account, the service lives on the VM's disk. Never prints the address.
"""
import argparse
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPORT = os.path.join(os.path.dirname(HERE), "report")
sys.path.insert(0, HERE)
import vmenv  # noqa: E402

FILES = ["gdl-report.service", "gdl-report-prune.service", "gdl-report-prune.timer", "gdl-report-notify.service",
         "gdl-report-notify.timer", "gdl-report-sync-prune.service", "gdl-report-sync-prune.timer", "report_notify.py",
         "Caddyfile"]
NAME = "legacy-unbound.duckdns.org"
TOPIC = "gdl-relay-alerts"

CONFIG = """{
 "enabled": true,
 "digest_minutes": 60,
 "abuse_per_day": 100,
 "github": true,
 "sync_enabled": true
}
"""

# The relay's open rooms, from its own status answer (as relay_health.py
# asks it): prints the count, or "down". Never touches the relay.
ROOMS = r"""out=$(/opt/gdl-online/gdl-relay -status 127.0.0.1:47475 2>/dev/null) || { echo down; exit 0; }
echo "$out" | grep -o '[0-9][0-9]* rooms' | head -1 | cut -d' ' -f1
"""

# Runs on the VM with sudo, from the copy folder. Idempotent. The units and
# binary it replaces are kept in $B until the new service passes its health
# check; on a failure they go back (or, on a first install, the service is
# stopped and disabled), and the script exits non-zero.
INSTALL = r"""#!/bin/sh
set -eu
D=/tmp/gdl-report-deploy
O=/opt/gdl-online
B=/var/backups/gdl-report-deploy
UNITS="gdl-report.service gdl-report-prune.service gdl-report-prune.timer gdl-report-notify.service gdl-report-notify.timer gdl-report-sync-prune.service gdl-report-sync-prune.timer"

if [ ! -x "$O/oci-venv/bin/python" ]; then
    echo "report_install: no $O/oci-venv: run deploy_relay.py first" >&2
    exit 1
fi
id gdl-report >/dev/null 2>&1 || useradd --system --no-create-home --home-dir /nonexistent \
    --shell /usr/sbin/nologin gdl-report

# What this replaces, for a roll back.
rm -rf "$B"
install -d -m 700 "$B"
[ ! -e "$O/gdl-report" ] || cp -p "$O/gdl-report" "$B/"
[ ! -e "$O/report_notify.py" ] || cp -p "$O/report_notify.py" "$B/"
for u in $UNITS; do [ ! -e "/etc/systemd/system/$u" ] || cp -p "/etc/systemd/system/$u" "$B/"; done

rollback() {
    echo "report_install: the new service failed its health check; rolling back" >&2
    systemctl stop gdl-report gdl-report-notify.timer gdl-report-prune.timer gdl-report-sync-prune.timer 2>/dev/null || true
    if [ -e "$B/gdl-report" ]; then
        cp -p "$B/gdl-report" "$O/gdl-report"
        [ ! -e "$B/report_notify.py" ] || cp -p "$B/report_notify.py" "$O/report_notify.py"
        for u in $UNITS; do [ ! -e "$B/$u" ] || cp -p "$B/$u" "/etc/systemd/system/$u"; done
        systemctl daemon-reload
        systemctl start gdl-report gdl-report-prune.timer gdl-report-notify.timer gdl-report-sync-prune.timer || true
        echo "report_install: the previous gdl-report is back" >&2
    else
        systemctl disable -q gdl-report gdl-report-prune.timer gdl-report-notify.timer gdl-report-sync-prune.timer 2>/dev/null || true
        echo "report_install: first install: gdl-report is stopped and disabled" >&2
    fi
    exit 1
}

install -m 755 "$D/gdl-report" "$O/gdl-report.new"
mv -f "$O/gdl-report.new" "$O/gdl-report"
install -m 755 "$D/report_notify.py" "$O/report_notify.py"
for u in $UNITS; do
    install -m 644 "$D/$u" "/etc/systemd/system/$u"
done
install -d -m 755 /etc/gdl-report
[ -e /etc/gdl-report/config.json ] || install -m 644 "$D/config.json" /etc/gdl-report/config.json
[ ! -s "$D/topic" ] || install -m 644 "$D/topic" /etc/gdl-report/topic
systemctl daemon-reload
systemctl enable -q gdl-report
systemctl restart gdl-report
systemctl enable -q --now gdl-report-prune.timer gdl-report-notify.timer gdl-report-sync-prune.timer
# The health check: active, and a challenge (or "reports are off") on
# loopback within 10 s.
ok=0
for i in 1 2 3 4 5 6 7 8 9 10; do
    code=$(curl -s -o /dev/null -w '%{http_code}' http://127.0.0.1:8475/v1/challenge || true)
    if systemctl is-active -q gdl-report && { [ "$code" = 200 ] || [ "$code" = 503 ]; }; then
        ok=1
        break
    fi
    sleep 1
done
[ "$ok" = 1 ] || rollback

if [ "${1:-}" != "--no-caddy" ]; then
    if ! command -v caddy >/dev/null 2>&1; then
        echo "report_install: installing Caddy from its apt repository"
        export DEBIAN_FRONTEND=noninteractive NEEDRESTART_SUSPEND=1
        apt-get -qq update
        apt-get -qq install -y debian-keyring debian-archive-keyring apt-transport-https curl gnupg >/dev/null
        curl -1sLf https://dl.cloudsmith.io/public/caddy/stable/gpg.key |
            gpg --batch --yes --dearmor -o /usr/share/keyrings/caddy-stable-archive-keyring.gpg
        curl -1sLf https://dl.cloudsmith.io/public/caddy/stable/debian.deb.txt \
            > /etc/apt/sources.list.d/caddy-stable.list
        apt-get -qq update
        apt-get -qq install -y caddy >/dev/null
    fi
    install -m 644 "$D/Caddyfile" /etc/caddy/Caddyfile
    caddy validate --config /etc/caddy/Caddyfile --adapter caddyfile >/dev/null
    # The image's own firewall rejects what it doesn't know: 80 and 443 go
    # in before its REJECT, once.
    for p in 80 443; do
        if ! iptables -C INPUT -p tcp --dport "$p" -m state --state NEW -j ACCEPT 2>/dev/null; then
            n=$(iptables -L INPUT --line-numbers | awk '/REJECT/{print $1; exit}')
            iptables -I INPUT "${n:-1}" -p tcp --dport "$p" -m state --state NEW -j ACCEPT
        fi
    done
    netfilter-persistent save >/dev/null 2>&1 || true
    systemctl enable -q caddy
    systemctl reload-or-restart caddy
fi
rm -rf "$D"
sleep 1
systemctl is-active gdl-report
"""


def run(args, what, vm=None, **kw):
    print("deploy_report: %s" % what, flush=True)
    r = subprocess.run(args, capture_output=vm is not None, text=True, **kw)
    if vm is not None:
        sys.stdout.write(vm.redact(r.stdout))
        sys.stderr.write(vm.redact(r.stderr))
    if r.returncode != 0:
        sys.exit("deploy_report: %s failed (exit %d)" % (what, r.returncode))
    return r


def topic_ocid():
    """The topic's OCID, from this machine's OCI config; None without one."""
    try:
        import oci
    except ImportError:
        return None
    cfg = oci.config.from_file(os.environ.get("OCI_CONFIG_FILE", oci.config.DEFAULT_LOCATION),
                               os.environ.get("OCI_CONFIG_PROFILE", oci.config.DEFAULT_PROFILE))
    comp = os.environ.get("OCI_COMPARTMENT") or cfg["tenancy"]
    ons = oci.ons.NotificationControlPlaneClient(cfg)
    t = next((t for t in ons.list_topics(comp, name=TOPIC).data if t.lifecycle_state == "ACTIVE"), None)
    return t.topic_id if t else None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    vmenv.add_args(ap)
    ap.add_argument("--arch", default="arm64", choices=["arm64", "amd64"])
    ap.add_argument("--no-caddy", action="store_true", help="install the service only, not Caddy or its ports")
    ap.add_argument("--no-public-check", action="store_true", help="skip asking https://%s/v1/challenge" % NAME)
    ap.add_argument("--check", action="store_true",
                    help="only look: the VM answers, the relay's rooms, the report service's state; change nothing")
    a = ap.parse_args()
    vm = vmenv.VM(a)

    # As deploy_relay.py: never while players are in rooms.
    r = run(vm.ssh(ROOMS), "asking the relay how many rooms are open", vm)
    rooms = r.stdout.strip()
    r = run(vm.ssh("systemctl is-active gdl-report || true"), "asking for the report service's state", vm)
    print("deploy_report: relay rooms open: %s; gdl-report: %s" % (rooms or "?", r.stdout.strip() or "?"))
    if a.check:
        return
    if rooms != "0":
        sys.exit("deploy_report: the relay %s; deploy when no rooms are open (--check shows it)"
                 % ("isn't answering" if rooms in ("", "down") else "has %s rooms open" % rooms))

    tid = topic_ocid()
    if not tid:
        print("deploy_report: no topic %s found (run setup_alerts.py, with ~/.oci-cli's Python); alerts "
              "stay in the VM's outbox until one is" % TOPIC)
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "gdl-report")
        env = dict(os.environ, GOOS="linux", GOARCH=a.arch, CGO_ENABLED="0")
        run(["go", "build", "-trimpath", "-o", exe, "."], "building gdl-report for linux/%s" % a.arch,
            cwd=REPORT, env=env)
        extra = []
        for name, text in (("config.json", CONFIG), ("topic", (tid or "") + "\n"),
                           ("report_install.sh", INSTALL)):
            p = os.path.join(tmp, name)
            with open(p, "w", newline="\n") as f:
                f.write(text)
            extra.append(p)
        run(vm.ssh("rm -rf /tmp/gdl-report-deploy && mkdir -m 700 /tmp/gdl-report-deploy"), "reaching the VM", vm)
        run(vm.scp([exe] + [os.path.join(HERE, f) for f in FILES] + extra, "/tmp/gdl-report-deploy/"),
            "copying to the VM", vm)
    run(vm.ssh("sudo sh /tmp/gdl-report-deploy/report_install.sh" + (" --no-caddy" if a.no_caddy else "")),
        "installing and starting the service (rolled back if its health check fails)", vm)
    r = run(vm.ssh("curl -s -o /dev/null -w '%{http_code}' http://127.0.0.1:8475/v1/challenge"),
            "asking the service on the VM for a challenge", vm)
    if r.stdout.strip() != "200":
        sys.exit("deploy_report: the service on the VM answered %s" % r.stdout.strip())
    if not a.no_caddy and not a.no_public_check:
        import urllib.request
        try:
            with urllib.request.urlopen("https://%s/v1/challenge" % NAME, timeout=20) as resp:
                print("deploy_report: https://%s/v1/challenge answered %d" % (NAME, resp.status))
        except Exception as e:  # noqa: BLE001 - the certificate can take a minute
            print("deploy_report: https://%s/v1/challenge: %s (TCP 80 and 443 in the security list? "
                  "the certificate can take a minute)" % (NAME, vm.redact(str(e))[:200]))
    print("deploy_report: gdl-report is serving behind Caddy")


if __name__ == "__main__":
    main()
