/*
 * arbor.h - Directory-tree exporter: render a directory's structure in many formats.
 *
 * Features:
 *   - Walks a directory into an in-memory tree (names + hierarchy; no file contents),
 *     or builds the tree from a newline-separated path list (from_file / stdin).
 *   - Renders that tree as: tree (box-drawing), markdown, json, yaml, mermaid, html,
 *     csv, or a flat path list. json / yaml / csv carry size and mtime when requested.
 *   - Filtering (dotfiles, glob include/exclude, depth, dirs-only, prune, filelimit,
 *     min_size), optional detail columns (size / mtime / child counts / classify), and
 *     sorting.
 *   - Symbolic links and directory junctions are NOT followed by default (rendered as
 *     leaves); follow_symlinks opts in, guarded against cycles.
 *   - Several roots in one run (roots): each is rendered as its own tree inside one
 *     document, with a single combined summary.
 *   - An optional provenance envelope (meta) on the json and csv formats.
 *
 * Usage Examples:
 *   @code
 *   ArborOptions options = DEFAULT_INITIALIZATION;
 *   options.root   = "src";
 *   options.format = ARBOR_FORMAT_TREE;
 *   options.out    = stdout;
 *   arbor_run(&options);
 *   @endcode
 *
 * Error Handling:
 *   - arbor_run validates its arguments via error_check and returns false on an
 *     unreadable root; individual unreadable subdirectories are marked and skipped
 *     (the run continues).
 *
 * Thread Safety:
 *   - Not thread-safe; a run is single-threaded.
 *
 * Memory Management:
 *   - The tree is heap-allocated and freed recursively before arbor_run returns;
 *     callers own nothing.
 *
 * Performance Characteristics:
 *   - One pass over the directory tree; O(entries) time and memory.
 *   - The walk and renderers recurse one frame per directory level. Depth is bounded (by
 *     PATH_MAX on disk, the path-list line limit for from_file, and a hard 4096-level cap),
 *     so arbor is safe on a conventional stack; calling arbor_run from a very small-stack
 *     thread (well under ~1 MB) with a deep tree is not supported.
 *
 * Dependencies:
 *   - <dir/dir.h> for the directory walk and <file/file.h> for path metadata, plus
 *     the framework type/string/diagnostic chain they pull in.
 *
 * See arbor.c for implementation details.
 */

#ifndef ARBOR_ARBOR_H
#define ARBOR_ARBOR_H

/*==============================================================================
 * MARK: - Includes
 *============================================================================*/

#include <stdlib.h>

#include <datetime/datetime.h>
#include <dir/dir.h>
#include <file/file.h>

/*==============================================================================
 * MARK: - Macros and Constants
 *============================================================================*/

// Semantic Versioning 2.0.0. Single source of truth: main_arbor.c reports it through
// --version and the metadata envelope stamps it into the output, so the two can never
// disagree about which build produced a document.
#define ARBOR_VERSION "1.1.0"

/*==============================================================================
 * MARK: - Types
 *============================================================================*/

/**
 * @brief Output format selected for a run.
 */
typedef enum ArborFormat : U32 {
    ARBOR_FORMAT_TREE,
    ARBOR_FORMAT_MARKDOWN,
    ARBOR_FORMAT_JSON,
    ARBOR_FORMAT_YAML,
    ARBOR_FORMAT_MERMAID,
    ARBOR_FORMAT_HTML,
    ARBOR_FORMAT_CSV,
    ARBOR_FORMAT_PATHS
} ArborFormat;

/**
 * @brief Sort key for entries within a directory.
 */
typedef enum ArborSort : U32 {
    ARBOR_SORT_NAME,
    ARBOR_SORT_SIZE,
    ARBOR_SORT_MTIME,
    ARBOR_SORT_EXT,
    // Appended rather than slotted in beside NAME so every existing enumerator keeps its
    // value: a caller that stored one is unaffected by the addition.
    ARBOR_SORT_NONE
} ArborSort;

/**
 * @brief When to colorize the tree output.
 */
