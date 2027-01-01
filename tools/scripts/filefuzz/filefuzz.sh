#!/bin/sh
# Fuzzes the code that reads players' files, under AddressSanitizer and
# UBSan (docs/file-safety.md). Linux or WSL. No game files needed: each
# target makes its own small seeds.
#
#   sh tools/scripts/filefuzz/filefuzz.sh <target>|all [seconds]   (default 60 each)
#
# A target is fuzz_<target>.c here. Lines in it that start with
# " * SOURCES:" name the port's files it links, and " * FLAGS:" extra
# compiler flags. clang builds a libFuzzer target, with its corpus in
# scratch/filefuzz/<target>/corpus; without it, gcc and standalone.c's own
# mutating loop. A finding stays in scratch/filefuzz/<target>/; run
# <target>/run <file> to repeat it.
set -e
HERE=tools/scripts/filefuzz
cd "$(dirname "$0")/../../.."
SECS=${2:-60}
[ -n "${1:-}" ] || { echo "usage: $0 <target>|all [seconds]"; ls $HERE/fuzz_*.c | sed 's/.*fuzz_\(.*\)\.c/  \1/'; exit 2; }
if [ "$1" = all ]; then
    for f in $HERE/fuzz_*.c; do
        t=$(basename "$f" .c)
        sh $HERE/filefuzz.sh "${t#fuzz_}" "$SECS"
    done
    exit 0
fi
SRC=$HERE/fuzz_$1.c
[ -f "$SRC" ] || { echo "no target $1"; exit 2; }
OUT=scratch/filefuzz/$1
mkdir -p "$OUT/corpus" "$OUT/tmp"
SOURCES=$(sed -n 's/^ \* SOURCES://p' "$SRC" | tr -d '\r')
EXTRA=$(sed -n 's/^ \* FLAGS://p' "$SRC" | tr -d '\r')
if [ -z "${CC:-}" ]; then
    if command -v clang >/dev/null 2>&1; then CC=clang; else CC=gcc; fi
fi
SAN="-fsanitize=address,undefined -fno-sanitize-recover=all"
FLAGS="-g -O1 -std=gnu11 -fno-omit-frame-pointer $SAN -Iinclude -I$HERE -w"
export ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1:abort_on_error=1}
export UBSAN_OPTIONS=${UBSAN_OPTIONS:-print_stacktrace=1}
export TMPDIR=$PWD/$OUT/tmp
echo "== $1"
# shellcheck disable=SC2086
$CC $FLAGS $EXTRA "$SRC" $SOURCES $HERE/standalone.c -o "$OUT/run" $(sed -n 's/^ \* LIBS://p' "$SRC" | tr -d '\r')
"$OUT/run" --seeds "$OUT/corpus"
if [ "$CC" = clang ]; then
    # shellcheck disable=SC2086
    clang $FLAGS $EXTRA -fsanitize=fuzzer "$SRC" $SOURCES -o "$OUT/fuzz" $(sed -n 's/^ \* LIBS://p' "$SRC" | tr -d '\r')
    "$OUT/fuzz" -max_total_time="$SECS" -timeout=10 -rss_limit_mb=2048 -max_len=${FILEFUZZ_LEN:-131072} \
        -print_final_stats=1 -verbosity=0 -artifact_prefix="$OUT/" "$OUT/corpus"
else
    FILEFUZZ_LAST=$OUT/last-input "$OUT/run" --run "$SECS"
fi
