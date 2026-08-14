#ifndef _WIN32
// symlink() in the cycle-guard fixture. Under -std=c23 an implicit declaration is an error,
// not a warning, so without this the suite does not compile on Linux at all.
#include <unistd.h>
#endif // _WIN32

#include "../src/arbor.h"
#include <test/test.h>

/* Phases 0-3 coverage: the by-path file metadata primitives (file_size / file_modified),
 * the arbor_run skeleton, the walk (filtering, depth, glob include/exclude, dirs-only),
 * every format renderer, and the detail columns / summary. */

// Fixture helpers guard their fopen because a failed one (read-only cwd, full disk, a handle
// Windows has not released yet) otherwise dereferences null and takes the whole suite down
// with a segfault - losing every result, including the cases that had already passed. Guarded,
// the fixture is simply absent and the assertions that depend on it fail and name themselves.
static void _write_file(char const *const path) {
    FILE *const handle = fopen(path, "wb");

    if (handle == nullptr) {
        return;
    }

    fputs("x\n", handle);
    fclose(handle);
}

// Same guard, for a fixture whose exact bytes matter (a path list, or a file of a known size).
static void _write_text(char const *const path, char const *const text) {
    FILE *const handle = fopen(path, "wb");

    if (handle == nullptr) {
        return;
    }

    fputs(text, handle);
    fclose(handle);
}

static void _render_to_buffer(ArborOptions *const options, char *const buffer, USize const capacity) {
    char const *const path = "arbor_test_out.tmp";
    FILE *const handle     = fopen(path, "w+b");

    // Leave the buffer as a valid empty string: every caller reads it with char_contains_1 /
    // char_find_1 immediately afterwards, so it must never be left uninitialized.
    if (handle == nullptr) {
        buffer[0] = '\0';

        return;
    }

    options->out = handle;
    arbor_run(options);

    rewind(handle);

    USize const read = fread(buffer, 1, capacity - 1, handle);

    buffer[read] = '\0';

    fclose(handle);
    remove(path);
}

static void _make_tree(void) {
    dir_create_1("arbor_test_tree");
    dir_create_1("arbor_test_tree/sub");
    _write_file("arbor_test_tree/sub/a.c");
    _write_file("arbor_test_tree/sub/b.h");
    _write_file("arbor_test_tree/.hidden");
    _write_file("arbor_test_tree/readme.md");
}

static void _remove_tree(void) {
    remove("arbor_test_tree/sub/a.c");
    remove("arbor_test_tree/sub/b.h");
    remove("arbor_test_tree/.hidden");
    remove("arbor_test_tree/readme.md");
    dir_remove_1("arbor_test_tree/sub");
    dir_remove_1("arbor_test_tree");
}

static void _test_file_metadata(Test *const test) {
    test_case_begin(test, "file_size / file_modified by path");

    char const *const path = "arbor_fileprim.tmp";
    FILE *const handle     = fopen(path, "wb");

    test_expect_true(test, "temp file opened", handle != nullptr);

    // The assertion above records the failure; this returns on it. Without the return the
    // check reads as a guard while providing none - the very next line would deref null.
    if (handle == nullptr) {
        test_case_end(test);

        return;
    }

    fwrite("hello world", 1, 11, handle);
    fclose(handle);

    USize size = 0;
    test_expect_true(test, "size query ok", file_size_1(path, &size));
    test_expect_u(test, "size is 11", 11, size);

    I64 mtime = 0;
    test_expect_true(test, "mtime query ok", file_modified_1(path, &mtime));
    test_expect_true(test, "mtime positive", mtime > 0);

    USize missing_size = 0;
    test_expect_false(test, "missing size fails", file_size_1("arbor_no_such_file.tmp", &missing_size));

    I64 missing_mtime = 0;
    test_expect_false(test, "missing mtime fails", file_modified_1("arbor_no_such_file.tmp", &missing_mtime));

    remove(path);

    test_case_end(test);
}

static void _test_arbor_skeleton(Test *const test) {
    test_case_begin(test, "arbor_run guards");

    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_no_such_dir_xyz";
    options.format = ARBOR_FORMAT_TREE;
    options.out    = stdout;

    test_expect_false(test, "missing root fails", arbor_run(&options));

    // An explicit empty-string root must default to "." (like nullptr), never abort.
    FILE *const sink = fopen("arbor_empty_root.tmp", "wb");

    test_expect_true(test, "sink opened", sink != nullptr);

    if (sink == nullptr) {
        test_case_end(test);

        return;
    }

    options.root   = "";
    options.format = ARBOR_FORMAT_PATHS;
    options.out    = sink;

    test_expect_true(test, "empty root defaults to cwd", arbor_run(&options));

    fclose(sink);
    remove("arbor_empty_root.tmp");

    test_case_end(test);
}

