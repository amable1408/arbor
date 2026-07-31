#!/usr/bin/env bash
# Build & run the arbor --from-file fuzzer (clang libFuzzer, ASan/UBSan/LSan).
# Usage: bash test/fuzz/run_fuzz.sh [seconds]   (default 60). Run from anywhere.
set -u

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT" || exit 1
RUN_SECONDS=${1:-60}

if ! command -v clang >/dev/null 2>&1; then
    echo "clang (with libFuzzer) is required for fuzzing." >&2
    exit 1
fi

DEFS="-D_GNU_SOURCE -DARENA_IMPLEMENTATION -DMEMORY_NON_DANGLING_POINTER -DMEMORY_NON_GARBAGE_DATA"
SRC="src/arbor.c $(find vendor/cfw -name '*.c' -not -path '*/test/*')"
HARNESS=test/fuzz/fuzz_from_file.c

CORPUS=/tmp/arbor_fuzz_corpus
RUNDIR=/tmp/arbor_fuzz_run
mkdir -p "$CORPUS" "$RUNDIR"
printf 'a/b/c.txt\nx/y/\nreadme.md\n'                > "$CORPUS/seed_basic"
printf 'deep/a/a/a/a\nwith space/f\n../escape\n'     > "$CORPUS/seed_paths"
printf '"q",comma\n\ttab\n\xff\xfe bad\n/abs\n'      > "$CORPUS/seed_weird"

clang -std=c23 -g -O1 -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer \
    $DEFS -Ivendor/cfw $SRC "$HARNESS" -lm -o /tmp/arbor_fuzz || exit 1

cd "$RUNDIR" || exit 1
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
    /tmp/arbor_fuzz -max_total_time="$RUN_SECONDS" -print_final_stats=1 -rss_limit_mb=4096 "$CORPUS"
echo "[fuzz] exit=$?  (non-zero + a crash-* file = reproducer found)"
