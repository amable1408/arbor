#include <argparse/argparse.h>
#include <log/log.h>

#include "arbor.h"

/*==============================================================================
 * MARK: - Macros and Constants
 *============================================================================*/

// --min-size suffix multipliers. Binary (1024-based), matching the human units the size
// column already prints - so `--min-size 1K` and a displayed "1.0 K" mean the same amount.
// Unsigned-suffixed deliberately: as plain ints the gibibyte product still fits INT_MAX, but
// extending the family one step (a tebibyte, the obvious next edit) would be signed overflow
// - undefined behavior, which at -O3 could fold away the overflow guard in the parser below.
#define _ARBOR_BYTES_PER_GIBIBYTE (_ARBOR_BYTES_PER_MEBIBYTE * _ARBOR_BYTES_PER_KIBIBYTE)
#define _ARBOR_BYTES_PER_KIBIBYTE 1024ULL
#define _ARBOR_BYTES_PER_MEBIBYTE (_ARBOR_BYTES_PER_KIBIBYTE * _ARBOR_BYTES_PER_KIBIBYTE)

/*==============================================================================
 * MARK: - Helpers
 *============================================================================*/

static ArborFormat _arbor_format_from_name(char const *const name) {
    error_check_null(LOG_METADATA, "name", (void*) name);

    if (char_compare_equal_1(name, "markdown")) { return ARBOR_FORMAT_MARKDOWN; }
    if (char_compare_equal_1(name, "json"))     { return ARBOR_FORMAT_JSON; }
    if (char_compare_equal_1(name, "yaml"))     { return ARBOR_FORMAT_YAML; }
    if (char_compare_equal_1(name, "mermaid"))  { return ARBOR_FORMAT_MERMAID; }
    if (char_compare_equal_1(name, "html"))     { return ARBOR_FORMAT_HTML; }
    if (char_compare_equal_1(name, "csv"))      { return ARBOR_FORMAT_CSV; }
    if (char_compare_equal_1(name, "paths"))    { return ARBOR_FORMAT_PATHS; }

    return ARBOR_FORMAT_TREE;
}

static ArborSort _arbor_sort_from_name(char const *const name) {
    error_check_null(LOG_METADATA, "name", (void*) name);

    if (char_compare_equal_1(name, "size"))  { return ARBOR_SORT_SIZE; }
    if (char_compare_equal_1(name, "mtime")) { return ARBOR_SORT_MTIME; }
    if (char_compare_equal_1(name, "ext"))   { return ARBOR_SORT_EXT; }
    if (char_compare_equal_1(name, "none"))  { return ARBOR_SORT_NONE; }

    return ARBOR_SORT_NAME;
}

// Parse a --min-size argument: a decimal byte count, optionally suffixed K, M, or G (powers
// of 1024, matching the human units the size column already prints). Returns false on any
// other text and on an overflowing product - saturating instead would silently apply a
// threshold the user never asked for.
static bool _arbor_bytes_from_text(char const *const text, USize *const out) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "text", (void*) text);
    error_check_null(LOG_METADATA, "out", (void*) out);

    USize const size = char_length(text);

    if (size == 0) {
        trace_log_pop();

        return false;
    }

    char const suffix = text[size - 1];
    USize multiplier  = 1;

    if (suffix == 'K' || suffix == 'k') {
        multiplier = _ARBOR_BYTES_PER_KIBIBYTE;
    }
    else if (suffix == 'M' || suffix == 'm') {
        multiplier = _ARBOR_BYTES_PER_MEBIBYTE;
    }
    else if (suffix == 'G' || suffix == 'g') {
        multiplier = _ARBOR_BYTES_PER_GIBIBYTE;
    }

    USize const digits = multiplier == 1 ? size : size - 1;
    char buffer[32]    = DEFAULT_INITIALIZATION;

    // A count too long to be a real byte total would overflow anyway; rejecting it here keeps
    // the copy in bounds without a second overflow path.
    if (digits == 0 || digits >= sizeof(buffer)) {
        trace_log_pop();

        return false;
    }

    // char_copy_3 does NOT write a terminator. buffer is zero-filled and digits is strictly
    // below its capacity, so the byte past the copy is already '\0'; it is set again anyway
    // rather than resting on that.
    char_copy_3(buffer, sizeof(buffer), text, digits);

    buffer[digits] = '\0';

    USize value = 0;

    if (!char_try_to_number_u(buffer, &value)) {
        trace_log_pop();

        return false;
    }

    if (multiplier != 1 && value > USIZE_MAX / multiplier) {
        trace_log_pop();

        return false;
    }

    *out = value * multiplier;

    trace_log_pop();

    return true;
}

