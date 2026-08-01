# Testing arbor

Three layers. The unit suite is the gate; fuzz + stress are the limit-testers to run before a
release or after touching the walk/renderers. All commands run from the repository root.

## 1. Unit tests

```sh
make test               # or: cmake -B build && cmake --build build && (cd build && ctest)
```
Builds `test/test_all.c` against the bundled sources and runs it — **18 cases / 83
assertions**. On Linux, build it under sanitizers for extra coverage:
```sh
cc -std=c23 -g -fsanitize=address,undefined -Iinclude -D_GNU_SOURCE \
   -DARENA_IMPLEMENTATION -DMEMORY_NON_DANGLING_POINTER -DMEMORY_NON_GARBAGE_DATA \
   test/test_all.c src/arbor.c $(find include -name '*.c' -not -path '*/test/*') \
   include/test/test.c -lm -o arbor_test && ./arbor_test
```

## 2. Fuzzing — `test/fuzz/` (Linux/macOS, clang)

`fuzz_from_file.c` feeds fuzzer bytes as the `--from-file` path list and renders all 8 formats
under ASan/UBSan/LSan — arbor's pure bytes-in surface. Input is fed via a memfd (no disk I/O).

```sh
bash test/fuzz/run_fuzz.sh 90       # quick 90s pass
bash test/fuzz/run_fuzz.sh 28800    # overnight soak
```
Needs clang (libFuzzer). The persistent corpus lives at `/tmp/arbor_fuzz_corpus`.

## 3. Stress matrix — `test/stress/`

Runs arbor over the **format × flag matrix** against pathological trees (adversarial/unicode/
control names, deep chains, wide fan-out, symlink/junction cycles, unreadable dirs, missing
roots). Any exit code other than 0 (success) or 1 (clean failure) is a crash.

```sh
bash test/stress/gen_pathological.sh                 # POSIX (ASan/UBSan)
powershell -File test/stress/gen_pathological.ps1    # Windows (junctions / long paths / reserved names)
```
Run both — the Windows pass is the only coverage of arbor's Win32-specific paths.
