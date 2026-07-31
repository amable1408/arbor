#include <argparse/argparse.h>
#include <log/log.h>

#include "arbor.h"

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

    return ARBOR_SORT_NAME;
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
    AL_Str const *const list = argparse_get_list_str(parser, name);

    if (list == nullptr) {
        return nullptr;
    }

    USize const size = al_str_get_size(list);

    if (size == 0) {
        return nullptr;
    }

    char **const out = (char**) memory_alloc((size + 1) * sizeof(char*));

    error_check_null(LOG_METADATA, "out", (void*) out);

    for (USize i = 0; i < size; i += 1) {
        Str const *const item = al_str_at(list, i);
        USize const item_size = str_get_size(item);

        // char_new_3 aborts on a zero-length copy; an empty glob becomes an owned "".
        if (item_size == 0) {
            out[i]    = char_new_1(1);
            out[i][0] = '\0';
        } else {
            out[i] = char_new_3(str_get_data(item), item_size);
        }
    }

    out[size] = nullptr;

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

    argparse_version(parser, "arbor 1.0");

    Arg *const dir = argparse_positional(parser, "dir", ARG_STRING,
        "Directory to export (default: current directory); with --from-file, the root label and the base for resolving listed paths.");
    argparse_set_nargs_maybe(dir);
    argparse_set_default_raw(dir, ".");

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

    argparse_flag(parser, "-s", "--size", "Show file sizes.");
    argparse_flag(parser, nullptr, "--bytes", "Show raw byte counts instead of human units.");
    argparse_flag(parser, nullptr, "--du", "Show directory sizes (recursive total of shown contents; implies --size).");
    argparse_flag(parser, "-t", "--mtime", "Show last-modified dates.");
    argparse_flag(parser, "-c", "--counts", "Show child counts on directories.");
    argparse_flag(parser, "-F", "--classify", "Append '/' to directories and '@' to links.");
    argparse_flag(parser, "-r", "--reverse", "Reverse the sort order.");
    argparse_flag(parser, nullptr, "--no-summary", "Omit the trailing summary line.");
    argparse_flag(parser, nullptr, "--print0", "Separate paths-format entries with NUL instead of newline (xargs -0).");

    Arg *const sort = argparse_option(parser, nullptr, "--sort", ARG_STRING, "Sort key: name, size, mtime, or ext.");
    argparse_set_choices(sort, (char const *const[]) { "name", "size", "mtime", "ext", nullptr });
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
    char const *const dir_arg   = argparse_get_raw(parser, "dir");
    char const *const from_file = argparse_get_raw(parser, "from-file");
    char const *const root_arg  = memory_empty((void*) dir_arg) ? "." : dir_arg;
    bool source_ok              = true;

    if (!memory_empty((void*) from_file)) {
        if (!(from_file[0] == '-' && from_file[1] == '\0')) {
            FILE *probe = file_open_1(from_file, "rb");

            source_ok = !memory_empty((void*) probe);

            if (source_ok) {
                file_close(&probe);
            }
        }
    } else {
        source_ok = dir_exists_1(root_arg);
    }

    if (!source_ok) {
        fprintf(stderr, "arbor: cannot read '%s'\n", memory_empty((void*) from_file) ? root_arg : from_file);
        argparse_delete(&parser);

        return 1;
    }

    char const *const output_path = argparse_get_raw(parser, "output");
    FILE *out                     = stdout;

    if (!memory_empty((void*) output_path)) {
        out = file_open_1(output_path, "wb");

        if (memory_empty((void*) out)) {
            fprintf(stderr, "arbor: cannot open output file '%s'\n", output_path);
            argparse_delete(&parser);

            return 1;
        }
    }

    char **const exclude = _arbor_string_list(parser, "exclude");
    char **const include = _arbor_string_list(parser, "include");

    ArborOptions options = DEFAULT_INITIALIZATION;

    options.root            = argparse_get_raw(parser, "dir");
    options.from_file       = argparse_get_raw(parser, "from-file");
    options.format          = _arbor_format_from_name(argparse_get_raw(parser, "format"));
    options.sort            = _arbor_sort_from_name(argparse_get_raw(parser, "sort"));
    options.color           = _arbor_color_from_name(argparse_get_raw(parser, "color"));
    options.rainbow         = argparse_get_bool(parser, "rainbow");
    options.depth           = (U32) argparse_get_number_u(parser, "depth");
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
    options.exclude         = (char const *const *) exclude;
    options.include         = (char const *const *) include;
    options.summary         = !argparse_get_bool(parser, "no-summary");
    options.print0          = argparse_get_bool(parser, "print0");
    options.out             = out;

    // --bytes shows raw counts, which only make sense with the size column on.
    if (options.show_bytes) {
        options.show_size = true;
    }

    bool const ok = arbor_run(&options);

    if (!ok) {
        char const *const target = !memory_empty((void*) options.from_file) ? options.from_file
            : !memory_empty((void*) options.root)                           ? options.root
            : ".";

        fprintf(stderr, "arbor: cannot read '%s'\n", target);
    }

    _arbor_string_list_free(exclude);
    _arbor_string_list_free(include);

    if (out != stdout) {
        file_close(&out);
    }

    argparse_delete(&parser);

    return ok ? 0 : 1;
}
// @audited cfw style=60fc1a36f7a8 memsec=60fc1a36f7a8 test=60fc1a36f7a8 design=f6f548fd32ba