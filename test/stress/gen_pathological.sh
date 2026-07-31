#!/usr/bin/env bash
# POSIX stress pass: build an ASan/UBSan arbor, run the format x flag matrix over
# pathological trees. Exit code other than 0/1 on any combo = a crash. Run from anywhere.
set -u

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT" || exit 1

DEFS="-D_GNU_SOURCE -DARENA_IMPLEMENTATION -DMEMORY_NON_DANGLING_POINTER -DMEMORY_NON_GARBAGE_DATA"
SRC="src/arbor.c src/main_arbor.c $(find vendor/cfw -name '*.c' -not -path '*/test/*')"

echo "[stress] building ASan/UBSan arbor"
cc -std=c23 -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer $DEFS -Ivendor/cfw $SRC -lm -o /tmp/arbor_asan || exit 1
ARB=/tmp/arbor_asan

T=/tmp/arbor_stress; rm -rf "$T"; mkdir -p "$T/names" "$T/deep" "$T/wide" "$T/cyc/sub" "$T/noperm/inner"
touch "$T/names/with space.txt" "$T/names/quote\"comma,.csv" "$T/names/-dashlead" \
      "$T/names/üñîçødé.txt" "$T/names/.hidden"
( cd "$T/deep" && for _ in $(seq 4000); do mkdir a 2>/dev/null && cd a || break; done )
( cd "$T/wide" && for i in $(seq 20000); do : > "f$i"; done )
: > "$T/cyc/real.txt"; ln -s ../.. "$T/cyc/sub/loop" 2>/dev/null; ln -s ../real.txt "$T/cyc/sub/lnk" 2>/dev/null
chmod 000 "$T/noperm" 2>/dev/null

FORMATS="tree markdown json yaml mermaid html csv paths"
FLAGS=("" "-a" "-s -t -c -F" "--du" "--du --dirs-only" "-L 2" "--prune -i *.txt" \
       "--rainbow --color always" "--no-lines" "--follow-symlinks" "--ascii" "--bytes -s" "--print0")
fail=0; count=0
for tgt in "$T/names" "$T/deep" "$T/wide" "$T/cyc" "$T/noperm" "$T/does_not_exist_xyz"; do
    for f in $FORMATS; do
        for fl in "${FLAGS[@]}"; do
            ASAN_OPTIONS=abort_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$ARB" $fl -f "$f" "$tgt" >/dev/null 2>/tmp/arbor_stress_err
            rc=$?; count=$((count + 1))
            if [ "$rc" -gt 1 ]; then echo "[stress] CRASH rc=$rc :: arbor $fl -f $f $tgt"; cat /tmp/arbor_stress_err; fail=1; fi
        done
    done
done
chmod 755 "$T/noperm" 2>/dev/null
echo "[stress] ran $count combos, fail=$fail"
exit "$fail"