static void _test_arbor_walk(Test *const test) {
    test_case_begin(test, "walk / filter / tree render");

    _make_tree();

    char buffer[4096] = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_test_tree";
    options.format = ARBOR_FORMAT_TREE;

    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "shows sub dir",     char_contains_1(buffer, "sub"));
    test_expect_true(test, "shows a.c",         char_contains_1(buffer, "a.c"));
    test_expect_true(test, "shows b.h",         char_contains_1(buffer, "b.h"));
    test_expect_true(test, "shows readme.md",   char_contains_1(buffer, "readme.md"));
    test_expect_false(test, "hides dotfile",    char_contains_1(buffer, ".hidden"));

    options.all = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "all shows dotfile", char_contains_1(buffer, ".hidden"));
    options.all = false;

    options.depth = 1;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "depth 1 shows sub",  char_contains_1(buffer, "sub"));
    test_expect_false(test, "depth 1 hides a.c", char_contains_1(buffer, "a.c"));
    options.depth = 0;

    char const *const exclude[] = { "*.c", nullptr };
    options.exclude = exclude;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "exclude drops a.c", char_contains_1(buffer, "a.c"));
    test_expect_true(test, "exclude keeps b.h",  char_contains_1(buffer, "b.h"));
    options.exclude = nullptr;

    char const *const include[] = { "*.h", nullptr };
    options.include = include;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "include keeps b.h",  char_contains_1(buffer, "b.h"));
    test_expect_false(test, "include drops a.c", char_contains_1(buffer, "a.c"));
    test_expect_true(test, "include keeps sub",  char_contains_1(buffer, "sub"));
    options.include = nullptr;

    options.dirs_only = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "dirs-only keeps sub",     char_contains_1(buffer, "sub"));
    test_expect_false(test, "dirs-only drops readme", char_contains_1(buffer, "readme"));
    options.dirs_only = false;

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_formats(Test *const test) {
    test_case_begin(test, "format renderers");

    _make_tree();

    char buffer[8192] = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root  = "arbor_test_tree";
    options.color = ARBOR_COLOR_NEVER;

    options.format = ARBOR_FORMAT_JSON;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "json has directory type", char_contains_1(buffer, "\"type\": \"directory\""));
    test_expect_true(test, "json has file type",      char_contains_1(buffer, "\"type\": \"file\""));
    test_expect_true(test, "json names sub",          char_contains_1(buffer, "\"name\": \"sub\""));

    options.format = ARBOR_FORMAT_YAML;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "yaml names sub",   char_contains_1(buffer, "- name: \"sub\""));
    test_expect_true(test, "yaml type key",    char_contains_1(buffer, "type: directory"));

    options.format = ARBOR_FORMAT_MARKDOWN;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "markdown dir slash", char_contains_1(buffer, "- sub/"));
    test_expect_true(test, "markdown nests a.c", char_contains_1(buffer, "    - a.c"));

    options.format = ARBOR_FORMAT_PATHS;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "paths full path", char_contains_1(buffer, "arbor_test_tree/sub/a.c"));

    options.format = ARBOR_FORMAT_CSV;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "csv header",  char_contains_1(buffer, "path,name,type,depth"));
    test_expect_true(test, "csv row",     char_contains_1(buffer, "arbor_test_tree/sub/a.c,a.c,file,2"));

    options.format = ARBOR_FORMAT_MERMAID;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "mermaid fence", char_contains_1(buffer, "```mermaid"));
    test_expect_true(test, "mermaid graph", char_contains_1(buffer, "graph TD"));
    test_expect_true(test, "mermaid edge",  char_contains_1(buffer, "-->"));

    options.format = ARBOR_FORMAT_HTML;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "html details",  char_contains_1(buffer, "<details"));
    test_expect_true(test, "html summary",  char_contains_1(buffer, "<summary>sub</summary>"));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_details(Test *const test) {
    test_case_begin(test, "detail columns / summary");

    _make_tree();

    char buffer[4096] = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_test_tree";
    options.format = ARBOR_FORMAT_TREE;
    options.color  = ARBOR_COLOR_NEVER;

    options.show_size = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "size shown in bytes", char_contains_1(buffer, " B"));
    options.show_size = false;

    options.show_counts = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "counts show (2) on sub", char_contains_1(buffer, "(2)"));
    options.show_counts = false;

    options.summary = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "summary counts", char_contains_1(buffer, "1 directory, 3 files"));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_du(Test *const test) {
    test_case_begin(test, "--du directory totals");

    _make_tree();

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_test_tree";
    options.format = ARBOR_FORMAT_TREE;
    options.color  = ARBOR_COLOR_NEVER;
    options.du     = true;

    _render_to_buffer(&options, buffer, sizeof(buffer));

    // Each file is 2 bytes ("x\n"). sub/ = a.c + b.h = 4 B; the root totals the shown
    // children sub/(4) + readme.md(2) = 6 B (.hidden is excluded without --all).
    test_expect_true(test, "sub directory total is 4 B", char_contains_1(buffer, "4 B"));
    test_expect_true(test, "root directory total is 6 B", char_contains_1(buffer, "6 B"));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_rainbow(Test *const test) {
    test_case_begin(test, "--rainbow depth coloring");

    _make_tree();

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root    = "arbor_test_tree";
    options.format  = ARBOR_FORMAT_TREE;
    options.color   = ARBOR_COLOR_ALWAYS;
    options.rainbow = true;

    _render_to_buffer(&options, buffer, sizeof(buffer));

    // Depth 1 entries (sub/, readme.md) take the first palette hue (red);
    // depth 2 entries (sub/a.c, sub/b.h) take the second (yellow).
    test_expect_true(test, "depth 1 uses red", char_contains_1(buffer, "\x1b[31m"));
    test_expect_true(test, "depth 2 uses yellow", char_contains_1(buffer, "\x1b[33m"));

    // --rainbow follows the color policy: auto to a non-tty (the temp file) stays plain.
    options.color = ARBOR_COLOR_AUTO;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "rainbow auto to file is plain", char_contains_1(buffer, "\x1b["));

    // --color never must win over --rainbow: no escape codes at all.
    options.color = ARBOR_COLOR_NEVER;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "color never suppresses rainbow", char_contains_1(buffer, "\x1b["));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_no_lines(Test *const test) {
    test_case_begin(test, "--no-lines names-only outline");

    _make_tree();

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root     = "arbor_test_tree";
    options.format   = ARBOR_FORMAT_TREE;
    options.color    = ARBOR_COLOR_NEVER;
    options.no_lines = true;

    _render_to_buffer(&options, buffer, sizeof(buffer));

    // Names survive, indented; the box-drawing connectors are gone.
    test_expect_true(test, "keeps sub name", char_contains_1(buffer, "sub"));
    test_expect_true(test, "keeps a.c name", char_contains_1(buffer, "a.c"));
    test_expect_true(test, "indents nested a.c", char_contains_1(buffer, "    a.c"));
    test_expect_false(test, "no tee connector", char_contains_1(buffer, "├"));
    test_expect_false(test, "no elbow connector", char_contains_1(buffer, "└"));
    test_expect_false(test, "no dashes connector", char_contains_1(buffer, "──"));
    test_expect_false(test, "no vertical bar", char_contains_1(buffer, "│"));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_natural_sort(Test *const test) {
    test_case_begin(test, "natural numeric sort");

    dir_create_1("arbor_sort_tree");
    _write_file("arbor_sort_tree/a1.txt");
    _write_file("arbor_sort_tree/a2.txt");
    _write_file("arbor_sort_tree/a10.txt");

    char buffer[2048]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root     = "arbor_sort_tree";
    options.format   = ARBOR_FORMAT_TREE;
    options.color    = ARBOR_COLOR_NEVER;
    options.no_lines = true;
    options.summary  = false;

    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "orders a1 < a2 < a10", char_contains_1(buffer, "a1.txt\na2.txt\na10.txt"));

    remove("arbor_sort_tree/a1.txt");
    remove("arbor_sort_tree/a2.txt");
    remove("arbor_sort_tree/a10.txt");
    dir_remove_1("arbor_sort_tree");

    test_case_end(test);
}

