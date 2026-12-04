#!/bin/sh
# On the VM, from deploy_relay.py: installs what it copied to /tmp/gdl-deploy
# and (re)starts the relay. Run with sudo. Idempotent.
set -eu
D=/tmp/gdl-deploy
O=/opt/gdl-online

install -d -m 755 "$O"
# The running binary stays as gdl-relay.prev for deploy_relay.py's rollback
# (--rollback, or by itself when the checks after a deploy fail). The same
# binary again keeps the .prev there is.
if [ -x "$O/gdl-relay" ] && ! cmp -s "$D/gdl-relay" "$O/gdl-relay"; then
    cp -p "$O/gdl-relay" "$O/gdl-relay.prev"
fi
install -m 755 "$D/gdl-relay" "$O/gdl-relay.new"
mv -f "$O/gdl-relay.new" "$O/gdl-relay"
install -m 755 "$D/relay_health.py" "$O/relay_health.py"
install -m 644 "$D/gdl-relay.service" /etc/systemd/system/gdl-relay.service
install -m 644 "$D/gdl-relay-health.service" /etc/systemd/system/gdl-relay-health.service
install -m 644 "$D/gdl-relay-health.timer" /etc/systemd/system/gdl-relay-health.timer
install -d -m 755 /etc/systemd/journald.conf.d
install -m 644 "$D/journald-gdl-online.conf" /etc/systemd/journald.conf.d/60-gdl-online.conf
systemctl daemon-reload

# The health check posts to Oracle Monitoring with the oci package, in its
# own venv (made once; a few minutes on a fresh VM).
if [ ! -x "$O/oci-venv/bin/python" ] || ! "$O/oci-venv/bin/python" -c "import oci" 2>/dev/null; then
    echo "vm_install: making the venv for the health check"
    if ! python3 -m venv --help >/dev/null 2>&1 || ! python3 -c "import ensurepip" 2>/dev/null; then
        # needrestart would restart gdl-relay itself: the restart below is ours.
        DEBIAN_FRONTEND=noninteractive NEEDRESTART_SUSPEND=1 apt-get -qq update
        DEBIAN_FRONTEND=noninteractive NEEDRESTART_SUSPEND=1 apt-get -qq install -y python3-venv >/dev/null
    fi
    rm -rf "$O/oci-venv"
    python3 -m venv "$O/oci-venv"
    "$O/oci-venv/bin/pip" install -q --disable-pip-version-check oci
fi

systemctl daemon-reload
systemctl restart systemd-journald
systemctl disable --now gdl-online-echo 2>/dev/null || true
systemctl enable -q gdl-relay
if [ "${1:-}" != "--no-restart" ] || ! systemctl is-active -q gdl-relay; then
    systemctl restart gdl-relay
fi
systemctl enable -q --now gdl-relay-health.timer
rm -rf "$D"
sleep 1
systemctl is-active gdl-relay