static ArborColor _arbor_color_from_name(char const *const name) {
    error_check_null(LOG_METADATA, "name", (void*) name);

    if (char_compare_equal_1(name, "always")) { return ARBOR_COLOR_ALWAYS; }
    if (char_compare_equal_1(name, "never"))  { return ARBOR_COLOR_NEVER; }

    return ARBOR_COLOR_AUTO;
}

// Build a nullptr-terminated array of owned C-string copies from a collected list
// argument, or nullptr when the argument was not given. The elements are owned by the
// array (treat their contents as read-only); free the whole thing with
// _arbor_string_list_free.
static char** _arbor_string_list(ArgParser const *const parser, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "parser", (void*) parser);
    error_check_null(LOG_METADATA, "name", (void*) name);

    AL_Str const *const list = argparse_get_list_str(parser, name);

    if (list == nullptr) {
        trace_log_pop();

        return nullptr;
    }

    USize const size = al_str_get_size(list);

    if (size == 0) {
        trace_log_pop();

        return nullptr;
    }

    char **const out = (char**) memory_alloc((size + 1) * sizeof(char*));

    error_check_null(LOG_METADATA, "out", (void*) out);

    for (USize i = 0; i < size; i += 1) {
        Str const *const item = al_str_at(list, i);
        USize const item_size = str_get_size(item);

        // An empty glob (e.g. -e "") is carried as str_init_1, whose data is nullptr - and
        // char_new_3 still rejects a null source (the zero SIZE is fine since "" became a
        // legal value, but the null pointer is a separate guard). Build the owned "" directly.
        if (item_size == 0) {
            out[i]    = char_new_1(1);
            out[i][0] = '\0';
        }
        else {
            out[i] = char_new_3(str_get_data(item), item_size);
        }
    }

    out[size] = nullptr;

    trace_log_pop();

    return out;
}

static void _arbor_string_list_free(char **const list) {
    if (list == nullptr) {
        return;
    }

    for (USize i = 0; list[i] != nullptr; i += 1) {
        char_delete(list[i]);
    }

    memory_free(list);
}

/*==============================================================================
 * MARK: - Entry
 *============================================================================*/

