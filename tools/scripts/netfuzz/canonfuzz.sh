#!/bin/sh
# Builds tools/scripts/netfuzz/fuzz_canon.c with AddressSanitizer and UBSan
# and runs it (docs/livecopy.md, "What a console refuses"). Linux or WSL,
# gcc or clang (CC). No game files.
#
#   sh tools/scripts/netfuzz/canonfuzz.sh [seconds [seed]]      (default 600)
#
# The program goes to scratch/canonfuzz/.
set -e
SECS=${1:-600}
TOP=$(cd "$(dirname "$0")/../../.." && pwd)
OUT=$TOP/scratch/canonfuzz
mkdir -p "$OUT"
cd "$TOP"
FLAGS="-g -O1 -std=gnu11 -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv -fsanitize=address,undefined \
 -fno-sanitize-recover=all -D_GNU_SOURCE -Iinclude -include include/port_compat.h -w"
${CC:-gcc} $FLAGS tools/scripts/netfuzz/fuzz_canon.c -o "$OUT/fuzz_canon"
ASAN_OPTIONS=abort_on_error=1 UBSAN_OPTIONS=print_stacktrace=1 "$OUT/fuzz_canon" "$SECS" ${2:+"$2"}
