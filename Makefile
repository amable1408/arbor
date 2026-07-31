# arbor — directory-structure exporter. Portable GNU Makefile.
#
#   make          build ./arbor
#   make test     build and run the unit suite
#   make clean
#
# Uses only the C standard library + libm; no external dependencies. Requires a
# C23 compiler (gcc 13+ / clang 16+) and `find` (present on Linux, macOS, and
# Git-for-Windows / MSYS). Override CC/CFLAGS as usual (e.g. `make CC=clang`).

CC       ?= cc
CSTD     ?= -std=c23
CFLAGS   ?= -O2 -Wall $(CSTD)
# _GNU_SOURCE exposes POSIX (realpath/readlink/lstat/fileno/fseeko/symlink) under strict
# -std=c23 on glibc; harmless on Windows/macOS.
CPPFLAGS := -Ivendor/cfw -D_GNU_SOURCE -DARENA_IMPLEMENTATION -DMEMORY_NON_DANGLING_POINTER -DMEMORY_NON_GARBAGE_DATA
LDLIBS   := -lm

# Recursive wildcard (pure GNU make — portable to Windows cmd, where `find` is not Unix find).
rwildcard = $(foreach d,$(wildcard $(1:=/*)),$(call rwildcard,$d,$2) $(filter $(subst *,%,$2),$d))

# Vendored CFW dependency sources, minus the test framework (only the test target needs it).
CFW_SRC  := $(filter-out %/test/test.c,$(call rwildcard,vendor/cfw,*.c))
TEST_SRC := vendor/cfw/test/test.c

all: arbor

arbor: src/arbor.c src/main_arbor.c $(CFW_SRC)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $^ $(LDLIBS)

test: test/test_all.c src/arbor.c $(CFW_SRC) $(TEST_SRC)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o arbor_test $^ $(LDLIBS)
	./arbor_test

clean:
	rm -f arbor arbor.exe arbor_test arbor_test.exe

.PHONY: all test clean
