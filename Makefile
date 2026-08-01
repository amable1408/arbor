# arbor — directory-structure exporter. Portable GNU Makefile.
#
#   make          build ./arbor
#   make test     build and run the unit suite
#   make clean
#
# Uses only the C standard library + libm; no external dependencies (source files are
# discovered with a pure-make wildcard, so `find` is not needed). Requires a C23 compiler
# (gcc 14+ / clang 18+; older gcc 13 / clang 16-17 need CSTD=-std=c2x). Override CC/CFLAGS
# as usual (e.g. `make CC=clang`).

# Default to gcc on Windows: some standalone MinGW-w64 distributions ship only `gcc`, not `cc`.
# `?=` can't do this — make pre-defines CC (origin `default`, not `undefined`), so it would
# never fire; test the origin explicitly and override only when the user hasn't set CC.
ifeq ($(origin CC),default)
    ifeq ($(OS),Windows_NT)
        CC := gcc
    endif
endif
CSTD     ?= -std=c23
CFLAGS   ?= -O2 -Wall $(CSTD)
# _GNU_SOURCE exposes POSIX (realpath/readlink/lstat/fileno/fseeko/symlink) under strict
# -std=c23 on glibc; harmless on Windows/macOS.
CPPFLAGS := -Iinclude -D_GNU_SOURCE -DARENA_IMPLEMENTATION -DMEMORY_NON_DANGLING_POINTER -DMEMORY_NON_GARBAGE_DATA
LDLIBS   := -lm

# Recursive wildcard (pure GNU make — portable to Windows cmd, where `find` is not Unix find).
rwildcard = $(foreach d,$(wildcard $(1:=/*)),$(call rwildcard,$d,$2) $(filter $(subst *,%,$2),$d))

# Bundled CFW dependency sources, minus the test framework (only the test target needs it).
CFW_SRC  := $(filter-out %/test/test.c,$(call rwildcard,include,*.c))
TEST_SRC := include/test/test.c

all: arbor

arbor: src/arbor.c src/main_arbor.c $(CFW_SRC)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $^ $(LDLIBS)

test: test/test_all.c src/arbor.c $(CFW_SRC) $(TEST_SRC)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o arbor_test $^ $(LDLIBS)
	./arbor_test

# `clean` uses rm; on Windows run it from Git Bash / MSYS2 (a POSIX shell). The leading '-'
# makes a missing rm non-fatal (a bare cmd.exe build can still `del` the artifacts by hand).
clean:
	-rm -f arbor arbor.exe arbor_test arbor_test.exe

.PHONY: all test clean
