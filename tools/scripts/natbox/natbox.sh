#!/bin/sh
# NAT-in-a-box (docs/online.md): the server and two consoles, each console
# behind its own NAT router, all in Linux network namespaces. Run as root
# (WSL: wsl -u root), with nftables and iproute2, after build.sh.
#
#   natbox.sh [all|cone|restricted|symmetric] [frames]   (all: the three, the default)
#
#   srv   192.0.2.1 ---+
#   natA  192.0.2.2 ---+--- bridge (the "internet", in ns nb-inet)
#   natB  192.0.2.3 ---+
#   A     198.51.100.2 behind natA (198.51.100.1);  B 203.0.113.2 behind natB (203.0.113.1)
#
# cone: full cone (the port kept, anything from anywhere let in to it);
# restricted: port-restricted (Linux masquerade: one port per inside
# socket, only from where it sent to); symmetric: a new random port for
# every destination (masquerade fully-random). Each router drops what comes
# unasked to its own UDP ports, as a home router's firewall does; without
# that, a punch that arrives before the inside console has sent leaves a
# conntrack entry for the router itself, which takes the port the
# console's own answer then needs, and no direct path opens.
set -e
TYPE=${1:-all}
FRAMES=${2:-300}
if [ "$TYPE" = all ]; then
    fail=0
    for t in cone restricted symmetric; do
        sh "$0" $t "$FRAMES" || fail=1
    done
    exit $fail
fi
case $TYPE in
cone | restricted) WANT=direct ;;
symmetric) WANT=relayed ;;
esac
BIN=$(cd "$(dirname "$0")/../../.." && pwd)/scratch/natbox
OUT=$BIN/$TYPE
rm -rf "$OUT"
mkdir -p "$OUT"

cleanup() {
    for n in nb-srv nb-natA nb-natB nb-A nb-B nb-inet; do
        ip netns pids $n 2>/dev/null | xargs -r kill 2>/dev/null || true
        ip netns del $n 2>/dev/null || true
    done
}
cleanup
trap cleanup EXIT

for n in nb-inet nb-srv nb-natA nb-natB nb-A nb-B; do
    ip netns add $n
    ip -n $n link set lo up
done
ip -n nb-inet link add nbbr type bridge
ip -n nb-inet link set nbbr up

# ns, its address on the bridge
wan() {
    ip link add nbw-$1 type veth peer name nbx-$1
    ip link set nbw-$1 netns nb-inet
    ip link set nbx-$1 netns nb-$1
    ip -n nb-$1 link set nbx-$1 name wan
    ip -n nb-inet link set nbw-$1 master nbbr up
    ip -n nb-$1 addr add $2/24 dev wan
    ip -n nb-$1 link set wan up
}
wan srv 192.0.2.1
wan natA 192.0.2.2
wan natB 192.0.2.3

# router, console, inside net (its first three numbers)
inside() {
    ip link add nbl-$1 type veth peer name nbe-$2
    ip link set nbl-$1 netns nb-$1
    ip link set nbe-$2 netns nb-$2
    ip -n nb-$1 link set nbl-$1 name lan
    ip -n nb-$2 link set nbe-$2 name eth0
    ip -n nb-$1 addr add $3.1/24 dev lan
    ip -n nb-$1 link set lan up
    ip -n nb-$2 addr add $3.2/24 dev eth0
    ip -n nb-$2 link set eth0 up
    ip -n nb-$2 route add default via $3.1
    ip netns exec nb-$1 sysctl -qw net.ipv4.ip_forward=1
}
inside natA A 198.51.100
inside natB B 203.0.113

# router, its public address, the console inside
nat() {
    case $TYPE in
    cone) post="oifname \"wan\" snat to $2"; pre="iifname \"wan\" udp dport 1024-65535 dnat to $3" ;;
    restricted) post="oifname \"wan\" masquerade"; pre="" ;;
    symmetric) post="oifname \"wan\" masquerade fully-random"; pre="" ;;
    *) echo "natbox: cone, restricted or symmetric" >&2; exit 2 ;;
    esac
    ip netns exec nb-$1 nft -f - <<EOF
table ip nat {
    chain pre {
        type nat hook prerouting priority -100;
        $pre
    }
    chain post {
        type nat hook postrouting priority 100;
        $post
    }
}
table inet filter {
    chain input {
        type filter hook input priority 0;
        iifname "wan" udp dport 1024-65535 drop
    }
}
EOF
}
nat natA 192.0.2.2 198.51.100.2
nat natB 192.0.2.3 203.0.113.2

ip netns exec nb-srv "$BIN/gdl-relay" -listen 192.0.2.1:47475 -log-every 2s >"$OUT/relay.log" 2>&1 &
sleep 0.5
common="GDL_NET_SERVER=192.0.2.1:47475 GDL_NET_PACE=0 FRAMES=$FRAMES"
ip netns exec nb-A env $common GDL_NET=host-online GDL_NET_PLAYERS=2 GDL_USER_DIR="$OUT/userA" \
    "$BIN/probe" >"$OUT/A.log" 2>&1 &
pa=$!
ip netns exec nb-B env $common GDL_NET=join-online GDL_NET_ROOM_FILE="$OUT/A.log" GDL_USER_DIR="$OUT/userB" \
    "$BIN/probe" >"$OUT/B.log" 2>&1 &
pb=$!
ra=0; rb=0
wait $pa || ra=$?
wait $pb || rb=$?
sleep 2.5
echo "== $TYPE: host exit $ra, joiner exit $rb"
grep -hE "direct path|relayed|round trip|delay [0-9]|frames$|no session|doesn't answer" "$OUT/A.log" "$OUT/B.log" | sed 's/^/  /'
grep -h "gdl-relay:" "$OUT/relay.log" | tail -1 | sed 's/^/  /'
# Both sides of the link, as each logged it.
got=relayed
if grep -q "a direct path" "$OUT/A.log" && grep -q "a direct path" "$OUT/B.log"; then
    got=direct
fi
if [ $ra -ne 0 ] || [ $rb -ne 0 ] || ! grep -q "^probe: $FRAMES frames" "$OUT/A.log"; then
    echo "natbox: $TYPE: FAIL, the session didn't finish"
    exit 1
fi
if [ $got != $WANT ]; then
    echo "natbox: $TYPE: FAIL, $got (expected $WANT)"
    exit 1
fi
echo "natbox: $TYPE: ok, $got"
