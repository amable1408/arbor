#!/usr/bin/env python3
"""reapply_local_edits.py - the arbor bundle's deliberate divergences from upstream CFW.

Run this after ANY re-vendor from the monorepo. A plain file-for-file copy silently destroys
every edit below, and the package then fails in ways that look unrelated to the copy - that is
exactly what happened on the v1.1.0 publish: the package failed to build (cglm), failed to
compile its suite (two separate reasons), and would have shipped an internal path in the test
output.

EVERY substitution asserts it matched exactly ONCE. An upstream rewrite that moves the text
therefore fails LOUDLY here rather than shipping a broken package.

RETIRED EDIT - do not "restore" it. The bundle used to carry a seventh edit,
    include/thread/thread.c   return (DWORD) cb(arg)  ->  (DWORD) (USize) cb(arg)
which silenced the one Win64 warning. Upstream ADOPTED that fix (and widened it to
`(DWORD) (U32) (USize)`), so the vendored copy is now correct as it arrives. Re-adding it would
fail this script's exactly-once assert, because the anchor text no longer exists.

Usage:  python reapply_local_edits.py [--check]
Exit:   0 = all edits applied (or, under --check, already present)
        1 = under --check, at least one edit is missing
        2 = an edit's anchor text was not found exactly once (upstream moved it - fix this
            script before re-vendoring again)
"""

import io
import os
import sys

ROOT = os.path.dirname(os.path.abspath(__file__))

# (relative path, anchor, replacement, why)
EDITS = [
    ("include/memory/memory.h",
     "#include <math/math.h>",
     "#include <math/scalar.h>",
     "keeps cglm out: math/math.h pulls math/types.h which includes <cglm/call.h>, and this "
     "package carries no -Idep. arbor touches only five pure scalars (math_pow_u, math_floor_u, "
     "math_round_f, math_negate_f, math_negate_u). NOTE: upstream dissolved include/util/ on "
     "2026-08-22, so this file moved from include/util/memory/memory.h."),

    ("include/math/scalar.h",
     "#include <math/types.h>",
     "#include <math.h>\n#include <stdlib.h>\n\n#include <types.h>\n#include <error/error.h>",
     "the other half of the cglm sever: scalar.h needs what math/types.h supplied MINUS cglm."),

    ("include/test/test.c",
     "#include <test/test.h>",
     "#include <test/test.h>\n#include <error/error.h>",
     "UPSTREAM CFW DEFECT: test.c calls error_check_null but reaches its declaration only via "
     "log.h -> thread.h, an edge log.h has ONLY under LOG_THREAD_IMPLEMENTATION. Every in-tree "
     "makefile sets that flag so the monorepo never notices; this package does not set it."),

    ("test/test_all.c",
     '#include "../arbor.h"',
     '#include "../src/arbor.h"',
     "the bundle puts arbor's own sources in src/; upstream has them beside the test tree."),

    ("test/test_all.c",
     'test_init("projects/software/arbor/test/test_all.c")',
     'test_init("test/test_all.c")',
     "upstream's is an internal monorepo path that the suite PRINTS."),

    ("test/fuzz/fuzz_from_file.c",
     '#include "../../arbor.h"',
     '#include "../../src/arbor.h"',
     "same src/ relocation, from one directory deeper."),
]


def main():
    check = "--check" in sys.argv[1:]

    for argument in sys.argv[1:]:
        if argument != "--check":
            print("usage: python reapply_local_edits.py [--check]")

            return 2

    missing = []

    for rel, anchor, replacement, why in EDITS:
        path = os.path.join(ROOT, rel.replace("/", os.sep))

        if not os.path.exists(path):
            print("MISSING FILE  %s" % rel)

            return 2

        with io.open(path, "r", newline="", encoding="utf-8", errors="surrogateescape") as handle:
            text = handle.read()

        if replacement in text:
            print("  already      %s" % rel)

            continue

        found = text.count(anchor)

        # Exactly-once is the whole safety property: zero means upstream moved the text (and a
        # blind replace would silently do nothing), more than one means the anchor is no longer
        # specific enough to be sure which site is the right one.
        if found != 1:
            print("ANCHOR FOUND %d TIMES (want 1) in %s\n    anchor: %s\n    why:    %s"
                  % (found, rel, anchor.replace("\n", "\\n"), why))
            print("\nUpstream moved this text. Fix THIS SCRIPT before re-vendoring again -\n"
                  "do not hand-apply the edit, or the next re-vendor loses it silently.")

            return 2

        if check:
            print("  WOULD APPLY  %s" % rel)
            missing.append(rel)

            continue

        with io.open(path, "w", newline="", encoding="utf-8", errors="surrogateescape") as handle:
            handle.write(text.replace(anchor, replacement))

        print("  applied      %s" % rel)

    if check and missing:
        print("\n%d edit(s) missing. Run without --check to apply." % len(missing))

        return 1

    print("\nAll %d local edits are in place. Now build with NO -Idep on the path: that is what\n"
          "proves the cglm sever held." % len(EDITS))

    return 0


if __name__ == "__main__":
    sys.exit(main())
