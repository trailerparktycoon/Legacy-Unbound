#!/usr/bin/env python3
"""Puts the report service (server/report) on the online server's VM, next
to the relay, with Caddy in front for HTTPS, and checks that it answers.

    ~/.oci-cli/Scripts/python.exe server/deploy/deploy_report.py --check        # look, change nothing
    ~/.oci-cli/Scripts/python.exe server/deploy/deploy_report.py
    ~/.oci-cli/Scripts/python.exe server/deploy/deploy_report.py --no-caddy     # the service only

It follows deploy_relay.py's rules for a live server: it refuses while the
relay has rooms open (players would notice the VM busy), it rolls the report
service back to the binary and units it replaced when the new one fails its
health check, it puts Caddy's previous configuration back when Caddy doesn't
answer with the new one, and it never restarts, stops or changes gdl-relay.

Run deploy_relay.py first: this uses the venv it makes for the alerts. It
builds server/report for linux/arm64 (--arch amd64 for an E2.1.Micro),
warns when this machine's Go is too old for security fixes
(vmenv.GO_FIXED), looks up the topic gdl-relay-alerts with this machine's
OCI config (the VM gets its OCID in /etc/gdl-report/topic, so it needs no permission to
list topics), copies the binary, the units and timers, report_notify.py
and the Caddyfile over SSH (vmenv.py), and the install step there:

- makes the system user gdl-report, installs the binary and the notify
  script under /opt/gdl-online and the units under /etc/systemd;
- writes /etc/gdl-report/config.json if there is none (it never replaces
  one: that file is the kill switch);
- installs Caddy from its own apt repository (free, Apache 2.0), or upgrades
  the one there, lets unattended-upgrades keep it up to date between deploys
  (apt-gdl-online-caddy.conf), puts the Caddyfile in /etc/caddy and Caddy's
  memory cap and sandbox (caddy-gdl-online.conf) over its unit, opens TCP 80
  and 443 in the VM's iptables;
- restarts gdl-report and Caddy (its admin API is off, so it takes a new
  Caddyfile by a restart) and starts the prune, cross-save prune and notify
  timers. An existing config.json without "sync_enabled" means it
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
         "Caddyfile", "caddy-gdl-online.conf", "apt-gdl-online-caddy.conf"]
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
# stopped and disabled), and the script exits non-zero. Caddy's part is the
# same: its new Caddyfile must pass "caddy validate" before it replaces the
# old one, and the old one goes back if Caddy doesn't answer with the new.
INSTALL = r"""#!/bin/sh
set -eu
D=/tmp/gdl-report-deploy
O=/opt/gdl-online
B=/var/backups/gdl-report-deploy
CD=/etc/systemd/system/caddy.service.d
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
        systemctl reset-failed gdl-report 2>/dev/null || true
        systemctl start gdl-report gdl-report-prune.timer gdl-report-notify.timer gdl-report-sync-prune.timer || true
        echo "report_install: the previous gdl-report is back" >&2
    else
        systemctl disable -q gdl-report gdl-report-prune.timer gdl-report-notify.timer gdl-report-sync-prune.timer 2>/dev/null || true
        echo "report_install: first install: gdl-report is stopped and disabled" >&2
    fi
    exit 1
}