static void _test_arbor_prune(Test *const test) {
    test_case_begin(test, "--prune drops empty directories");

    dir_create_1("arbor_prune_tree");
    dir_create_1("arbor_prune_tree/full");
    _write_file("arbor_prune_tree/full/keep.txt");
    dir_create_1("arbor_prune_tree/empty");
    dir_create_1("arbor_prune_tree/empty/deeper");

    char buffer[2048]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_prune_tree";
    options.format = ARBOR_FORMAT_TREE;
    options.color  = ARBOR_COLOR_NEVER;

    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "empty dir shown without prune", char_contains_1(buffer, "empty"));

    options.prune = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "prune keeps full dir",   char_contains_1(buffer, "full"));
    test_expect_true(test, "prune keeps the file",   char_contains_1(buffer, "keep.txt"));
    test_expect_false(test, "prune drops empty dir", char_contains_1(buffer, "empty"));

    remove("arbor_prune_tree/full/keep.txt");
    dir_remove_1("arbor_prune_tree/empty/deeper");
    dir_remove_1("arbor_prune_tree/empty");
    dir_remove_1("arbor_prune_tree/full");
    dir_remove_1("arbor_prune_tree");

    test_case_end(test);
}

static void _test_arbor_path_glob(Test *const test) {
    test_case_begin(test, "glob with '/' matches the path");

    _make_tree();

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_test_tree";
    options.format = ARBOR_FORMAT_TREE;
    options.color  = ARBOR_COLOR_NEVER;

    // "sub/a.c" can only match the root-relative path, never the bare name "a.c".
    char const *const exclude[] = { "sub/a.c", nullptr };

    options.exclude = exclude;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "path glob drops sub/a.c", char_contains_1(buffer, "a.c"));
    test_expect_true(test, "path glob keeps b.h",      char_contains_1(buffer, "b.h"));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_json_detail(Test *const test) {
    test_case_begin(test, "json/csv carry size and mtime");

    _make_tree();

    char buffer[8192]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root       = "arbor_test_tree";
    options.color      = ARBOR_COLOR_NEVER;
    options.show_size  = true;
    options.show_mtime = true;

    options.format = ARBOR_FORMAT_JSON;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "json has size field",  char_contains_1(buffer, "\"size\":"));
    test_expect_true(test, "json has mtime field", char_contains_1(buffer, "\"mtime\":"));

    options.format = ARBOR_FORMAT_CSV;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "csv header has size,mtime", char_contains_1(buffer, "depth,size,mtime"));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_du_dirs_only(Test *const test) {
    test_case_begin(test, "--du --dirs-only totals files into dirs");

    _make_tree();

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root      = "arbor_test_tree";
    options.format    = ARBOR_FORMAT_TREE;
    options.color     = ARBOR_COLOR_NEVER;
    options.du        = true;
    options.dirs_only = true;

    _render_to_buffer(&options, buffer, sizeof(buffer));
    // sub/ = a.c + b.h = 4 B even though the files themselves are hidden by --dirs-only.
    test_expect_true(test, "sub dir totals 4 B", char_contains_1(buffer, "4 B"));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_depth_counts(Test *const test) {
    test_case_begin(test, "--depth cut shows (...) counts");

    _make_tree();

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root        = "arbor_test_tree";
    options.format      = ARBOR_FORMAT_TREE;
    options.color       = ARBOR_COLOR_NEVER;
    options.depth       = 1;
    options.show_counts = true;

    _render_to_buffer(&options, buffer, sizeof(buffer));
    // sub/ is at the cut with its contents unwalked: show (...) not a false (0).
    test_expect_true(test, "truncated dir shows (...)", char_contains_1(buffer, "(...)"));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_trailing_slash(Test *const test) {
    test_case_begin(test, "trailing slash root does not double up");

    _make_tree();

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_test_tree/";
    options.format = ARBOR_FORMAT_PATHS;

    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "clean path", char_contains_1(buffer, "arbor_test_tree/sub/a.c"));
    test_expect_false(test, "no double slash", char_contains_1(buffer, "arbor_test_tree//"));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_from_file(Test *const test) {
    test_case_begin(test, "--from-file builds the tree from a path list");

    char const *const list_path = "arbor_paths.tmp";
    _write_text(list_path, "x/y/a.txt\nx/z.txt\nw.txt\n");

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root      = "root";
    options.from_file = list_path;
    options.format    = ARBOR_FORMAT_PATHS;
    options.color     = ARBOR_COLOR_NEVER;

    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "nested file path", char_contains_1(buffer, "root/x/y/a.txt"));
    test_expect_true(test, "sibling file",     char_contains_1(buffer, "root/x/z.txt"));
    test_expect_true(test, "top-level file",   char_contains_1(buffer, "root/w.txt"));

    // --exclude must apply to the path-list tree, not just the disk walk.
    char const *const exclude[] = { "w.txt", nullptr };

    options.exclude = exclude;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "from-file honors exclude", char_contains_1(buffer, "root/w.txt"));
    test_expect_true(test, "exclude keeps other files", char_contains_1(buffer, "root/x/z.txt"));
    options.exclude = nullptr;

    // --depth must bound the path-list tree too (was a silent no-op for non-tree formats).
    options.depth = 1;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "from-file honors depth (keeps x)", char_contains_1(buffer, "root/x"));
    test_expect_false(test, "from-file honors depth (drops deep a.txt)", char_contains_1(buffer, "a.txt"));
    options.depth = 0;

    // Unknown mtime (dirs/root under --from-file, missing leaves) renders blank, not 1970.
    options.format     = ARBOR_FORMAT_TREE;
    options.color      = ARBOR_COLOR_NEVER;
    options.show_mtime = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "unknown mtime is blank, not 1970", char_contains_1(buffer, "1970"));
    options.show_mtime = false;

    remove(list_path);

    test_case_end(test);
}

