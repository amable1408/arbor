# Changelog

All notable changes to arbor are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and arbor uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.1.2] - 2026-10-22

### Fixed

- Names Windows would trim (a component ending in '.' or ' ') now resolve as unresolvable instead of reporting their twin's link target / identity.
- `file_basename`/`file_extension` are POSIX-correct on Linux (a backslash is a filename byte there); this affects `--sort ext` ordering of such names.
- Re-vendored the CFW subset (file 0.8.0, dir 0.1.2): Windows trailing dot/space and embedded-NUL path refusals.

## [1.1.1] - 2026-08-26

A bug-fix release. No option or output format changed; one refusal path changed its exit code,
noted below.

### Fixed

- **A rejected `--min-size` could empty the `-o` file.** The value was read as plain text and
  parsed in `main`, which happened *after* the output file had already been opened for writing
  — and opening for writing truncates. So `arbor -o notes.md --min-size 10X src` refused the
  run, correctly, having already destroyed `notes.md`. Parsing now runs inside the argument
  parser as a converter, so the refusal lands before anything is opened. A converter cannot be
  late.

  Verified against both binaries on the same input: 1.1.0 left `notes.md` at 0 bytes, 1.1.1
  leaves it byte-for-byte untouched.

### Changed

- **A malformed `--min-size` now exits 2 rather than 1.** It is reported by the argument parser
  now, so it exits the way every other bad option already did; previously this one case was
  reported by `main` and used its own code. Scripts that test for exactly 1 here need updating.
  arbor does not otherwise document an exit-code contract: 0 is success, non-zero is failure.
- The bundled `include/` snapshot was refreshed from upstream CFW. The framework moved its
  `memory`, `allocator`, `arena` and `tuple` modules out of `util/` to the include root, so the
  vendored tree is flatter. Nothing in arbor's own API moved.
- `CMakeLists.txt` reported version 1.0.0 throughout the 1.1.0 series; it now tracks the real
  version.

## [1.1.0] - 2026-08-14

Six additive features and a faster release build. **No existing output changed**: the default
output of every format is byte-for-byte what 1.0.0 produced, verified by diffing the two
binaries across 128 option/format combinations.

### Added

- **Several roots in one run** — `arbor src tests docs`. Each root renders as its own tree
  inside one document: the format's header and footer are written once, and the `tree`
  summary is a single combined total. `json` is the only format whose shape depends on the
  count — one root keeps the bare object 1.0.0 emitted, two or more emit an array of those
  objects, so single-root consumers are unaffected. `--from-file` reads one path list and so
  accepts at most one root label.
- **`--meta`** — an opt-in provenance envelope carrying the arbor version, a UTC
  `generated_at` timestamp, and the root list. `json` wraps the tree as
  `{"arbor": {…}, "tree": …}`; `csv` emits `#arbor …` preamble lines ahead of the header row.
  Opt-in precisely because both change the shape a consumer parses.
- **`--filelimit N`** — do not descend a directory that would show more than `N` entries; it
  is listed but left unwalked and marked `(...)`. The count is of entries that would actually
  be *shown* (after the dotfile, include/exclude, dirs-only and min-size filters), not the raw
  directory contents. GNU `tree` counts the latter; counting the visible entries avoids
  cutting a directory over hidden files the reader cannot see.
- **`--min-size SIZE`** — drop files below `SIZE` bytes; `K`, `M`, `G` are powers of 1024.
  Directories are never dropped by size (a directory's size is unknown until its contents are
  walked, and dropping it would hide everything beneath it). A dropped file is *excluded*
  exactly like an `--exclude` match, so it does not feed `--du` totals either.
- **`--sort none`** — keep the order the source produced (directory order on disk, line order
  under `--from-file`), skipping the directories-first grouping as well. `--reverse` still
  applies.
- **`--no-dirs-first`** — keep a sort key but drop the directories-first grouping, so a
  directory sorts among the files.
- **`--no-fence`** — emit the bare mermaid graph without the ```` ```mermaid ```` fence, for a
  `.mmd` file or a host that supplies its own.
- **`--collapsed`** — render every HTML directory folded instead of open.
- Mermaid directory nodes now carry an `arborDirectory` class (with a `classDef` in the
  header), so they are distinguishable from files — a name-only node otherwise is not.
- The HTML `<title>` and a new `<h1>` name the root. With several roots the title names the
  first and each tree gets its own heading.

### Fixed

- A `--filelimit` cut is now marked. Without a marker a cut directory rendered as an empty
  leaf, indistinguishable from one that really is empty, and a cut *root* produced a bare
  name with no indication that a limit had removed everything.
- The test suite could not compile on Linux at all: it calls `symlink()` without including
  `<unistd.h>`, which is a hard error under `-std=c23`, not a warning.
- `include/test/test.c` called `error_check_null` without including `<error/error.h>`,
  reaching the declaration only through an include edge that exists under one build flag.
- Roughly ten unchecked `fopen()` results in the suite took the whole run down on a fixture
  failure, losing results that had already passed.

### Changed

- The release build is compiled with link-time optimization and without the framework's
  `ERROR_CHECK_ENABLED` / `TRACELOG_ENABLED` diagnostics: about **26% faster** on a CPU-bound
  render (162k paths, 11 interleaved warm rounds, median) and a quarter of the binary size.
  The two parts do not contribute equally — LTO alone accounts for ~18%, and dropping the
  diagnostics is worth almost nothing until LTO is on, because the checks are real
  cross-translation-unit calls whose bodies compile away but whose call sites do not.
  The cost is that an out-of-memory run ends in a fault rather than a diagnosed abort.
- Two allocations arbor owns now abort with a named reason instead of faulting. This covers
  two sites, not out-of-memory generally: allocation failure inside the framework still
  faults.

## [1.0.0] - 2026-08-09

Initial public release: the directory walk, all 8 output formats, filtering, detail columns,
sorting, colour, symlink/junction handling, and `--from-file` path-list input.

[1.1.0]: https://github.com/amable1408/arbor/releases/tag/v1.1.0
[1.0.0]: https://github.com/amable1408/arbor/releases/tag/v1.0.0