typedef enum ArborColor : U32 {
    ARBOR_COLOR_AUTO,
    ARBOR_COLOR_ALWAYS,
    ARBOR_COLOR_NEVER
} ArborColor;

/**
 * @brief A single export run's configuration.
 *
 * Zero-initialize with DEFAULT_INITIALIZATION; set at least root (or roots) and out.
 */
typedef struct ArborOptions {
    char const        *root;            /**< Directory to export (nullptr -> "."). Ignored when roots is set. */
    char const *const *roots;           /**< nullptr-terminated root list, or nullptr to use root alone. */
    char const        *from_file;       /**< Read the tree from this path list instead of walking disk ("-" = stdin). */
    ArborFormat        format;          /**< Output format. */
    ArborSort          sort;            /**< Entry sort key (default: name). */
    ArborColor         color;           /**< Colorization policy (tree format only). */
    bool               rainbow;         /**< Color each depth level a distinct hue (tree format; follows color policy). */
    U32                depth;           /**< Max depth (0 -> unlimited). */
    USize              filelimit;       /**< Do not descend a directory holding more than this many entries (0 -> unlimited). */
    USize              min_size;        /**< Drop files smaller than this many bytes (0 -> no minimum). */
    bool               ascii;           /**< Use ASCII connectors instead of box-drawing. */
    bool               no_lines;        /**< Drop the tree connectors; show only indented names. */
    bool               follow_symlinks; /**< Descend into symlinks / junctions (cycle-guarded). */
    bool               all;             /**< Include dotfiles. */
    bool               dirs_only;       /**< List directories only. */
    bool               prune;           /**< Drop directories with no file descendant. */
    bool               classify;        /**< Append '/' to directory names. */
    bool               show_size;       /**< Show file sizes. */
    bool               show_bytes;      /**< Show raw byte counts instead of human units. */
    bool               show_mtime;      /**< Show last-modified dates. */
    bool               show_counts;     /**< Show child counts on directories. */
    bool               du;              /**< Show directory sizes (recursive total of shown contents; implies size). */
    bool               reverse;         /**< Reverse the sort order. */
    bool               no_dirs_first;   /**< Do not group directories ahead of files; sort every entry together. */
    bool               summary;         /**< Print the trailing "N directories, M files" line. */
    bool               print0;          /**< Separate paths-format entries with NUL instead of newline. */
    bool               meta;            /**< Emit the provenance envelope (json object wrapper / csv comment preamble). */
    bool               no_fence;        /**< Mermaid: omit the ```mermaid code fence around the graph. */
    bool               collapsed;       /**< HTML: render every directory collapsed instead of open. */
    char const *const *exclude;         /**< nullptr-terminated exclude globs, or nullptr. */
    char const *const *include;         /**< nullptr-terminated include globs, or nullptr. */
    FILE              *out;             /**< Destination stream. */
} ArborOptions;

/*==============================================================================
 * MARK: - API
 *============================================================================*/

/**
 * @brief Walk options->root (or every entry of options->roots) and render the result to
 *        options->out in options->format.
 *
 * With several roots the output stays ONE document: the format's prologue and epilogue are
 * written once and each root contributes a tree inside them. json is the one format whose
 * shape depends on the count - a single root emits the bare object it always has, two or
 * more emit an array of those objects - so existing single-root consumers are unaffected.
 *
 * @param options Run configuration. Must not be nullptr; out must not be nullptr.
 * @return true on success; false if any root directory could not be read (the roots that
 *         could be read are still rendered).
 *
 * @note This call can TERMINATE THE PROCESS on allocation failure, in one of two ways:
 *       abort() with a diagnostic at arbor's own guard sites, or a fault inside the framework
 *       allocator anywhere else - the shipped build compiles CFW's error_check_* away, so a
 *       failed allocation there is written through rather than reported. The second is by far
 *       the more common of the two. Neither flushes stdio, so an in-progress `out` file is
 *       left truncated. An embedder that cannot tolerate either should not link this as a
 *       library; build with ERROR_CHECK_ENABLED to get a diagnosed abort in both cases.
 */
bool arbor_run(ArborOptions const *const options);

#endif // ARBOR_ARBOR_H