static void _test_arbor_print0(Test *const test) {
    test_case_begin(test, "--print0 separates paths with NUL");

    _make_tree();

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_test_tree";
    options.format = ARBOR_FORMAT_PATHS;

    // Without --print0 the first separator is a newline; char_contains sees it.
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "newline separated by default", char_contains_1(buffer, "\n"));

    // With --print0 the root is followed by a NUL, so no newline precedes the buffer's
    // first NUL terminator (char_contains stops at it).
    options.print0 = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "no newline under print0", char_contains_1(buffer, "\n"));
    test_expect_true(test, "root still present", char_contains_1(buffer, "arbor_test_tree"));

    _remove_tree();

    test_case_end(test);
}

/* Tier 2 (v1.1.0): --filelimit / --min-size, --sort none / --no-dirs-first, the metadata
 * envelope, the per-format polish, and multiple roots. */

static void _test_arbor_filelimit(Test *const test) {
    test_case_begin(test, "--filelimit stops the descent and says so");

    // wide/ shows 3 entries but CONTAINS 5 (two are dotfiles). The root shows 2. That gap is
    // deliberate: it is what separates counting the directory from counting the output.
    dir_create_1("arbor_fl_tree");
    dir_create_1("arbor_fl_tree/wide");
    _write_file("arbor_fl_tree/solo.txt");
    _write_file("arbor_fl_tree/wide/aa.txt");
    _write_file("arbor_fl_tree/wide/bb.txt");
    _write_file("arbor_fl_tree/wide/cc.txt");
    _write_file("arbor_fl_tree/wide/.h1");
    _write_file("arbor_fl_tree/wide/.h2");

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_fl_tree";
    options.format = ARBOR_FORMAT_TREE;
    options.color  = ARBOR_COLOR_NEVER;

    options.filelimit = 3;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "at the limit still descends", char_contains_1(buffer, "aa.txt"));

    // The counting rule itself: wide/ holds 5 entries but shows 3, so a limit of 3 must NOT
    // cut it. Counting raw directory contents would, and the reader would see "(...)" on a
    // directory visibly holding three files. Fails if the pre-pass ever reverts to `count`.
    test_expect_false(test, "hidden entries do not count toward the limit", char_contains_1(buffer, "(...)"));

    // A limit of 2 does cut wide/ (3 shown) while leaving the root (2 shown) alone - which
    // proves the cut is per-directory rather than a whole-run switch.
    options.filelimit = 2;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "cut directory still listed",   char_contains_1(buffer, "wide"));
    test_expect_false(test, "cut directory not descended", char_contains_1(buffer, "aa.txt"));
    test_expect_true(test, "sibling of the cut survives",  char_contains_1(buffer, "solo.txt"));

    // The marker is NOT gated on --counts: without it a cut directory is indistinguishable
    // from an empty one. This assertion is the whole reason filelimited exists as its own
    // flag rather than reusing `truncated`.
    test_expect_true(test, "cut is marked (...) without --counts", char_contains_1(buffer, "(...)"));

    // With -a the two dotfiles become visible, so wide/ now shows 5 and the same limit of 3
    // that spared it above must now cut it - the other direction of the same rule.
    options.filelimit = 3;
    options.all       = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "-a makes the hidden entries count", char_contains_1(buffer, "aa.txt"));
    options.all = false;

    // The root itself: it never passes through the child loop, so its cut has to be marked
    // separately or the output is a bare name with no explanation at all.
    options.filelimit = 2;
    options.root      = "arbor_fl_tree/wide";
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "cut root is marked (...)",  char_contains_1(buffer, "(...)"));
    test_expect_false(test, "cut root has no children", char_contains_1(buffer, "aa.txt"));

    // json carries the machine-readable form of the same fact.
    options.format = ARBOR_FORMAT_JSON;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "json marks the cut", char_contains_1(buffer, "\"truncated\": true"));

    // The path-list tree has no walk to stop, so it takes the other code path entirely.
    // Names are chosen so no one is a substring of another (a "lone.txt" sibling would make
    // a search for "one.txt" pass whatever the filter did).
    char const *const list_path = "arbor_filelimit.tmp";
    _write_text(list_path, "many/aa.txt\nmany/bb.txt\nmany/cc.txt\nsolo.txt\n");

    options.root      = "listroot";
    options.from_file = list_path;
    options.format    = ARBOR_FORMAT_PATHS;
    options.filelimit = 2;

    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "from-file keeps the cut directory", char_contains_1(buffer, "listroot/many"));
    test_expect_false(test, "from-file drops its 3 children",   char_contains_1(buffer, "aa.txt"));
    test_expect_true(test, "from-file keeps the small sibling", char_contains_1(buffer, "solo.txt"));

    remove(list_path);
    remove("arbor_fl_tree/solo.txt");
    remove("arbor_fl_tree/wide/aa.txt");
    remove("arbor_fl_tree/wide/bb.txt");
    remove("arbor_fl_tree/wide/cc.txt");
    remove("arbor_fl_tree/wide/.h1");
    remove("arbor_fl_tree/wide/.h2");
    dir_remove_1("arbor_fl_tree/wide");
    dir_remove_1("arbor_fl_tree");

    test_case_end(test);
}

