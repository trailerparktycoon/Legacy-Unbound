#!/bin/sh
# Builds tools/scripts/netfuzz/fuzz_net.c with AddressSanitizer and UBSan
# and runs it (docs/online.md, "Hardening"). Linux or WSL, gcc or clang.
#
#   sh tools/scripts/netfuzz/netfuzz.sh [seconds]      (default 600)
#
# With clang it builds a libFuzzer target instead and runs that, with its
# corpus in scratch/netfuzz/corpus. Output in scratch/netfuzz/.
set -e
SECS=${1:-600}
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
OUT=$ROOT/scratch/netfuzz
mkdir -p "$OUT/corpus"
cd "$ROOT"
FLAGS="-g -O1 -std=gnu11 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all \
 -Itools/scripts/natbox/sdlshim -Iinclude -Isrc/platform/xdk/xapi -DGDL_NET_BUILD=\"netfuzz\" -w"
X=src/platform/xdk/xapi
SRC="tools/scripts/netfuzz/fuzz_net.c $X/net_chat.c $X/net_log.c $X/net_sim.c $X/net_who.c $X/net_wire.c"
if [ "${CC:-}" = clang ] || { [ -z "${CC:-}" ] && command -v clang >/dev/null 2>&1; }; then
    clang $FLAGS $SRC -o "$OUT/fuzz_net_seeds"
    "$OUT/fuzz_net_seeds" seeds "$OUT/corpus"
    clang $FLAGS -fsanitize=fuzzer -DFUZZ_LIBFUZZER $SRC -o "$OUT/fuzz_net"
    exec "$OUT/fuzz_net" -max_total_time="$SECS" -max_len=4096 "$OUT/corpus"
fi
gcc $FLAGS $SRC -o "$OUT/fuzz_net"
ASAN_OPTIONS=detect_leaks=0:abort_on_error=1 UBSAN_OPTIONS=print_stacktrace=1 "$OUT/fuzz_net" "$SECS"