# Restarts Caddy and says if it serves: active, and any HTTP answer on port
# 80 (the redirect to HTTPS), within 10 s. A restart, not a reload: a reload
# goes through the admin API, which the Caddyfile turns off.
caddy_up() {
    # systemd refuses a sixth start in 10 seconds; count from here.
    systemctl reset-failed caddy 2>/dev/null || true
    systemctl restart caddy || return 1
    for i in 1 2 3 4 5 6 7 8 9 10; do
        code=$(curl -s -m 5 -o /dev/null -w '%{http_code}' http://127.0.0.1/ || true)
        if systemctl is-active -q caddy && [ "$code" != 000 ]; then
            return 0
        fi
        sleep 1
    done
    return 1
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
    export DEBIAN_FRONTEND=noninteractive NEEDRESTART_SUSPEND=1
    if ! command -v caddy >/dev/null 2>&1; then
        echo "report_install: installing Caddy from its apt repository"
        apt-get -qq update
        apt-get -qq install -y -o DPkg::Lock::Timeout=120 debian-keyring debian-archive-keyring \
            apt-transport-https curl gnupg >/dev/null
        # One step at a time (sh doesn't see a failure inside a pipe): a
        # download that fails or is cut short, or a file that isn't a key or
        # a source, stops here with nothing installed.
        curl -1sSfL --retry 3 -o "$D/caddy.asc" https://dl.cloudsmith.io/public/caddy/stable/gpg.key
        gpg --batch --yes --dearmor -o "$D/caddy.gpg" "$D/caddy.asc"
        gpg --batch --show-keys --with-colons "$D/caddy.gpg" >"$D/caddy.keys"
        grep -q '^pub:' "$D/caddy.keys"
        curl -1sSfL --retry 3 -o "$D/caddy.list" https://dl.cloudsmith.io/public/caddy/stable/debian.deb.txt
        grep -q '^deb .*signed-by=.*https://dl.cloudsmith.io/public/caddy/stable/' "$D/caddy.list"
        install -m 644 "$D/caddy.gpg" /usr/share/keyrings/caddy-stable-archive-keyring.gpg
        install -m 644 "$D/caddy.list" /etc/apt/sources.list.d/caddy-stable.list
        apt-get -qq update
        apt-get -qq install -y -o DPkg::Lock::Timeout=120 caddy >/dev/null
    else
        # The newest Caddy on every deploy; the VM installs its updates
        # between deploys too (52gdl-online-caddy). Our Caddyfile stays. No
        # network, or a failed upgrade, leaves the Caddy there is.
        { apt-get -qq update && apt-get -qq install -y --only-upgrade -o DPkg::Lock::Timeout=120 \
            -o Dpkg::Options::=--force-confdef -o Dpkg::Options::=--force-confold caddy >/dev/null; } ||
            echo "report_install: Caddy was not upgraded (above); going on with the one there is" >&2
    fi
    echo "report_install: Caddy $(caddy version | cut -d' ' -f1)"
    install -m 644 "$D/apt-gdl-online-caddy.conf" /etc/apt/apt.conf.d/52gdl-online-caddy
    # The new Caddyfile is tried where it was copied; the one in use stays
    # until it passes.
    if ! XDG_DATA_HOME="$D/caddy" XDG_CONFIG_HOME="$D/caddy" caddy validate \
        --config "$D/Caddyfile" --adapter caddyfile >"$D/validate.log" 2>&1; then
        tail -n 1 "$D/validate.log" >&2
        echo "report_install: the new Caddyfile is not valid; Caddy goes on with the one it has" >&2
        exit 1
    fi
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
    [ ! -e /etc/caddy/Caddyfile ] || cp -p /etc/caddy/Caddyfile "$B/"
    [ ! -e "$CD/60-gdl-online.conf" ] || cp -p "$CD/60-gdl-online.conf" "$B/"
    install -m 644 "$D/Caddyfile" /etc/caddy/Caddyfile
    install -d -m 755 "$CD"
    install -m 644 "$D/caddy-gdl-online.conf" "$CD/60-gdl-online.conf"
    systemctl daemon-reload
    if ! caddy_up; then
        echo "report_install: Caddy doesn't answer with the new configuration; putting the old one back" >&2
        journalctl -u caddy -n 5 --no-pager -o cat >&2 || true
        [ ! -e "$B/Caddyfile" ] || cp -p "$B/Caddyfile" /etc/caddy/Caddyfile
        if [ -e "$B/60-gdl-online.conf" ]; then
            cp -p "$B/60-gdl-online.conf" "$CD/60-gdl-online.conf"
        else
            rm -f "$CD/60-gdl-online.conf"
        fi
        systemctl daemon-reload
        if caddy_up; then
            echo "report_install: Caddy is back with the previous configuration" >&2
        else
            echo "report_install: Caddy doesn't answer with the previous configuration either" >&2
        fi
        exit 1
    fi
fi
rm -rf "$D"
[ ! -e /run/reboot-required ] ||
    echo "report_install: the VM's updates need a restart (sudo reboot, when no one is playing)"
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
        go = vmenv.go_version(REPORT)
        if vmenv.go_warning(go):
            print("deploy_report: WARNING: " + vmenv.go_warning(go), flush=True)
        run(["go", "build", "-trimpath", "-o", exe, "."],
            "building gdl-report for linux/%s with %s" % (a.arch, go or "go"), cwd=REPORT, env=env)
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