static void _test_arbor_min_size(Test *const test) {
    test_case_begin(test, "--min-size drops small files only");

    dir_create_1("arbor_size_tree");
    dir_create_1("arbor_size_tree/sub");

    _write_text("arbor_size_tree/small.txt", "ab");
    _write_text("arbor_size_tree/sub/big.txt", "0123456789abcdef");

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_size_tree";
    options.format = ARBOR_FORMAT_TREE;
    options.color  = ARBOR_COLOR_NEVER;

    options.min_size = 0;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "0 means no threshold", char_contains_1(buffer, "small.txt"));

    options.min_size = 8;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "2-byte file dropped", char_contains_1(buffer, "small.txt"));
    test_expect_true(test, "16-byte file kept",    char_contains_1(buffer, "big.txt"));

    // A directory is never measured against the threshold: its size is unknown until its
    // contents are walked, and dropping it would hide everything beneath it - including the
    // big.txt that has to survive above.
    test_expect_true(test, "directory never dropped by size", char_contains_1(buffer, "sub"));

    // Excluded rather than hidden: like --exclude, a dropped file must not feed --du either,
    // or the totals would describe a tree the output does not show.
    options.format     = ARBOR_FORMAT_JSON;
    options.du         = true;
    options.show_bytes = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "du total excludes the dropped file", char_contains_1(buffer, "\"size\": 16"));

    remove("arbor_size_tree/small.txt");
    remove("arbor_size_tree/sub/big.txt");
    dir_remove_1("arbor_size_tree/sub");
    dir_remove_1("arbor_size_tree");

    test_case_end(test);
}

