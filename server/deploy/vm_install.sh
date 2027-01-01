#!/bin/sh
# On the VM, from deploy_relay.py: installs what it copied to /tmp/gdl-deploy
# and (re)starts the relay. Run with sudo. Idempotent.
set -eu
D=/tmp/gdl-deploy
O=/opt/gdl-online

install -d -m 755 "$O"
U=/etc/systemd/system/gdl-relay.service
# The running binary and its unit stay as gdl-relay.prev and
# gdl-relay.service.prev for deploy_relay.py's rollback (--rollback, or by
# itself when the deploy or the checks after it fail). The same two again
# keep the .prev there are.
if [ -x "$O/gdl-relay" ] && [ -e "$U" ] &&
    ! { cmp -s "$D/gdl-relay" "$O/gdl-relay" && cmp -s "$D/gdl-relay.service" "$U"; }; then
    cp -p "$O/gdl-relay" "$O/gdl-relay.prev"
    cp -p "$U" "$O/gdl-relay.service.prev"
fi
install -m 755 "$D/gdl-relay" "$O/gdl-relay.new"
mv -f "$O/gdl-relay.new" "$O/gdl-relay"
install -m 755 "$D/relay_health.py" "$O/relay_health.py"
install -m 644 "$D/gdl-relay.service" "$U"
install -m 644 "$D/gdl-relay-health.service" /etc/systemd/system/gdl-relay-health.service
install -m 644 "$D/gdl-relay-health.timer" /etc/systemd/system/gdl-relay-health.timer
install -d -m 755 /var/lib/gdl-relay-health
install -d -m 755 /etc/systemd/journald.conf.d
install -m 644 "$D/journald-gdl-online.conf" /etc/systemd/journald.conf.d/60-gdl-online.conf
systemctl daemon-reload

# The health check and the report service's alerts use Oracle's oci package,
# in its own venv: the versions and files oci-requirements.txt lists, no
# others (pip checks each file's hash). When the list changes, a new venv is
# made beside the one in use, which serves until the new one works.
V="$O/oci-venv"
if ! cmp -s "$D/oci-requirements.txt" "$V/oci-requirements.txt" || ! "$V/bin/python" -c "import oci" 2>/dev/null; then
    echo "vm_install: making the venv for the health check (a few minutes)"
    if ! python3 -m venv --help >/dev/null 2>&1 || ! python3 -c "import ensurepip" 2>/dev/null; then
        # needrestart would restart gdl-relay itself: the restart below is ours.
        DEBIAN_FRONTEND=noninteractive NEEDRESTART_SUSPEND=1 apt-get -qq update
        DEBIAN_FRONTEND=noninteractive NEEDRESTART_SUSPEND=1 apt-get -qq install -y python3-venv >/dev/null
    fi
    rm -rf "$V.new"
    if python3 -m venv "$V.new" &&
        "$V.new/bin/python" -m pip install -q --disable-pip-version-check --no-cache-dir --only-binary=:all: \
            --require-hashes -r "$D/oci-requirements.txt" &&
        "$V.new/bin/python" -c "import oci"; then
        install -m 644 "$D/oci-requirements.txt" "$V.new/oci-requirements.txt"
        rm -rf "$V"
        mv "$V.new" "$V"
    elif "$V/bin/python" -c "import oci" 2>/dev/null; then
        rm -rf "$V.new"
        echo "vm_install: the new venv failed (above); keeping the one there is" >&2
    else
        echo "vm_install: no working venv for the health check (above)" >&2
        exit 1
    fi
fi

systemctl daemon-reload
systemctl restart systemd-journald
# The relay takes the placeholder echo's place for good.
systemctl disable --now gdl-online-echo 2>/dev/null || true
rm -f /etc/systemd/system/gdl-online-echo.service "$O/udp_echo.py"
systemctl enable -q gdl-relay
if [ "${1:-}" != "--no-restart" ] || ! systemctl is-active -q gdl-relay; then
    systemctl restart gdl-relay
fi
systemctl enable -q --now gdl-relay-health.timer
rm -rf "$D"
[ ! -e /run/reboot-required ] ||
    echo "vm_install: the VM's updates need a restart (sudo reboot, when no one is playing)"
sleep 1
systemctl is-active gdl-relay
