#!/bin/sh
# Builds what natbox.sh runs, into scratch/natbox/ (docs/online.md,
# "NAT-in-a-box"): the probe (the game's own net.c and net_wire.c for
# Linux, without the game or SDL) with gcc, and gdl-relay for Linux with Go
# when it is on the PATH (or GDL_RELAY_LINUX names a built one).
set -e
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
OUT=$ROOT/scratch/natbox
mkdir -p "$OUT"
cd "$ROOT"
gcc -O1 -Wall -Wno-unused-function -Wno-format-truncation -std=gnu11 -Itools/scripts/natbox/sdlshim -Iinclude \
    -Isrc/platform/xdk/xapi -DGDL_NET_BUILD='"natbox"' tools/scripts/natbox/probe.c \
    src/platform/xdk/xapi/net.c src/platform/xdk/xapi/net_wire.c -o "$OUT/probe"
echo "natbox: built $OUT/probe"
if [ -n "$GDL_RELAY_LINUX" ]; then
    cp "$GDL_RELAY_LINUX" "$OUT/gdl-relay"
elif command -v go >/dev/null 2>&1; then
    (cd server && CGO_ENABLED=0 go build -o "$OUT/gdl-relay" .)
fi
[ -x "$OUT/gdl-relay" ] || { echo "natbox: no gdl-relay; build one with GOOS=linux and set GDL_RELAY_LINUX" >&2; exit 1; }
echo "natbox: built $OUT/gdl-relay"