static void _test_arbor_sort_none(Test *const test) {
    test_case_begin(test, "--sort none keeps source order; --no-dirs-first ungroups");

    // --from-file gives a DETERMINISTIC source order (the order of the lines), which a disk
    // walk cannot promise across filesystems - so the "unsorted" claim is actually testable.
    char const *const list_path = "arbor_order.tmp";
    _write_text(list_path, "zebra.txt\nalpha.txt\n");

    char buffer[4096]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root      = "orderroot";
    options.from_file = list_path;
    options.format    = ARBOR_FORMAT_PATHS;
    options.color     = ARBOR_COLOR_NEVER;

    options.sort = ARBOR_SORT_NAME;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "name sort puts alpha before zebra",
        char_find_1(buffer, 0, "alpha.txt") < char_find_1(buffer, 0, "zebra.txt"));

    options.sort = ARBOR_SORT_NONE;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "none keeps zebra before alpha",
        char_find_1(buffer, 0, "zebra.txt") < char_find_1(buffer, 0, "alpha.txt"));

    // --reverse still applies with no sort key: it reverses the source order.
    options.reverse = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "none + reverse flips source order",
        char_find_1(buffer, 0, "alpha.txt") < char_find_1(buffer, 0, "zebra.txt"));
    options.reverse = false;

    remove(list_path);

    // --no-dirs-first: a fixture where the file sorts BEFORE the directory by name, so the
    // grouping and the sort key disagree and the flag has something to change.
    dir_create_1("arbor_group_tree");
    dir_create_1("arbor_group_tree/zdir");
    _write_file("arbor_group_tree/afile.txt");

    ArborOptions group = DEFAULT_INITIALIZATION;

    group.root   = "arbor_group_tree";
    group.format = ARBOR_FORMAT_PATHS;
    group.color  = ARBOR_COLOR_NEVER;

    _render_to_buffer(&group, buffer, sizeof(buffer));
    test_expect_true(test, "directories lead by default",
        char_find_1(buffer, 0, "zdir") < char_find_1(buffer, 0, "afile.txt"));

    group.no_dirs_first = true;
    _render_to_buffer(&group, buffer, sizeof(buffer));
    test_expect_true(test, "no-dirs-first sorts them together",
        char_find_1(buffer, 0, "afile.txt") < char_find_1(buffer, 0, "zdir"));

    remove("arbor_group_tree/afile.txt");
    dir_remove_1("arbor_group_tree/zdir");
    dir_remove_1("arbor_group_tree");

    test_case_end(test);
}