int main(int argc, char **argv) {
    LogConfig const log_config = { .level = LOG_LEVEL_ERROR, .stream = stderr, .timestamp_enabled = false, .autoflush = true };

    log_init(log_config);

#ifdef _WIN32
    // Render box-drawing glyphs correctly on the Windows console; harmless when redirected.
    SetConsoleOutputCP(CP_UTF8);
#endif

    ArgParser *parser = argparse_new("arbor", "Export a directory's structure in many formats.");

    argparse_version(parser, "arbor " ARBOR_VERSION);

    // nargs_any rather than a default: several roots render as several trees inside one
    // document, and an empty list is what selects the "." default further down.
    Arg *const dir = argparse_positional(parser, "dir", ARG_STRING,
        "Directories to export (default: current directory; repeatable); with --from-file, the single root label and the base for resolving listed paths.");
    argparse_set_nargs_any(dir);

    Arg *const format = argparse_option(parser, "-f", "--format", ARG_STRING, "Output format.");
    argparse_set_choices(format, (char const *const[]) { "tree", "markdown", "json", "yaml", "mermaid", "html", "csv", "paths", nullptr });
    argparse_set_default_raw(format, "tree");

    argparse_option(parser, "-o", "--output", ARG_STRING, "Write to FILE instead of stdout.");
    argparse_option(parser, nullptr, "--from-file", ARG_STRING, "Build the tree from a newline-separated path list ('-' = stdin).");
    argparse_option(parser, "-L", "--depth", ARG_NUMBER_U, "Descend at most this many levels (0 = unlimited).");
    argparse_flag(parser, "-a", "--all", "Include entries whose name starts with a dot.");
    argparse_flag(parser, "-d", "--dirs-only", "List directories only.");
    argparse_flag(parser, "-l", "--follow-symlinks", "Descend into symlinks and junctions (cycle-guarded).");
    argparse_flag(parser, "-p", "--prune", "Drop directories that contain no files (after filtering).");
    argparse_flag(parser, nullptr, "--ascii", "Use ASCII connectors instead of box-drawing.");
    argparse_flag(parser, nullptr, "--no-lines", "Drop the tree connectors; show only indented names.");
    argparse_append(parser, "-e", "--exclude", ARG_STRING, "Exclude entries matching a glob (a glob with '/' matches the path; repeatable).");
    argparse_append(parser, "-i", "--include", ARG_STRING, "Keep only files matching a glob (a glob with '/' matches the path; repeatable).");
    argparse_option(parser, nullptr, "--filelimit", ARG_NUMBER_U, "Do not descend directories holding more than this many entries (0 = unlimited).");
    argparse_option(parser, nullptr, "--min-size", ARG_STRING, "Drop files smaller than SIZE bytes (K, M, G suffixes are powers of 1024).");

    argparse_flag(parser, "-s", "--size", "Show file sizes.");
    argparse_flag(parser, nullptr, "--bytes", "Show raw byte counts instead of human units.");
    argparse_flag(parser, nullptr, "--du", "Show directory sizes (recursive total of shown contents; implies --size).");
    argparse_flag(parser, "-t", "--mtime", "Show last-modified dates.");
    argparse_flag(parser, "-c", "--counts", "Show child counts on directories.");
    argparse_flag(parser, "-F", "--classify", "Append '/' to directories and '@' to links.");
    argparse_flag(parser, "-r", "--reverse", "Reverse the sort order.");
    argparse_flag(parser, nullptr, "--no-dirs-first", "Do not group directories ahead of files; sort every entry together.");
    argparse_flag(parser, nullptr, "--no-summary", "Omit the trailing summary line.");
    argparse_flag(parser, nullptr, "--print0", "Separate paths-format entries with NUL instead of newline (xargs -0).");
    argparse_flag(parser, nullptr, "--meta", "Stamp version, timestamp and roots into the output (json envelope / csv preamble).");
    argparse_flag(parser, nullptr, "--no-fence", "Mermaid: omit the ```mermaid code fence around the graph.");
    argparse_flag(parser, nullptr, "--collapsed", "HTML: render every directory collapsed instead of open.");

    Arg *const sort = argparse_option(parser, nullptr, "--sort", ARG_STRING, "Sort key: name, size, mtime, ext, or none (source order).");
    argparse_set_choices(sort, (char const *const[]) { "name", "size", "mtime", "ext", "none", nullptr });
    argparse_set_default_raw(sort, "name");

    Arg *const color = argparse_option(parser, nullptr, "--color", ARG_STRING, "Colorize tree output: auto, always, or never.");
    argparse_set_choices(color, (char const *const[]) { "auto", "always", "never", nullptr });
    argparse_set_default_raw(color, "auto");

    argparse_flag(parser, nullptr, "--rainbow", "Color each depth level a different color (tree format).");

    ArgParseResult const result = argparse_parse(parser, argc, argv);

    if (result != ARGPARSE_OK) {
        if (result != ARGPARSE_EXIT_HELP && result != ARGPARSE_EXIT_VERSION) {
            char *const message = argparse_error_message(parser);

            if (!memory_empty((void*) message)) { fprintf(stderr, "arbor: %s\n", message); }
        }

        I32 const code = argparse_exit_code(result);

        argparse_delete(&parser);

        return code;
    }

    // Validate the source BEFORE opening -o: file_open_1("wb") truncates the target, so a
    // missing root/list must fail here rather than leave the user's -o file emptied.
    char **const dirs           = _arbor_string_list(parser, "dir");
    char const *const from_file = argparse_get_raw(parser, "from-file");
    USize dirs_size             = 0;

    if (dirs != nullptr) {
        while (dirs[dirs_size] != nullptr) {
            dirs_size += 1;
        }
    }

    char const *const root_arg = dirs_size == 0 ? "." : dirs[0];
    char const *unreadable     = nullptr;

    if (!memory_empty((void*) from_file)) {
        // One path list cannot describe several roots, and quietly ignoring the extras would
        // export something other than what was asked for.
        if (dirs_size > 1) {
            fputs("arbor: --from-file takes at most one root label\n", stderr);
            _arbor_string_list_free(dirs);
            argparse_delete(&parser);

            return 1;
        }

        if (!(from_file[0] == '-' && from_file[1] == '\0')) {
            // file_open_try_1: file_open_1 ends the process on a path that is not there,
            // so this probe - whose entire job is to report that case - could never report it.
            FILE *probe = file_open_try_1(from_file, "rb");

            if (memory_empty((void*) probe)) {
                unreadable = from_file;
            }
            else {
                file_close(&probe);
            }
        }
    }
    else if (dirs_size == 0) {
        if (!dir_exists_1(root_arg)) {
            unreadable = root_arg;
        }
    }
    else {
        // Every root is checked, and the FIRST bad one is named: reporting only after the
        // walk would have already written part of a document built from the good ones.
        for (USize i = 0; i < dirs_size && unreadable == nullptr; i += 1) {
            if (!dir_exists_1(dirs[i])) {
                unreadable = dirs[i];
            }
        }
    }

    if (unreadable != nullptr) {
        fprintf(stderr, "arbor: cannot read '%s'\n", unreadable);
        _arbor_string_list_free(dirs);
        argparse_delete(&parser);

        return 1;
    }

    char const *const output_path = argparse_get_raw(parser, "output");
    FILE *out                     = stdout;

    if (!memory_empty((void*) output_path)) {
        out = file_open_try_1(output_path, "wb");

        if (memory_empty((void*) out)) {
            fprintf(stderr, "arbor: cannot open output file '%s'\n", output_path);
            _arbor_string_list_free(dirs);
            argparse_delete(&parser);

            return 1;
        }
    }

    char **const exclude = _arbor_string_list(parser, "exclude");
    char **const include = _arbor_string_list(parser, "include");

    // Rejected rather than clamped: --min-size is a threshold, and one that silently became
    // some other number would filter the export in a way the user never asked for.
    char const *const min_size_text = argparse_get_raw(parser, "min-size");
    USize min_size                  = 0;

    if (!memory_empty((void*) min_size_text) && !_arbor_bytes_from_text(min_size_text, &min_size)) {
        fprintf(stderr, "arbor: invalid --min-size '%s' (expected a byte count, optionally suffixed K, M or G)\n", min_size_text);
        _arbor_string_list_free(dirs);
        _arbor_string_list_free(exclude);
        _arbor_string_list_free(include);

        if (out != stdout) {
            file_close(&out);
        }

        argparse_delete(&parser);

        return 1;
    }

    // ArborOptions::depth is a U32, and a bare cast would truncate: --depth 4294967296 would
    // wrap to 0, which arbor defines as UNLIMITED - silently turning a limit the user asked
    // for into no limit at all. Saturate instead, so an absurd request still means "as deep
    // as it goes" the honest way.
    USize const depth_requested = argparse_get_number_u(parser, "depth");
    U32 const depth             = depth_requested > (USize) U32_MAX ? U32_MAX : (U32) depth_requested;

    ArborOptions options = DEFAULT_INITIALIZATION;

    // Exactly one of the two is set: `roots` when the user named any, otherwise the single
    // "." default through `root`.
    options.root            = dirs_size == 0 ? "." : nullptr;
    options.roots           = dirs_size == 0 ? nullptr : (char const *const *) dirs;
    options.from_file       = argparse_get_raw(parser, "from-file");
    options.format          = _arbor_format_from_name(argparse_get_raw(parser, "format"));
    options.sort            = _arbor_sort_from_name(argparse_get_raw(parser, "sort"));
    options.color           = _arbor_color_from_name(argparse_get_raw(parser, "color"));
    options.rainbow         = argparse_get_bool(parser, "rainbow");
    options.depth           = depth;
    options.all             = argparse_get_bool(parser, "all");
    options.dirs_only       = argparse_get_bool(parser, "dirs-only");
    options.follow_symlinks = argparse_get_bool(parser, "follow-symlinks");
    options.prune           = argparse_get_bool(parser, "prune");
    options.ascii           = argparse_get_bool(parser, "ascii");
    options.no_lines        = argparse_get_bool(parser, "no-lines");
    options.classify        = argparse_get_bool(parser, "classify");
    options.show_size       = argparse_get_bool(parser, "size");
    options.show_bytes      = argparse_get_bool(parser, "bytes");
    options.du              = argparse_get_bool(parser, "du");
    options.show_mtime      = argparse_get_bool(parser, "mtime");
    options.show_counts     = argparse_get_bool(parser, "counts");
    options.reverse         = argparse_get_bool(parser, "reverse");
    options.no_dirs_first   = argparse_get_bool(parser, "no-dirs-first");
    options.filelimit       = argparse_get_number_u(parser, "filelimit");
    options.min_size        = min_size;
    options.exclude         = (char const *const *) exclude;
    options.include         = (char const *const *) include;
    options.summary         = !argparse_get_bool(parser, "no-summary");
    options.print0          = argparse_get_bool(parser, "print0");
    options.meta            = argparse_get_bool(parser, "meta");
    options.no_fence        = argparse_get_bool(parser, "no-fence");
    options.collapsed       = argparse_get_bool(parser, "collapsed");
    options.out             = out;

    // --bytes shows raw counts, which only make sense with the size column on.
    if (options.show_bytes) {
        options.show_size = true;
    }

    bool const ok = arbor_run(&options);

    // Every root was probed above, so reaching here means one became unreadable in between
    // (deleted, or a directory that exists but cannot be listed). With several roots there is
    // no single name to blame, so the message does not invent one.
    if (!ok) {
        if (dirs_size > 1) {
            fputs("arbor: one or more roots could not be read\n", stderr);
        }
        else {
            char const *const target = !memory_empty((void*) options.from_file) ? options.from_file : root_arg;

            fprintf(stderr, "arbor: cannot read '%s'\n", target);
        }
    }

    _arbor_string_list_free(dirs);
    _arbor_string_list_free(exclude);
    _arbor_string_list_free(include);

    if (out != stdout) {
        file_close(&out);
    }

    argparse_delete(&parser);

    return ok ? 0 : 1;
}