static void _test_arbor_meta(Test *const test) {
    test_case_begin(test, "--meta envelope is opt-in");

    _make_tree();

    char buffer[8192]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_test_tree";
    options.format = ARBOR_FORMAT_JSON;
    options.color  = ARBOR_COLOR_NEVER;

    // THE compatibility regression test. The envelope changes the shape every existing json
    // consumer parses, so it must be absent unless asked for - if this ever fails, the
    // release is a MAJOR, not the MINOR it is versioned as.
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "no envelope by default",  char_contains_1(buffer, "\"arbor\""));
    test_expect_false(test, "no tree key by default",  char_contains_1(buffer, "\"tree\""));
    test_expect_true(test, "bare object by default",   buffer[0] == '{' && buffer[1] == ' ');

    options.meta = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "envelope names the tool",   char_contains_1(buffer, "\"arbor\":"));
    test_expect_true(test, "envelope carries version",  char_contains_1(buffer, "\"version\": \"" ARBOR_VERSION "\""));
    test_expect_true(test, "envelope carries a stamp",  char_contains_1(buffer, "\"generated_at\": \"20"));
    test_expect_true(test, "envelope lists the roots",  char_contains_1(buffer, "\"roots\": [ \"arbor_test_tree\" ]"));
    test_expect_true(test, "tree hangs off the key",    char_contains_1(buffer, "\"tree\":"));

    // csv: '#' preamble lines, equally opt-in (a strict reader would reject them).
    options.format = ARBOR_FORMAT_CSV;
    options.meta   = false;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "no csv preamble by default", char_contains_1(buffer, "#arbor"));
    test_expect_true(test, "header row is still first",   buffer[0] == 'p');

    options.meta = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "csv preamble carries version", char_contains_1(buffer, "#arbor version=" ARBOR_VERSION));
    test_expect_true(test, "csv preamble carries root",    char_contains_1(buffer, "#arbor root=arbor_test_tree"));
    test_expect_true(test, "preamble precedes the header",
        char_find_1(buffer, 0, "#arbor") < char_find_1(buffer, 0, "path,name,type,depth"));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_format_polish(Test *const test) {
    test_case_begin(test, "mermaid classDef / --no-fence, html title / --collapsed");

    _make_tree();

    char buffer[8192]    = DEFAULT_INITIALIZATION;
    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root   = "arbor_test_tree";
    options.format = ARBOR_FORMAT_MERMAID;
    options.color  = ARBOR_COLOR_NEVER;

    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "fenced by default",       char_contains_1(buffer, "```mermaid"));
    test_expect_true(test, "classDef is emitted",     char_contains_1(buffer, "classDef arborDirectory"));
    test_expect_true(test, "directory carries class", char_contains_1(buffer, "class n0 arborDirectory;"));

    options.no_fence = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "--no-fence drops the fence", char_contains_1(buffer, "```"));
    test_expect_true(test, "graph itself survives",       char_contains_1(buffer, "graph TD"));

    options.format = ARBOR_FORMAT_HTML;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "title names the root",    char_contains_1(buffer, "<title>arbor_test_tree</title>"));
    test_expect_true(test, "heading names the root",  char_contains_1(buffer, "<h1>arbor_test_tree</h1>"));
    test_expect_true(test, "expanded by default",     char_contains_1(buffer, "<details open>"));

    options.collapsed = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_false(test, "--collapsed drops open",  char_contains_1(buffer, "<details open>"));
    test_expect_true(test, "details element remains",  char_contains_1(buffer, "<details><summary>"));

    _remove_tree();

    test_case_end(test);
}

static void _test_arbor_multi_root(Test *const test) {
    test_case_begin(test, "several roots render as one document");

    dir_create_1("arbor_root_a");
    dir_create_1("arbor_root_b");
    _write_file("arbor_root_a/one.txt");
    _write_file("arbor_root_b/two.txt");

    char buffer[8192]           = DEFAULT_INITIALIZATION;
    char const *const both[]    = { "arbor_root_a", "arbor_root_b", nullptr };
    char const *const single[]  = { "arbor_root_a", nullptr };
    ArborOptions options        = DEFAULT_INITIALIZATION;

    options.roots  = both;
    options.format = ARBOR_FORMAT_PATHS;
    options.color  = ARBOR_COLOR_NEVER;

    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "first root present",  char_contains_1(buffer, "arbor_root_a/one.txt"));
    test_expect_true(test, "second root present", char_contains_1(buffer, "arbor_root_b/two.txt"));
    test_expect_true(test, "roots keep their order",
        char_find_1(buffer, 0, "arbor_root_a") < char_find_1(buffer, 0, "arbor_root_b"));

    // THE json arity rule. One root keeps the bare object every existing consumer parses;
    // two or more become an array. Both halves are asserted, because only the pair of them
    // proves the shape is chosen by count rather than fixed either way.
    options.format = ARBOR_FORMAT_JSON;
    options.roots  = single;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "one root stays an object", buffer[0] == '{');

    options.roots = both;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_true(test, "two roots become an array", buffer[0] == '[');
    test_expect_true(test, "array closes",              char_contains_1(buffer, "\n]"));
    test_expect_true(test, "both trees are inside",     char_contains_1(buffer, "one.txt") && char_contains_1(buffer, "two.txt"));

    // The document wrapper is written ONCE, not per root - the failure this guards against
    // is two <html> documents concatenated into one file.
    options.format = ARBOR_FORMAT_HTML;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_u(test, "one doctype for two roots", 1, char_find_count_1(buffer, "<!DOCTYPE html>"));
    test_expect_u(test, "one heading per root",      2, char_find_count_1(buffer, "<h1>"));

    // Mermaid node ids must not restart per root, or the second tree would splice itself
    // onto the first through colliding node names.
    options.format = ARBOR_FORMAT_MERMAID;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_u(test, "one graph header",   1, char_find_count_1(buffer, "graph TD"));
    test_expect_u(test, "n0 declared once",   1, char_find_count_1(buffer, "n0[\""));
    test_expect_u(test, "no id collision",    1, char_find_count_1(buffer, "n2[\""));

    // The summary is combined, not printed per root: 0 directories and 2 files across both.
    options.format  = ARBOR_FORMAT_TREE;
    options.summary = true;
    _render_to_buffer(&options, buffer, sizeof(buffer));
    test_expect_u(test, "one summary line", 1, char_find_count_1(buffer, "directories,"));
    test_expect_true(test, "summary totals both roots", char_contains_1(buffer, "0 directories, 2 files"));

    // An unreadable root costs that root, not the run.
    char const *const mixed[] = { "arbor_root_a", "arbor_no_such_root", nullptr };

    options.roots   = mixed;
    options.format  = ARBOR_FORMAT_PATHS;
    options.summary = false;

    char const *const path = "arbor_partial.tmp";
    FILE *const handle     = fopen(path, "w+b");

    test_expect_true(test, "partial-render sink opened", handle != nullptr);

    // Guarded rather than returned from: this case created fixture directories above, and an
    // early return would strand them for the NEXT run to trip over. The cleanup below is the
    // single exit, so the sink failing costs only the assertions that needed it.
    if (handle != nullptr) {
        options.out = handle;
        test_expect_false(test, "a bad root fails the run", arbor_run(&options));

        rewind(handle);

        USize const read = fread(buffer, 1, sizeof(buffer) - 1, handle);

        buffer[read] = '\0';

        fclose(handle);
        remove(path);

        test_expect_true(test, "the good root still rendered", char_contains_1(buffer, "arbor_root_a/one.txt"));
    }

    remove("arbor_root_a/one.txt");
    remove("arbor_root_b/two.txt");
    dir_remove_1("arbor_root_a");
    dir_remove_1("arbor_root_b");

    test_case_end(test);
}

static void _test_arbor_cycle_guard(Test *const test) {
    test_case_begin(test, "--follow-symlinks cycle guard");

    dir_create_1("arbor_cycle_tree");
    dir_create_1("arbor_cycle_tree/sub");
    _write_file("arbor_cycle_tree/sub/f.txt");

    // A link at sub/loop pointing back at the tree root loops forever without the guard.
    bool linked = false;

#ifdef _WIN32
    linked = system("cmd /c mklink /J arbor_cycle_tree\\sub\\loop arbor_cycle_tree >nul 2>&1") == 0;
#else
    linked = symlink("..", "arbor_cycle_tree/sub/loop") == 0;
#endif

    // Some filesystems (e.g. WSL over drvfs) can't create links — skip rather than fail
    // there; native Linux and Windows junctions exercise the guard for real.
    if (linked) {
        char buffer[8192]    = DEFAULT_INITIALIZATION;
        ArborOptions options = DEFAULT_INITIALIZATION;

        options.root            = "arbor_cycle_tree";
        options.format          = ARBOR_FORMAT_TREE;
        options.color           = ARBOR_COLOR_NEVER;
        options.follow_symlinks = true;

        // Completing at all proves the guard halted the otherwise-infinite recursion.
        _render_to_buffer(&options, buffer, sizeof(buffer));
        test_expect_true(test, "guard flags the cycle", char_contains_1(buffer, "[recursive"));
        test_expect_true(test, "still shows the real file", char_contains_1(buffer, "f.txt"));

        // --classify marks a link with '@'.
        options.classify = true;
        _render_to_buffer(&options, buffer, sizeof(buffer));
        test_expect_true(test, "classify marks link with @", char_contains_1(buffer, "loop@"));

#ifdef _WIN32
        system("cmd /c rmdir arbor_cycle_tree\\sub\\loop >nul 2>&1");
#else
        remove("arbor_cycle_tree/sub/loop");
#endif
    }

    remove("arbor_cycle_tree/sub/f.txt");
    dir_remove_1("arbor_cycle_tree/sub");
    dir_remove_1("arbor_cycle_tree");

    test_case_end(test);
}

int main(void) {
    LogConfig const log_config = {
        .level             = LOG_LEVEL_ERROR,
        .stream            = stdout,
        .timestamp_enabled = true,
        .autoflush         = true
    };

    log_init(log_config);

    Test test = test_init("test/test_all.c");

    test_suite_begin(&test, "arbor");
    _test_file_metadata(&test);
    _test_arbor_skeleton(&test);
    _test_arbor_walk(&test);
    _test_arbor_formats(&test);
    _test_arbor_details(&test);
    _test_arbor_du(&test);
    _test_arbor_rainbow(&test);
    _test_arbor_no_lines(&test);
    _test_arbor_natural_sort(&test);
    _test_arbor_prune(&test);
    _test_arbor_path_glob(&test);
    _test_arbor_json_detail(&test);
    _test_arbor_du_dirs_only(&test);
    _test_arbor_depth_counts(&test);
    _test_arbor_trailing_slash(&test);
    _test_arbor_from_file(&test);
    _test_arbor_print0(&test);
    _test_arbor_filelimit(&test);
    _test_arbor_min_size(&test);
    _test_arbor_sort_none(&test);
    _test_arbor_meta(&test);
    _test_arbor_format_polish(&test);
    _test_arbor_multi_root(&test);
    _test_arbor_cycle_guard(&test);
    test_suite_end(&test);

    return test_uninit(&test);
}
