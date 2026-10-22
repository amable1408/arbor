#include "arbor.h"

#ifdef _WIN32
// The shim comes first by contract; <io.h> is an extras-after header.
#include <platform/windows/windows.h>
#include <io.h>
#else
#include <limits.h>
#include <unistd.h>
#endif

/*==============================================================================
 * MARK: - Macros and Constants
 *============================================================================*/

// Hard recursion backstop when following links, in case link resolution fails to catch a
// cycle (e.g. an unreadable target whose canonical path can't be computed).
#define _ARBOR_FOLLOW_MAX_DEPTH 512

// Longest --from-file line accepted. A path that does not fit is skipped whole rather than
// split into bogus fragments, so this is a documented input limit, not a scratch size.
#define _ARBOR_LINE_BUFFER_SIZE 4096

// Always-on recursion ceiling (defense-in-depth). Real trees are bounded far below this by
// PATH_MAX (disk walk) and the line limit (--from-file), so it never truncates a reachable
// tree; it just guarantees the walk/render recursion is provably bounded on any platform.
// arbor assumes a conventional (>= ~1 MB) stack — see the header note.
#define _ARBOR_MAX_DEPTH 4096

// Mermaid class applied to every directory node, and the classDef that gives it a fill. The
// colors are stated as literal hex rather than theme variables so the graph looks the same in
// a renderer that has no theme configured (GitHub, mermaid.live, a bare mermaid-cli run).
#define _ARBOR_MERMAID_DIRECTORY_CLASS "arborDirectory"
#define _ARBOR_MERMAID_DIRECTORY_STYLE "classDef " _ARBOR_MERMAID_DIRECTORY_CLASS " fill:#dbe7ff,stroke:#3b5fa8,color:#12203a;\n"

// Growth floor for a directory's child array: small enough that a leaf-heavy tree does not
// over-allocate, large enough that typical directories never re-grow.
#define _ARBOR_NODE_CHILDREN_INITIAL_CAPACITY 8

// Capacity for path buffers the OS fills in (realpath / readlink). POSIX requires a realpath
// destination of at least PATH_MAX, so it is taken from the platform rather than assumed;
// Windows exposes no equivalent constant, and GetFinalPathNameByHandleA is length-checked
// against the buffer instead.
// The PATH_MAX fallback is not dead code by accident: glibc only exposes PATH_MAX from
// <limits.h> once a feature-test macro is in effect, and under a bare -std=c23 (which sets
// __STRICT_ANSI__) it is absent. The same macro has to be present anyway for realpath and
// readlink to be declared, so this guard mostly makes that dependency explicit rather than
// accidental - and keeps the file compiling if it is ever built without one.
#ifdef _WIN32
#define _ARBOR_PATH_BUFFER_SIZE 4096
#elif defined(PATH_MAX)
#define _ARBOR_PATH_BUFFER_SIZE PATH_MAX
#else
#define _ARBOR_PATH_BUFFER_SIZE 4096
#endif // _WIN32

/*==============================================================================
 * MARK: - Types
 *============================================================================*/

// One node in the walked directory tree (heap-owned). Internal to the walk/render; the
// public API exchanges only ArborOptions, so this type stays out of arbor.h.
typedef struct ArborNode {
    char const        *name;              /**< Entry name (no path), heap-owned. */
    char const        *link_target;       /**< Symlink target if known, else nullptr (heap-owned). */
    bool               is_dir;            /**< Whether the entry is a directory. */
    bool               is_link;           /**< Whether the entry is a symlink / reparse point. */
    bool               unreadable;        /**< A directory that could not be opened. */
    bool               truncated;         /**< A directory left unwalked at the --depth cut. */
    bool               filelimited;       /**< Truncated specifically by --filelimit (implies truncated). */
    bool               cycle;             /**< A followed link that would re-enter an ancestor. */
    USize              size;              /**< File size in bytes (when collected). */
    I64                mtime;             /**< Last-modified epoch seconds (when collected). */
    struct ArborNode **children;          /**< Child nodes (directories only). */
    USize              children_size;     /**< Number of children. */
    USize              children_capacity; /**< Capacity of the children array. */
} ArborNode;

/*==============================================================================
 * MARK: - Diagnostics
 *============================================================================*/

// Report a failed allocation and end the process.
//
// The shipped build compiles CFW's error_check_* away (see the makefile's ruling of
// 2026-08-14), so memory_alloc no longer aborts when calloc fails - it returns nullptr. At the
// two sites below nothing else guards the result, so without this the caller writes through
// that pointer and the run ends in a bare segfault. This restores the diagnosed abort the
// diagnostic build gives, independently of any -D.
//
// It aborts rather than propagating a failure upward because arbor has nothing useful to do
// with a partial tree: both guarded allocations sit inside a recursive walk whose only honest
// response to OOM is to unwind and stop. Threading nullability through that recursion would
// add three failure paths that all end here anyway.
//
// SCOPE, stated because the two call sites otherwise read as if the file were covered: this
// guards two of arbor's three own allocations - a node and the root list - and nothing else.
// The third, a directory's children array in _arbor_node_add_child, needs no guard: it
// degrades in place, returning false so the caller frees the orphaned child and marks the
// node truncated. Nothing here is a general OOM policy. Allocation failure inside CFW -
// char_new_*, str, dir, argparse - still ends in a fault, because error_check_null was the
// framework-wide guard and it is compiled out here too. A fault-injection sweep over the
// shipped switch set (failing each of the first 300 allocations in turn) reached this function
// 5 times against 55 SIGSEGVs, so treat it as making two specific failures legible, not as
// making OOM safe. Run `mingw32-make diag` for a build where every CFW check is live.
//
// Deliberately NOT traced, unlike every other non-getter static in this file: it never
// returns, so a trace_log_push could never be paired with a pop.
[[noreturn]] static void _arbor_out_of_memory(char const *const what) {
    fputs("arbor: out of memory allocating ", stderr);
    fputs(what, stderr);
    fputc('\n', stderr);

    abort();
}

/*==============================================================================
 * MARK: - Path Helpers
 *============================================================================*/

static char* _arbor_concat(char const *const left, char const *const right) {
    trace_log_push(LOG_METADATA);

    USize const left_size  = char_length(left);
    USize const right_size = char_length(right);
    char *const joined      = char_new_1(left_size + right_size + 1);

    for (USize i = 0; i < left_size; i += 1) {
        joined[i] = left[i];
    }

    for (USize i = 0; i < right_size; i += 1) {
        joined[left_size + i] = right[i];
    }

    joined[left_size + right_size] = '\0';

    trace_log_pop();

    return joined;
}

static char* _arbor_join(char const *const parent, char const *const name) {
    trace_log_push(LOG_METADATA);

    USize const parent_size = char_length(parent);
    USize const name_size   = char_length(name);
    char *const joined       = char_new_1(parent_size + name_size + 2);

    for (USize i = 0; i < parent_size; i += 1) {
        joined[i] = parent[i];
    }

    joined[parent_size] = '/';

    for (USize i = 0; i < name_size; i += 1) {
        joined[parent_size + 1 + i] = name[i];
    }

    joined[parent_size + 1 + name_size] = '\0';

    trace_log_pop();

    return joined;
}

// Owned copy of root with trailing '/'/'\' stripped, so a completed path never gains a
// double separator (e.g. `src/` -> `src`). A lone "/" or a drive root ("C:\") is kept.
static char* _arbor_trim_root(char const *const root) {
    trace_log_push(LOG_METADATA);

    USize length = char_length(root);

    while (length > 1 && (root[length - 1] == '/' || root[length - 1] == '\\') && root[length - 2] != ':') {
        length -= 1;
    }

    char *const trimmed = char_new_3(root, length);

    trace_log_pop();

    return trimmed;
}

// Canonical absolute path (owned), or nullptr if it cannot be resolved. Resolves reparse
// points / symlinks (not just lexically), so the ancestor cycle-guard actually fires on a
// junction that points back up the tree.
static char* _arbor_real_path(char const *const path) {
    trace_log_push(LOG_METADATA);

    char buffer[_ARBOR_PATH_BUFFER_SIZE] = DEFAULT_INITIALIZATION;

#ifdef _WIN32
    // A name Win32 would trim (a component ending in '.' or ' ') would open its twin and
    // report the twin's link target / identity: unresolvable rather than wrong.
    if (file_path_trimmed_windows(path)) {
        trace_log_pop();

        return nullptr;
    }

    // FILE_FLAG_BACKUP_SEMANTICS is required to open a directory handle; the final path
    // name follows reparse points, unlike _fullpath (which is purely lexical).
    HANDLE const handle = CreateFileA(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);

    if (handle == INVALID_HANDLE_VALUE) {
        trace_log_pop();

        return nullptr;
    }

    DWORD const written = GetFinalPathNameByHandleA(handle, buffer, sizeof(buffer), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);

    CloseHandle(handle);

    if (written == 0 || written >= sizeof(buffer)) {
        trace_log_pop();

        return nullptr;
    }

    // Drop the "\\?\" long-path prefix GetFinalPathNameByHandle prepends.
    char const *resolved = buffer;

    if (buffer[0] == '\\' && buffer[1] == '\\' && buffer[2] == '?' && buffer[3] == '\\') {
        resolved += 4;
    }
#else
    // Named rather than compared inline, so the null check reads through memory_empty like
    // every other pointer check in the file (style_guidelines.md §899) without wrapping a
    // side-effecting call inside the cast.
    char const *const canonical_path = realpath(path, buffer);

    if (memory_empty((void*) canonical_path)) {
        trace_log_pop();

        return nullptr;
    }

    // The returned pointer, not `buffer`, even though POSIX realpath returns exactly `buffer`
    // when given one: the two cannot then drift apart if this is ever switched to the
    // allocating form (realpath(path, nullptr)), where reading `buffer` would silently yield
    // the zeroed stack array and lose the resolved path.
    char const *const resolved = canonical_path;
#endif

    USize const length      = char_length(resolved);
    char *const canonical   = length == 0 ? nullptr : char_new_3(resolved, length);

    trace_log_pop();

    return canonical;
}

// Symlink target text (owned) for `name -> target` rendering, or nullptr when unknown.
// POSIX yields the raw target via readlink; Windows resolves the reparse point's final
// path (the same call the cycle-guard uses), so junction targets render there too.
static char* _arbor_link_target(char const *const path) {
    trace_log_push(LOG_METADATA);

#ifdef _WIN32
    char *const target = _arbor_real_path(path);
#else
    char buffer[_ARBOR_PATH_BUFFER_SIZE] = DEFAULT_INITIALIZATION;
    I64 const length                     = (I64) readlink(path, buffer, sizeof(buffer) - 1);
    char *target                         = nullptr;

    if (length > 0) {
        buffer[length] = '\0';

        target = char_new_3(buffer, (USize) length);
    }
#endif

    trace_log_pop();

    return target;
}

/*==============================================================================
 * MARK: - Filtering
 *============================================================================*/

// A glob containing '/' matches against the entry's root-relative path (so `-e build/x`
// works); a slash-free glob matches the bare name, as before.
static bool _arbor_glob_hit(char const *const pattern, char const *const name, char const *const rel) {
    return char_glob_match_1(pattern, char_contains_1(pattern, "/") ? rel : name);
}

static bool _arbor_included(char const *const name, char const *const rel, bool const is_dir, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    if (!options->all && name[0] == '.') {
        trace_log_pop();

        return false;
    }

    if (!memory_empty((void*) options->exclude)) {
        for (USize i = 0; !memory_empty((void*) options->exclude[i]); i += 1) {
            if (_arbor_glob_hit(options->exclude[i], name, rel)) {
                trace_log_pop();

                return false;
            }
        }
    }

    // Include patterns filter files by name; directories are always kept so that a
    // matching entry is never hidden inside a pruned parent (mirrors `tree -P`).
    if (!is_dir && !memory_empty((void*) options->include)) {
        bool matched = false;

        for (USize i = 0; !memory_empty((void*) options->include[i]); i += 1) {
            if (_arbor_glob_hit(options->include[i], name, rel)) {
                matched = true;

                break;
            }
        }

        if (!matched) {
            trace_log_pop();

            return false;
        }
    }

    trace_log_pop();

    return true;
}

/*==============================================================================
 * MARK: - Tree Model
 *============================================================================*/

static ArborNode* _arbor_node_new(char const *const name, USize const name_size, bool const is_dir) {
    trace_log_push(LOG_METADATA);

    ArborNode *const node = (ArborNode*) memory_alloc(sizeof(ArborNode));

    error_check_null(LOG_METADATA, "node", (void*) node);

    // Guarded independently of error_check_null, which is a no-op in the shipped build: the
    // very next statement writes through this pointer. Note the char_new_3 on that same line
    // is NOT guarded here - it faults inside itself on failure. See _arbor_out_of_memory.
    if (memory_empty((void*) node)) {
        _arbor_out_of_memory("a tree node");
    }

    // memory_alloc always zero-initializes, so children / sizes / flags start cleared;
    // only the set fields need writing.
    node->name   = char_new_3(name, name_size);
    node->is_dir = is_dir;

    trace_log_pop();

    return node;
}

// Returns whether `child` was attached. False means the grow failed and `parent` did not take
// ownership, so the caller still owns `child` and must free it - never leave it dangling off a
// `current = child` or a dropped return value.
static bool _arbor_node_add_child(ArborNode *const parent, ArborNode *const child) {
    trace_log_push(LOG_METADATA);

    if (parent->children_size == parent->children_capacity) {
        USize const next = parent->children_capacity == 0 ? _ARBOR_NODE_CHILDREN_INITIAL_CAPACITY : parent->children_capacity * 2;

        // Grown through a temporary rather than assigned straight over parent->children:
        // memory_realloc returns nullptr WITHOUT freeing the old block, so writing the result
        // back directly would drop the only reference to it. Committing only after the check
        // also means the guard still holds in a build that compiles error_check_* away.
        ArborNode **const grown = parent->children_capacity == 0
            ? (ArborNode**) memory_alloc(next * sizeof(ArborNode*))
            : (ArborNode**) memory_realloc(parent->children, parent->children_capacity * sizeof(ArborNode*), next * sizeof(ArborNode*));

        error_check_null(LOG_METADATA, "grown", (void*) grown);

        if (memory_empty((void*) grown)) {
            trace_log_pop();

            return false;
        }

        parent->children          = grown;
        parent->children_capacity = next;
    }

    parent->children[parent->children_size] = child;
    parent->children_size += 1;

    trace_log_pop();

    return true;
}

static void _arbor_node_free(ArborNode *const node) {
    trace_log_push(LOG_METADATA);

    if (memory_empty((void*) node)) {
        trace_log_pop();

        return;
    }

    for (USize i = 0; i < node->children_size; i += 1) {
        _arbor_node_free(node->children[i]);
    }

    if (!memory_empty((void*) node->children)) {
        memory_free(node->children);
    }

    if (!memory_empty((void*) node->link_target)) {
        char_delete((char*) node->link_target);
    }

    char_delete((char*) node->name);
    memory_free(node);

    trace_log_pop();
}

/*==============================================================================
 * MARK: - Sorting
 *============================================================================*/

// qsort has no context parameter; the active run's options are read here. Safe because
// a run is single-threaded and the pointer is set once before any sort.
static ArborOptions const *_arbor_sort_options = nullptr;

// Trace-tracing exception, limited to the guide's "trivial getter helper" class - exactly
// three statics carry no push/pop on that basis, and each is a single `return` of one
// expression with no loop and no statement-level branch (two do select with a ternary):
// _arbor_glob_hit, _arbor_is_terminal and _arbor_node_shows_size. _arbor_out_of_memory is
// untraced for a different and narrower reason: it is [[noreturn]], so a push could never be
// paired with a pop. Every other static in this file is traced, including the comparators on
// the qsort hot path: the cost of a push (a bounds check and three stores) does not buy an
// exemption the guide does not offer.

static I32 _arbor_name_compare(char const *const left, char const *const right) {
    trace_log_push(LOG_METADATA);

    USize i = 0;

    while (left[i] != '\0' && left[i] == right[i]) {
        i += 1;
    }

    I32 const result = (I32) (U8) left[i] - (I32) (U8) right[i];

    trace_log_pop();

    return result;
}

// Human-friendly order: case-insensitive, with runs of digits compared by numeric value
// (so `file2` precedes `file10`). Returns 0 when the two names are equal under those
// rules; callers apply a byte tiebreak so the total order stays deterministic.
static I32 _arbor_natural_compare(char const *const left, char const *const right) {
    trace_log_push(LOG_METADATA);

    USize i = 0;
    USize j = 0;

    while (left[i] != '\0' && right[j] != '\0') {
        U8 const lc = (U8) left[i];
        U8 const rc = (U8) right[j];

        if (lc >= '0' && lc <= '9' && rc >= '0' && rc <= '9') {
            USize const left_zeros  = i;
            USize const right_zeros = j;

            while (left[i] == '0') {
                i += 1;
            }

            while (right[j] == '0') {
                j += 1;
            }

            USize left_end  = i;
            USize right_end = j;

            while (left[left_end] >= '0' && left[left_end] <= '9') {
                left_end += 1;
            }

            while (right[right_end] >= '0' && right[right_end] <= '9') {
                right_end += 1;
            }

            USize const left_digits  = left_end - i;
            USize const right_digits = right_end - j;

            if (left_digits != right_digits) {
                trace_log_pop();

                return left_digits < right_digits ? -1 : 1;
            }

            for (USize k = 0; k < left_digits; k += 1) {
                if (left[i + k] != right[j + k]) {
                    trace_log_pop();

                    return left[i + k] < right[j + k] ? -1 : 1;
                }
            }

            if ((i - left_zeros) != (j - right_zeros)) {
                trace_log_pop();

                return (i - left_zeros) < (j - right_zeros) ? -1 : 1;
            }

            i = left_end;
            j = right_end;

            continue;
        }

        U8 const left_fold  = (lc >= 'A' && lc <= 'Z') ? (U8) (lc + 32) : lc;
        U8 const right_fold = (rc >= 'A' && rc <= 'Z') ? (U8) (rc + 32) : rc;

        if (left_fold != right_fold) {
            trace_log_pop();

            return left_fold < right_fold ? -1 : 1;
        }

        i += 1;
        j += 1;
    }

    if (left[i] != right[j]) {
        trace_log_pop();

        return left[i] == '\0' ? -1 : 1;
    }

    trace_log_pop();

    return 0;
}

static int _arbor_compare(void const *const left, void const *const right) {
    trace_log_push(LOG_METADATA);

    ArborNode const *const left_node   = *(ArborNode const *const *) left;
    ArborNode const *const right_node  = *(ArborNode const *const *) right;
    ArborOptions const *const options  = _arbor_sort_options;
    I32 result                          = 0;

    // Directories lead each listing unless --no-dirs-first asks for one flat ordering, in
    // which case the sort key alone decides and a directory sorts among the files.
    if (!options->no_dirs_first && left_node->is_dir != right_node->is_dir) {
        result = left_node->is_dir ? -1 : 1;
    }
    else {
        switch (options->sort) {
            case ARBOR_SORT_SIZE:
                result = left_node->size < right_node->size ? -1 : (left_node->size > right_node->size ? 1 : 0);
                break;
            case ARBOR_SORT_MTIME:
                result = left_node->mtime < right_node->mtime ? -1 : (left_node->mtime > right_node->mtime ? 1 : 0);
                break;
            case ARBOR_SORT_EXT:
                result = _arbor_natural_compare(file_extension(left_node->name), file_extension(right_node->name));
                break;
            case ARBOR_SORT_NAME:
            default:
                break;
        }

        if (result == 0) {
            result = _arbor_natural_compare(left_node->name, right_node->name);
        }

        if (result == 0) {
            result = _arbor_name_compare(left_node->name, right_node->name);
        }
    }

    trace_log_pop();

    return (int) (options->reverse ? -result : result);
}

static void _arbor_sort_children(ArborNode *const node) {
    trace_log_push(LOG_METADATA);

    if (node->children_size < 2) {
        trace_log_pop();

        return;
    }

    // --sort none keeps the order the source produced (readdir / FindNextFile order on disk,
    // file order under --from-file). No comparator runs at all, so the directories-first
    // grouping is skipped too - "none" means untouched, not "grouped but unsorted". --reverse
    // still applies, reversing that source order in place.
    if (_arbor_sort_options->sort == ARBOR_SORT_NONE) {
        if (_arbor_sort_options->reverse) {
            for (USize i = 0, j = node->children_size - 1; i < j; i += 1, j -= 1) {
                ArborNode *const swap = node->children[i];

                node->children[i] = node->children[j];
                node->children[j] = swap;
            }
        }

        trace_log_pop();

        return;
    }

    qsort(node->children, node->children_size, sizeof(ArborNode*), _arbor_compare);

    trace_log_pop();
}

/*==============================================================================
 * MARK: - Walk
 *============================================================================*/

// One frame of the ancestor chain used to detect symlink cycles when following links.
// Lives on the recursion stack; no heap ownership beyond `canon`, freed by its owner.
typedef struct _ArborAncestor {
    char const                  *canon;
    struct _ArborAncestor const *parent;
} _ArborAncestor;

static bool _arbor_ancestor_seen(_ArborAncestor const *ancestor, char const *const canon) {
    trace_log_push(LOG_METADATA);

    for (; !memory_empty((void*) ancestor); ancestor = ancestor->parent) {
        if (!memory_empty((void*) ancestor->canon) && _arbor_name_compare(ancestor->canon, canon) == 0) {
            trace_log_pop();

            return true;
        }
    }

    trace_log_pop();

    return false;
}

static ArborNode* _arbor_build(
    char const *const path, char const *const rel, char const *const name, USize const name_size, bool const is_dir, bool const is_link, USize const size, I64 const mtime, U32 const depth,
    _ArborAncestor const *const ancestors, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    ArborNode *const node = _arbor_node_new(name, name_size, is_dir);

    node->is_link = is_link;
    node->mtime   = mtime;

    // A directory starts at 0 so --du can accumulate its contents; a file carries the size
    // the parent's single directory scan already gathered.
    node->size = is_dir ? 0 : size;

    if (is_link) {
        node->link_target = _arbor_link_target(path);
    }

    // A link is a leaf unless the caller opted into following it; a plain file is a leaf.
    if (!is_dir || (is_link && !options->follow_symlinks)) {
        trace_log_pop();

        return node;
    }

    // Defense-in-depth: bound recursion regardless of flags so a pathologically deep tree
    // cannot exhaust the stack. Normal trees never reach this (PATH_MAX / line limits stop
    // far sooner), so it truncates nothing reachable.
    if (depth >= _ARBOR_MAX_DEPTH) {
        node->truncated = true;

        trace_log_pop();

        return node;
    }

    // --du on the tree needs the full subtree to total correctly, so the depth cut is a
    // display limit there (applied by the renderer), not a walk limit. Every other case
    // stops the walk at --depth and marks the node so the renderer shows "(...)".
    if (options->depth != 0 && depth >= options->depth && !(options->du && options->format == ARBOR_FORMAT_TREE)) {
        node->truncated = true;

        trace_log_pop();

        return node;
    }

    // Cycle guard for followed links: refuse to descend a directory that resolves to one
    // of its own ancestors — a junction pointing back up would otherwise loop forever.
    _ArborAncestor self = { nullptr, ancestors };

    if (options->follow_symlinks) {
        // Backstop: if resolution ever fails to catch a cycle, this hard cap still halts.
        if (depth > _ARBOR_FOLLOW_MAX_DEPTH) {
            node->cycle = true;

            trace_log_pop();

            return node;
        }

        char *const canon = _arbor_real_path(path);

        if (!memory_empty((void*) canon) && _arbor_ancestor_seen(ancestors, canon)) {
            node->cycle = true;

            char_delete(canon);

            trace_log_pop();

            return node;
        }

        self.canon = canon;
    }

    // One scan yields each child's name, type, link flag, size, and mtime — no per-entry
    // dir_exists / stat calls.
    DirEntry *entries = nullptr;
    USize count       = 0;

    if (!dir_list_entries_1(path, &entries, &count)) {
        node->unreadable = true;

        if (!memory_empty((void*) self.canon)) {
            char_delete((char*) self.canon);
        }

        trace_log_pop();

        return node;
    }

    // --filelimit: a directory holding more entries than the cap is left unwalked entirely,
    // and the subtree is never walked - which is the point of the flag.
    //
    // The count is of entries that would actually be SHOWN (after the dotfile, include /
    // exclude, dirs-only and min-size filters), not the raw directory size. GNU tree counts
    // what the directory contains; counting what the output contains was judged the less
    // surprising rule, because the raw form cuts a directory over hidden entries the reader
    // cannot see - leaving a "(...)" on a directory that visibly holds two files. The
    // pre-pass costs nothing when the flag is off, which is the only reason it can afford to
    // repeat the filter work the loop below does again.
    if (options->filelimit != 0) {
        USize shown = 0;

        for (USize i = 0; i < count; i += 1) {
            DirEntry const entry  = entries[i];
            char *const child_rel = rel[0] == '\0' ? char_new_3(entry.name, char_length(entry.name)) : _arbor_join(rel, entry.name);
            bool const included   = _arbor_included(entry.name, child_rel, entry.is_dir, options);
            bool const dropped    = (options->dirs_only && !entry.is_dir) || (options->min_size != 0 && !entry.is_dir && entry.size < options->min_size);

            if (included && !dropped) {
                shown += 1;
            }

            char_delete(child_rel);
        }

        if (shown > options->filelimit) {
            node->truncated   = true;
            node->filelimited = true;

            dir_list_entries_uninit(entries, count);

            if (!memory_empty((void*) self.canon)) {
                char_delete((char*) self.canon);
            }

            trace_log_pop();

            return node;
        }
    }

    for (USize i = 0; i < count; i += 1) {
        DirEntry const entry   = entries[i];
        char *const child_path = _arbor_join(path, entry.name);
        char *const child_rel  = rel[0] == '\0' ? char_new_3(entry.name, char_length(entry.name)) : _arbor_join(rel, entry.name);

        if (!_arbor_included(entry.name, child_rel, entry.is_dir, options)) {
            char_delete(child_path);
            char_delete(child_rel);

            continue;
        }

        // --min-size drops small FILES only: a directory's size is not known until its
        // contents are walked, and dropping one would hide everything beneath it. Checked
        // before --dirs-only so a below-threshold file is NOT folded into the --du total -
        // it is excluded from the view, exactly like an --exclude match.
        if (options->min_size != 0 && !entry.is_dir && entry.size < options->min_size) {
            char_delete(child_path);
            char_delete(child_rel);

            continue;
        }

        // --dirs-only drops files, but --du still folds their size into the parent total
        // before discarding them (otherwise every directory would report 0 B).
        if (options->dirs_only && !entry.is_dir) {
            if (options->du) {
                node->size += entry.size;
            }

            char_delete(child_path);
            char_delete(child_rel);

            continue;
        }

        ArborNode *const child = _arbor_build(child_path, child_rel, entry.name, char_length(entry.name), entry.is_dir, entry.is_link, entry.size, entry.mtime, depth + 1, &self, options);

        char_delete(child_path);
        char_delete(child_rel);

        // A failed attach means the child was never handed over, so free the subtree here and
        // stop listing: the remaining entries would fail the same way. Marking the node
        // truncated keeps the output honest ("(...)") rather than silently short.
        if (!_arbor_node_add_child(node, child)) {
            _arbor_node_free(child);

            node->truncated = true;

            break;
        }
    }

    dir_list_entries_uninit(entries, count);

    // Directory total (--du): sum the shown children bottom-up — files carry their own
    // size, subdirectories carry their already-computed total. Reflects the displayed
    // tree (respects --depth / --exclude / --include), like `tree --du`.
    if (options->du) {
        for (USize i = 0; i < node->children_size; i += 1) {
            node->size += node->children[i]->size;
        }
    }

    _arbor_sort_children(node);

    if (!memory_empty((void*) self.canon)) {
        char_delete((char*) self.canon);
    }

    trace_log_pop();

    return node;
}

/*==============================================================================
 * MARK: - Path List Input
 *============================================================================*/

static ArborNode* _arbor_child_named(ArborNode *const node, char const *const name) {
    trace_log_push(LOG_METADATA);

    for (USize i = 0; i < node->children_size; i += 1) {
        if (_arbor_name_compare(node->children[i]->name, name) == 0) {
            trace_log_pop();

            return node->children[i];
        }
    }

    trace_log_pop();

    return nullptr;
}

// Insert one '/'-separated path under root, creating intermediate directory nodes. A
// trailing '/' marks the leaf a directory; otherwise it is a file. --depth stops the
// descent (marking the boundary node truncated), mirroring the disk walk. With size/mtime
// requested, the leaf is stat'd best-effort against stat_base+path (or the path as given
// when stat_base is nullptr). `line` is mutated.
static void _arbor_insert_path(ArborNode *const root, char *const line, char const *const stat_base, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    USize length     = char_length(line);
    bool leaf_is_dir = false;

    for (USize i = 0; i < length; i += 1) {
        if (line[i] == '\\') {
            line[i] = '/';
        }
    }

    while (length > 0 && line[length - 1] == '/') {
        leaf_is_dir      = true;
        line[length - 1] = '\0';
        length          -= 1;
    }

    if (length == 0) {
        trace_log_pop();

        return;
    }

    ArborNode *current = root;
    U32 level          = 0;
    USize start        = 0;

    for (USize i = 0; i <= length; i += 1) {
        if (line[i] != '/' && line[i] != '\0') {
            continue;
        }

        if (i == start) {
            start = i + 1;

            continue;
        }

        // Enforce --depth like the disk walk: stop descending past the limit and mark the
        // boundary node truncated — except --du on the tree, which needs the full subtree to
        // total correctly (the renderer applies the display limit), matching the disk walk.
        if (options->depth != 0 && level + 1 > options->depth && !(options->du && options->format == ARBOR_FORMAT_TREE)) {
            current->truncated = true;

            trace_log_pop();

            return;
        }

        bool const is_last = (line[i] == '\0');
        char const saved   = line[i];

        line[i] = '\0';

        char const *const segment = line + start;
        USize const segment_size  = i - start;
        ArborNode *child          = _arbor_child_named(current, segment);

        if (memory_empty((void*) child)) {
            child = _arbor_node_new(segment, segment_size, is_last ? leaf_is_dir : true);

            // The attach is what transfers ownership; without it `current = child` below would
            // hang the rest of this path off a node no one owns and nothing ever frees.
            if (!_arbor_node_add_child(current, child)) {
                _arbor_node_free(child);

                line[i]            = saved;
                current->truncated = true;

                trace_log_pop();

                return;
            }
        }
        else if (!is_last || leaf_is_dir) {
            // A parent segment is always a directory; a later "x/" also upgrades an "x"
            // that was first seen as a file.
            child->is_dir = true;
        }

        line[i] = saved;
        current = child;
        level  += 1;
        start   = i + 1;
    }

    if (current == root || current->is_dir) {
        trace_log_pop();

        return;
    }

    char *const stat_path        = !memory_empty((void*) stat_base) ? _arbor_join(stat_base, line) : nullptr;
    char const *const stat_which = !memory_empty((void*) stat_path) ? stat_path : line;

    if (options->show_size || options->du || options->sort == ARBOR_SORT_SIZE) {
        file_size_1(stat_which, &current->size);
    }

    if (options->show_mtime || options->sort == ARBOR_SORT_MTIME) {
        file_modified_1(stat_which, &current->mtime);
    }

    if (!memory_empty((void*) stat_path)) {
        char_delete(stat_path);
    }

    trace_log_pop();
}

static ArborNode* _arbor_from_paths(FILE *const input, char const *const root_name, char const *const stat_base, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    ArborNode *const root                = _arbor_node_new(root_name, char_length(root_name), true);
    char line[_ARBOR_LINE_BUFFER_SIZE]   = DEFAULT_INITIALIZATION;
    bool first                           = true;

    // fgets' result is named for the same reason as realpath's above: the null check goes
    // through memory_empty without burying a side-effecting call in a cast.
    for (char const *read = fgets(line, sizeof(line), input); !memory_empty((void*) read); read = fgets(line, sizeof(line), input)) {
        char *content = line;
        USize length  = char_length(line);

        // A path longer than the buffer would otherwise be split into bogus fragments;
        // drain the rest of the physical line and skip it rather than corrupt the tree.
        if (length == sizeof(line) - 1 && line[length - 1] != '\n') {
            for (I32 c = (I32) fgetc(input); c != '\n' && c != EOF; c = (I32) fgetc(input)) {
            }

            first = false;

            continue;
        }

        // A UTF-8 BOM on the first line (common from Windows text editors / pipes) would
        // otherwise become part of the first path name.
        if (first && length >= 3 && (U8) line[0] == 0xEF && (U8) line[1] == 0xBB && (U8) line[2] == 0xBF) {
            content += 3;
            length  -= 3;
        }

        first = false;

        while (length > 0 && (content[length - 1] == '\n' || content[length - 1] == '\r')) {
            content[length - 1] = '\0';
            length             -= 1;
        }

        if (length == 0) {
            continue;
        }

        _arbor_insert_path(root, content, stat_base, options);
    }

    trace_log_pop();

    return root;
}

/*==============================================================================
 * MARK: - Tree Post-Processing
 *============================================================================*/

// Apply the include/exclude/dirs-only filters to a path-list tree (the disk walk applies
// them inline). Runs before the --du roll-up: a --dirs-only file's size is folded into its
// parent before the file is dropped, so directory totals stay correct.
static void _arbor_filter_tree(ArborNode *const node, char const *const rel, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

#ifdef MEMORY_NON_DANGLING_POINTER
    USize const original = node->children_size;
#endif // MEMORY_NON_DANGLING_POINTER

    USize kept = 0;

    for (USize i = 0; i < node->children_size; i += 1) {
        ArborNode *const child = node->children[i];
        char *const child_rel  = rel[0] == '\0' ? char_new_3(child->name, char_length(child->name)) : _arbor_join(rel, child->name);
        bool drop              = !_arbor_included(child->name, child_rel, child->is_dir, options);

        // Mirrors the walk: files below --min-size are excluded like an --exclude match, so
        // the check sits ahead of --dirs-only and their size is not folded into the total.
        if (!drop && options->min_size != 0 && !child->is_dir && child->size < options->min_size) {
            drop = true;
        }

        if (!drop && options->dirs_only && !child->is_dir) {
            if (options->du) {
                node->size += child->size;
            }

            drop = true;
        }

        if (drop) {
            char_delete(child_rel);
            _arbor_node_free(child);

            continue;
        }

        _arbor_filter_tree(child, child_rel, options);
        char_delete(child_rel);

        node->children[kept] = child;
        kept                 += 1;
    }

    node->children_size = kept;

    // --filelimit, path-list side. Counted AFTER filtering, exactly like the walk, so both
    // inputs cut on the same rule. There is no descent left to skip here - the tree is
    // already built - so the kept children are released and the node marked instead, which
    // renders identically.
    if (options->filelimit != 0 && kept > options->filelimit) {
        for (USize i = 0; i < kept; i += 1) {
            _arbor_node_free(node->children[i]);
        }

        node->children_size = 0;
        node->truncated     = true;
        node->filelimited   = true;
        kept                = 0;
    }

    // Compaction leaves the tail holding pointers to nodes just freed, or stale duplicates of
    // retained ones. Nothing reads past children_size today, so this clears the tail purely to
    // prevent future accidental use - which is precisely the guard MEMORY_NON_DANGLING_POINTER
    // gates.
#ifdef MEMORY_NON_DANGLING_POINTER
    for (USize i = kept; i < original; i += 1) {
        node->children[i] = nullptr;
    }
#endif // MEMORY_NON_DANGLING_POINTER

    trace_log_pop();
}

// Drop directories with no file descendant (--prune). Returns whether `node` keeps any
// child, so an empty branch collapses all the way up. Files are always kept.
static bool _arbor_prune(ArborNode *const node) {
    trace_log_push(LOG_METADATA);

#ifdef MEMORY_NON_DANGLING_POINTER
    USize const original = node->children_size;
#endif // MEMORY_NON_DANGLING_POINTER

    USize kept = 0;

    for (USize i = 0; i < node->children_size; i += 1) {
        ArborNode *const child = node->children[i];

        if (child->is_dir && !_arbor_prune(child)) {
            _arbor_node_free(child);

            continue;
        }

        node->children[kept] = child;
        kept                 += 1;
    }

    node->children_size = kept;

    // Same reason as _arbor_filter_tree: never leave a freed child pointer in the live tail.
#ifdef MEMORY_NON_DANGLING_POINTER
    for (USize i = kept; i < original; i += 1) {
        node->children[i] = nullptr;
    }
#endif // MEMORY_NON_DANGLING_POINTER

    trace_log_pop();

    return kept > 0;
}

static void _arbor_sort_tree(ArborNode *const node) {
    trace_log_push(LOG_METADATA);

    for (USize i = 0; i < node->children_size; i += 1) {
        _arbor_sort_tree(node->children[i]);
    }

    _arbor_sort_children(node);

    trace_log_pop();
}

// Post-order size roll-up for the path-list tree (the disk walk totals inline instead).
static void _arbor_accumulate_du(ArborNode *const node) {
    trace_log_push(LOG_METADATA);

    for (USize i = 0; i < node->children_size; i += 1) {
        _arbor_accumulate_du(node->children[i]);

        node->size += node->children[i]->size;
    }

    trace_log_pop();
}

// Build one root's finished tree - walked from disk, or assembled from the path list and
// then filtered / sorted / totalled. Returns nullptr when that root could not be read, which
// the caller reports without abandoning the remaining roots. `root` is already trimmed.
static ArborNode* _arbor_tree_build(char const *const root, bool const from_file, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    if (!from_file) {
        if (!dir_exists_1(root)) {
            trace_log_pop();

            return nullptr;
        }

        // The root has no parent listing to source its own metadata; stat its mtime once
        // (size stays 0 — a directory's size is the --du roll-up of its children).
        I64 root_mtime = 0;

        if (options->show_mtime || options->sort == ARBOR_SORT_MTIME) {
            file_modified_1(root, &root_mtime);
        }

        ArborNode *const tree = _arbor_build(root, "", root, char_length(root), true, false, 0, root_mtime, 0, nullptr, options);

        // Root exists but could not be listed: honor the "false on unreadable root" contract.
        if (tree->unreadable) {
            _arbor_node_free(tree);

            trace_log_pop();

            return nullptr;
        }

        trace_log_pop();

        return tree;
    }

    FILE *input      = stdin;
    bool close_input = false;

    // "-" reads stdin; any other value is opened as a path-list file.
    if (!(options->from_file[0] == '-' && options->from_file[1] == '\0')) {
        input = file_open_try_1(options->from_file, "rb");

        if (memory_empty((void*) input)) {
            trace_log_pop();

            return nullptr;
        }

        close_input = true;
    }

    // When the root label names a real directory, stat leaves against it; otherwise the
    // paths are taken as-is (relative to the current directory).
    char const *const stat_base = dir_exists_1(root) ? root : nullptr;
    ArborNode *const tree       = _arbor_from_paths(input, root, stat_base, options);

    if (close_input) {
        file_close(&input);
    }

    // The disk walk filters inline; the path-list tree is filtered here, before the --du
    // roll-up so --dirs-only file sizes still fold into their directory totals.
    _arbor_filter_tree(tree, "", options);
    _arbor_sort_tree(tree);

    if (options->du) {
        _arbor_accumulate_du(tree);
    }

    trace_log_pop();

    return tree;
}

/*==============================================================================
 * MARK: - Detail Columns
 *============================================================================*/

static bool _arbor_is_terminal(FILE *const out) {
#ifdef _WIN32
    return _isatty(_fileno(out)) != 0;
#else
    return isatty(fileno(out)) != 0;
#endif
}

static void _arbor_format_size(char *const buffer, USize const capacity, USize const size, bool const raw) {
    trace_log_push(LOG_METADATA);

    if (raw) {
        char_format(buffer, capacity, "%llu B", (unsigned long long) size);

        trace_log_pop();

        return;
    }

    char_from_bytes_human_1(buffer, capacity, size);

    trace_log_pop();
}

static void _arbor_format_mtime(char *const buffer, USize const capacity, I64 const mtime) {
    trace_log_push(LOG_METADATA);

    // A zero (or negative) epoch means "not collected" — render blank rather than a
    // misleading 1970-01-01 (dir/root nodes under --from-file, or a stat failure).
    if (mtime <= 0) {
        if (capacity > 0) {
            buffer[0] = '\0';
        }

        trace_log_pop();

        return;
    }

    Datetime const datetime = datetime_init_2((USize) mtime);

    datetime_format(&datetime, "%Y-%m-%d", buffer, capacity);

    trace_log_pop();
}

// Whether a node contributes a value to the size column: files when sizes are shown,
// directories only under --du (which also implies file sizes are shown).
static bool _arbor_node_shows_size(ArborNode const *const node, ArborOptions const *const options) {
    return node->is_dir ? options->du : (options->show_size || options->du);
}

// Widest formatted size string across the subtree, for right-aligning the size column.
static USize _arbor_size_column_width(ArborNode const *const node, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    USize width = 0;

    if (_arbor_node_shows_size(node, options)) {
        char buffer[48] = DEFAULT_INITIALIZATION;

        _arbor_format_size(buffer, sizeof(buffer), node->size, options->show_bytes);

        width = char_length(buffer);
    }

    for (USize i = 0; i < node->children_size; i += 1) {
        USize const child_width = _arbor_size_column_width(node->children[i], options);

        if (child_width > width) {
            width = child_width;
        }
    }

    trace_log_pop();

    return width;
}

// Fixed-width detail columns (size, then date) printed before the tree glyphs so every
// row's data aligns regardless of depth. Pure-ASCII columns keep alignment exact.
static void _arbor_render_columns(ArborNode const *const node, USize const size_width, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    if (options->show_size || options->du) {
        char buffer[48] = DEFAULT_INITIALIZATION;

        if (_arbor_node_shows_size(node, options)) {
            _arbor_format_size(buffer, sizeof(buffer), node->size, options->show_bytes);
        }

        for (USize i = char_length(buffer); i < size_width; i += 1) {
            fputc(' ', options->out);
        }

        fputs(buffer, options->out);
        fputs("  ", options->out);
    }

    if (options->show_mtime) {
        char buffer[32] = DEFAULT_INITIALIZATION;

        _arbor_format_mtime(buffer, sizeof(buffer), node->mtime);
        fputs(buffer, options->out);

        // Pad a blank (unknown) date to the fixed YYYY-MM-DD width so the column stays aligned.
        for (USize i = char_length(buffer); i < 10; i += 1) {
            fputc(' ', options->out);
        }

        fputs("  ", options->out);
    }

    trace_log_pop();
}

// Count only the rows the renderer would show: descend no deeper than the display depth
// so the summary agrees with the printed tree (matters when --du walks past the cut).
static void _arbor_count(ArborNode const *const node, USize *const dirs, USize *const files, U32 const depth, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    for (USize i = 0; i < node->children_size; i += 1) {
        ArborNode const *const child = node->children[i];

        if (child->is_dir) {
            *dirs += 1;
        }
        else {
            *files += 1;
        }

        if (options->depth == 0 || depth < options->depth) {
            _arbor_count(child, dirs, files, depth + 1, options);
        }
    }

    trace_log_pop();
}

/*==============================================================================
 * MARK: - Tree Renderer
 *============================================================================*/

// Entry names come from the filesystem, so on POSIX they may legally contain ESC, CR, LF and
// other C0 bytes. Emitted raw into a terminal, an ESC sequence can erase or overwrite rows
// arbor has already printed - letting whoever controls the directory choose what the operator
// believes the tree contains - and a bare LF forges extra rows outright. Substituting a '?'
// for every non-printable matches what `ls` does by default. Declared here because the plain
// text formats below (markdown, paths, mermaid) share it; the structured formats escape via
// their own grammar instead (_arbor_json_escape, _arbor_html_escape, _arbor_yaml_scalar).
static void _arbor_safe_name(FILE *const out, char const *const text) {
    trace_log_push(LOG_METADATA);

    for (USize i = 0; text[i] != '\0'; i += 1) {
        U8 const c = (U8) text[i];

        fputc(c < 0x20 || c == 0x7F ? '?' : (int) c, out);
    }

    trace_log_pop();
}

static char const* _arbor_depth_color(U32 const depth) {
    trace_log_push(LOG_METADATA);

    static char const *const _PALETTE[] = {
        "\x1b[31m", "\x1b[33m", "\x1b[32m", "\x1b[36m", "\x1b[34m", "\x1b[35m"
    }; // red, yellow, green, cyan, blue, magenta — cycles by depth

    USize const count        = sizeof(_PALETTE) / sizeof(_PALETTE[0]);
    char const *const color  = _PALETTE[(depth == 0 ? 0 : depth - 1) % (U32) count];

    trace_log_pop();

    return color;
}

static void _arbor_render_tree(ArborNode const *const node, char const *const prefix, bool const color, USize const size_width, U32 const depth, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    for (USize i = 0; i < node->children_size; i += 1) {
        ArborNode const *const child = node->children[i];
        bool const last               = (i + 1 == node->children_size);
        bool const rainbow            = color && options->rainbow;

        char const *const branch = options->no_lines
            ? ""
            : options->ascii
                ? (last ? "`-- " : "|-- ")
                : (last ? "└── " : "├── ");

        // In rainbow mode the connector shares the depth hue; otherwise it stays neutral
        // and only the name carries the directory/unreadable color.
        char const *const name_color = rainbow                       ? _arbor_depth_color(depth)
            : (color && child->is_dir)                               ? "\x1b[1;34m"
            : (color && child->unreadable)                           ? "\x1b[31m"
            : nullptr;

        _arbor_render_columns(child, size_width, options);

        fputs(prefix, options->out);

        if (rainbow) {
            fputs(name_color, options->out);
        }

        fputs(branch, options->out);

        if (!rainbow && !memory_empty((void*) name_color)) {
            fputs(name_color, options->out);
        }
        else if (rainbow && child->is_dir) {
            fputs("\x1b[1m", options->out); // keep directories bold on top of the depth hue
        }

        _arbor_safe_name(options->out, child->name);

        if (options->classify && child->is_link) {
            fputc('@', options->out);
        }
        else if (options->classify && child->is_dir) {
            fputc('/', options->out);
        }

        if (!memory_empty((void*) name_color)) {
            fputs("\x1b[0m", options->out);
        }

        if (child->is_link && !memory_empty((void*) child->link_target)) {
            fputs(" -> ", options->out);
            _arbor_safe_name(options->out, child->link_target);
        }
        else if (child->is_link) {
            fputs(" [link]", options->out); // target unknown (e.g. Windows) — still flag it
        }

        if (options->show_counts && child->is_dir && !child->is_link) {
            if (child->truncated) {
                fputs(" (...)", options->out);
            }
            else {
                fprintf(options->out, " (%llu)", (unsigned long long) child->children_size);
            }
        }
        else if (child->filelimited) {
            // Marked whether or not --counts is on. A --depth cut is legible from the shape of
            // the whole output, but a --filelimit cut is not: the directory renders as an empty
            // leaf, indistinguishable from one that really is empty.
            fputs(" (...)", options->out);
        }

        if (child->unreadable) {
            fputs(" [unreadable]", options->out);
        }

        if (child->cycle) {
            fputs(" [recursive, not followed]", options->out);
        }

        fputc('\n', options->out);

        if (child->is_dir && child->children_size > 0 && (options->depth == 0 || depth < options->depth)) {
            char const *const extension = options->no_lines
                ? "    "
                : options->ascii
                    ? (last ? "    " : "|   ")
                    : (last ? "    " : "│   ");
            char *const child_prefix = _arbor_concat(prefix, extension);

            _arbor_render_tree(child, child_prefix, color, size_width, depth + 1, options);

            char_delete(child_prefix);
        }
    }

    trace_log_pop();
}

/*==============================================================================
 * MARK: - Format Renderers
 *============================================================================*/

static void _arbor_indent(FILE *const out, U32 const level) {
    trace_log_push(LOG_METADATA);

    for (U32 i = 0; i < level; i += 1) {
        fputs("  ", out);
    }

    trace_log_pop();
}

static void _arbor_render_markdown(ArborNode const *const node, U32 const level, FILE *const out) {
    trace_log_push(LOG_METADATA);

    _arbor_indent(out, level);
    fputs("- ", out);
    _arbor_safe_name(out, node->name);

    if (node->is_dir) {
        fputc('/', out);
    }

    fputc('\n', out);

    for (USize i = 0; i < node->children_size; i += 1) {
        _arbor_render_markdown(node->children[i], level + 1, out);
    }

    trace_log_pop();
}

static void _arbor_json_escape(FILE *const out, char const *const text) {
    trace_log_push(LOG_METADATA);

    for (USize i = 0; text[i] != '\0'; i += 1) {
        U8 const c = (U8) text[i];

        switch (c) {
            case '"':
                fputs("\\\"", out);
                break;
            case '\\':
                fputs("\\\\", out);
                break;
            case '\n':
                fputs("\\n", out);
                break;
            case '\r':
                fputs("\\r", out);
                break;
            case '\t':
                fputs("\\t", out);
                break;
            case '\b':
                fputs("\\b", out);
                break;
            case '\f':
                fputs("\\f", out);
                break;
            default:
                // 0x7F is included alongside the C0 range: it is still valid raw in JSON, but
                // leaving DEL in a document that is routinely read with `cat` makes JSON the
                // one format disagreeing with the other seven.
                if (c < 0x20 || c == 0x7F) {
                    fprintf(out, "\\u%04x", (U32) c);
                }
                else {
                    fputc((int) c, out);
                }

                break;
        }
    }

    trace_log_pop();
}

static void _arbor_render_json(ArborNode const *const node, U32 const level, ArborOptions const *const options, FILE *const out) {
    trace_log_push(LOG_METADATA);

    _arbor_indent(out, level);
    fputs("{ \"name\": \"", out);
    _arbor_json_escape(out, node->name);
    fprintf(out, "\", \"type\": \"%s\"", node->is_dir ? "directory" : "file");

    if (_arbor_node_shows_size(node, options)) {
        fprintf(out, ", \"size\": %llu", (unsigned long long) node->size);
    }

    if (options->show_mtime) {
        fprintf(out, ", \"mtime\": %lld", (long long) node->mtime);
    }

    // State keys are additive — emitted only when true, so a plain entry is unchanged.
    if (node->is_link) {
        fputs(", \"link\": true", out);
    }

    if (node->unreadable) {
        fputs(", \"unreadable\": true", out);
    }

    if (node->cycle) {
        fputs(", \"cycle\": true", out);
    }

    if (node->truncated) {
        fputs(", \"truncated\": true", out);
    }

    if (!node->is_dir) {
        fputs(" }", out);

        trace_log_pop();

        return;
    }

    if (node->children_size == 0) {
        fputs(", \"children\": [] }", out);

        trace_log_pop();

        return;
    }

    fputs(", \"children\": [\n", out);

    for (USize i = 0; i < node->children_size; i += 1) {
        _arbor_render_json(node->children[i], level + 1, options, out);
        fputs(i + 1 == node->children_size ? "\n" : ",\n", out);
    }

    _arbor_indent(out, level);
    fputs("] }", out);

    trace_log_pop();
}

static void _arbor_yaml_scalar(FILE *const out, char const *const text) {
    trace_log_push(LOG_METADATA);

    fputc('"', out);

    for (USize i = 0; text[i] != '\0'; i += 1) {
        char const c = text[i];

        if (c == '"' || c == '\\') {
            fputc('\\', out);
            fputc(c, out);
        }
        else if (c == '\n') {
            fputs("\\n", out);
        }
        else if (c == '\t') {
            fputs("\\t", out);
        }
        else if ((U8) c < 0x20 || c == 0x7F) {
            // YAML 1.2 requires non-printables to be escaped inside a double-quoted scalar. A
            // raw CR is the case that bites: a strict parser rejects the document, and a
            // lenient one line-folds it into a name that is not the one on disk.
            fprintf(out, "\\x%02x", (U32) (U8) c);
        }
        else {
            fputc(c, out);
        }
    }

    fputc('"', out);

    trace_log_pop();
}

static void _arbor_render_yaml(ArborNode const *const node, U32 const level, ArborOptions const *const options, FILE *const out) {
    trace_log_push(LOG_METADATA);

    _arbor_indent(out, level);
    fputs("- name: ", out);
    _arbor_yaml_scalar(out, node->name);
    fputc('\n', out);

    _arbor_indent(out, level);
    fprintf(out, "  type: %s\n", node->is_dir ? "directory" : "file");

    if (_arbor_node_shows_size(node, options)) {
        _arbor_indent(out, level);
        fprintf(out, "  size: %llu\n", (unsigned long long) node->size);
    }

    if (options->show_mtime) {
        _arbor_indent(out, level);
        fprintf(out, "  mtime: %lld\n", (long long) node->mtime);
    }

    // State keys are additive — emitted only when true.
    if (node->is_link) {
        _arbor_indent(out, level);
        fputs("  link: true\n", out);
    }

    if (node->unreadable) {
        _arbor_indent(out, level);
        fputs("  unreadable: true\n", out);
    }

    if (node->cycle) {
        _arbor_indent(out, level);
        fputs("  cycle: true\n", out);
    }

    if (node->truncated) {
        _arbor_indent(out, level);
        fputs("  truncated: true\n", out);
    }

    if (node->is_dir && node->children_size > 0) {
        _arbor_indent(out, level);
        fputs("  children:\n", out);

        for (USize i = 0; i < node->children_size; i += 1) {
            _arbor_render_yaml(node->children[i], level + 2, options, out);
        }
    }

    trace_log_pop();
}

static void _arbor_render_paths(ArborNode const *const node, char const *const path, ArborOptions const *const options, FILE *const out) {
    trace_log_push(LOG_METADATA);

    // --print0 uses NUL separators (safe for paths with spaces/newlines, xargs -0 friendly).
    // That separator already makes the stream machine-parsable whatever the bytes are, and a
    // consumer piping into `xargs -0` needs the real name, so --print0 stays byte-exact; the
    // newline-separated form is read by humans in a terminal and is neutralized.
    if (options->print0) {
        fputs(path, out);
    }
    else {
        _arbor_safe_name(out, path);
    }

    fputc(options->print0 ? '\0' : '\n', out);

    for (USize i = 0; i < node->children_size; i += 1) {
        char *const child_path = _arbor_join(path, node->children[i]->name);

        _arbor_render_paths(node->children[i], child_path, options, out);

        char_delete(child_path);
    }

    trace_log_pop();
}

static void _arbor_csv_field(FILE *const out, char const *const text) {
    trace_log_push(LOG_METADATA);

    // A field opening with one of these is evaluated as a formula by Excel / LibreOffice on
    // open, so a file literally named `=cmd|'/c calc'!A1` would execute in whoever's
    // spreadsheet the export lands in. Prefixing an apostrophe is the standard mitigation: it
    // forces the cell to text and is stripped on display.
    bool const is_formula = text[0] == '=' || text[0] == '+' || text[0] == '-' || text[0] == '@' || text[0] == '\t' || text[0] == '\r';
    bool needs_quote      = is_formula;

    // A control byte is both quoted AND substituted below: quoting alone keeps the CSV
    // grammar intact for a strict reader, but `arbor -f csv` with no -o prints straight to a
    // terminal, where a raw ESC repaints rows exactly as it would in the tree format, and a
    // raw newline still forges a record for a naive line-splitting consumer.
    for (USize i = 0; !needs_quote && text[i] != '\0'; i += 1) {
        U8 const c = (U8) text[i];

        if (c == ',' || c == '"' || c < 0x20 || c == 0x7F) {
            needs_quote = true;
        }
    }

    if (!needs_quote) {
        fputs(text, out);

        trace_log_pop();

        return;
    }

    fputc('"', out);

    if (is_formula) {
        fputc('\'', out);
    }

    for (USize i = 0; text[i] != '\0'; i += 1) {
        U8 const c = (U8) text[i];

        if (c == '"') {
            fputc('"', out);
        }

        fputc(c < 0x20 || c == 0x7F ? '?' : (int) c, out);
    }

    fputc('"', out);

    trace_log_pop();
}

static void _arbor_render_csv(ArborNode const *const node, char const *const path, U32 const depth, ArborOptions const *const options, FILE *const out) {
    trace_log_push(LOG_METADATA);

    _arbor_csv_field(out, path);
    fputc(',', out);
    _arbor_csv_field(out, node->name);
    fprintf(out, ",%s,%u", node->is_link ? "symlink" : node->is_dir ? "directory" : "file", depth);

    if (options->show_size || options->du) {
        if (_arbor_node_shows_size(node, options)) {
            fprintf(out, ",%llu", (unsigned long long) node->size);
        }
        else {
            fputc(',', out);
        }
    }

    if (options->show_mtime) {
        // Spreadsheet-facing: emit an ISO date rather than the raw epoch json/yaml carry.
        char buffer[32] = DEFAULT_INITIALIZATION;

        _arbor_format_mtime(buffer, sizeof(buffer), node->mtime);
        fprintf(out, ",%s", buffer);
    }

    fputc('\n', out);

    for (USize i = 0; i < node->children_size; i += 1) {
        char *const child_path = _arbor_join(path, node->children[i]->name);

        _arbor_render_csv(node->children[i], child_path, depth + 1, options, out);

        char_delete(child_path);
    }

    trace_log_pop();
}

static void _arbor_html_escape(FILE *const out, char const *const text) {
    trace_log_push(LOG_METADATA);

    for (USize i = 0; text[i] != '\0'; i += 1) {
        char const c = text[i];

        switch (c) {
            case '&': fputs("&amp;", out);  break;
            case '<': fputs("&lt;", out);   break;
            case '>': fputs("&gt;", out);   break;
            case '"': fputs("&quot;", out); break;
            default:
                // A C0 byte cannot break out of the element, but it is not valid document
                // text either (HTML5 makes a numeric reference to one a parse error), and
                // the page is often read in the same terminal-adjacent way as the tree.
                // Substitute like _arbor_safe_name so all eight formats agree.
                fputc((U8) c < 0x20 || c == 0x7F ? '?' : c, out);

                break;
        }
    }

    trace_log_pop();
}

static void _arbor_render_html_node(ArborNode const *const node, U32 const level, ArborOptions const *const options, FILE *const out) {
    trace_log_push(LOG_METADATA);

    _arbor_indent(out, level);

    if (!node->is_dir) {
        fputs("<li>", out);
        _arbor_html_escape(out, node->name);
        fputs("</li>\n", out);

        trace_log_pop();

        return;
    }

    // --collapsed drops the `open` attribute, so a large export arrives folded and the
    // reader expands only the branches they care about.
    fputs(options->collapsed ? "<li><details><summary>" : "<li><details open><summary>", out);
    _arbor_html_escape(out, node->name);
    fputs("</summary>\n", out);

    if (node->children_size > 0) {
        _arbor_indent(out, level);
        fputs("<ul>\n", out);

        for (USize i = 0; i < node->children_size; i += 1) {
            _arbor_render_html_node(node->children[i], level + 1, options, out);
        }

        _arbor_indent(out, level);
        fputs("</ul>\n", out);
    }

    _arbor_indent(out, level);
    fputs("</details></li>\n", out);

    trace_log_pop();
}

static void _arbor_mermaid_label(FILE *const out, char const *const text) {
    trace_log_push(LOG_METADATA);

    for (USize i = 0; text[i] != '\0'; i += 1) {
        char const c = text[i];

        if (c == '"') {
            fputc('\'', out);
        }
        else if ((U8) c < 0x20 || c == 0x7F) {
            // '?' rather than a space, matching _arbor_safe_name and _arbor_html_escape: a
            // space is indistinguishable from a filename that really contains one, so the
            // reader cannot tell a character was dropped. This also covers the newline that
            // would otherwise break the node declaration onto its own line.
            fputc('?', out);
        }
        else {
            fputc(c, out);
        }
    }

    trace_log_pop();
}

static void _arbor_render_mermaid_node(ArborNode const *const node, U32 const id, U32 *const next_id, FILE *const out) {
    trace_log_push(LOG_METADATA);

    fprintf(out, "  n%u[\"", id);
    _arbor_mermaid_label(out, node->name);
    fputs("\"]\n", out);

    // Directories carry a class so a renderer can tell them from files - the node shape alone
    // cannot, since a name is the only thing a mermaid node shows. Files stay unclassed so
    // they keep the theme's default styling.
    if (node->is_dir) {
        fprintf(out, "  class n%u %s;\n", id, _ARBOR_MERMAID_DIRECTORY_CLASS);
    }

    for (USize i = 0; i < node->children_size; i += 1) {
        U32 const child_id = *next_id;

        *next_id += 1;

        fprintf(out, "  n%u --> n%u\n", id, child_id);

        _arbor_render_mermaid_node(node->children[i], child_id, next_id, out);
    }

    trace_log_pop();
}

/*==============================================================================
 * MARK: - Document
 *============================================================================*/

// State that spans a whole output document rather than one root: the trimmed root labels,
// mermaid's node-id counter (per-root counters would collide into one graph), the combined
// summary tallies, and how many roots have actually rendered - which is what decides the
// json separators, since an unreadable root contributes nothing but is still iterated.
typedef struct _ArborDocument {
    char const *const *roots;      /**< Trimmed root labels; roots_size entries, NOT nullptr-terminated. */
    USize              roots_size; /**< Number of roots this document renders. */
    U32                next_id;    /**< Next free mermaid node id. */
    USize              dirs;       /**< Directories counted so far (summary). */
    USize              files;      /**< Files counted so far (summary). */
    USize              rendered;   /**< Roots rendered so far (0 while nothing has been written). */
} _ArborDocument;

// Number of roots the run covers. An absent or empty roots array falls back to the single
// `root` field, so a caller that zero-initializes ArborOptions and sets only `root` behaves
// exactly as it did before roots existed.
static USize _arbor_root_count(ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    USize count = 0;

    if (!memory_empty((void*) options->roots)) {
        while (!memory_empty((void*) options->roots[count])) {
            count += 1;
        }
    }

    if (count == 0) {
        count = 1;
    }

    trace_log_pop();

    return count;
}

// The caller's raw text for root `index`, before normalization. May be nullptr / empty; the
// "." default and the trailing-separator trim are applied by the caller.
static char const* _arbor_root_at(ArborOptions const *const options, USize const index) {
    trace_log_push(LOG_METADATA);

    bool const listed       = !memory_empty((void*) options->roots) && !memory_empty((void*) options->roots[0]);
    char const *const value = listed ? options->roots[index] : options->root;

    trace_log_pop();

    return value;
}

// UTC timestamp for the envelope. datetime decomposes an epoch without applying any zone
// offset, so the value genuinely is UTC and the literal 'Z' is accurate rather than assumed.
static void _arbor_meta_timestamp(char *const buffer, USize const capacity) {
    trace_log_push(LOG_METADATA);

    Datetime const now = datetime_init_1();

    datetime_format(&now, "%Y-%m-%dT%H:%M:%SZ", buffer, capacity);

    trace_log_pop();
}

// Opening half of the --meta json envelope, through the "tree" key but NOT its value: the
// caller supplies that, since its shape depends on the root count.
static void _arbor_meta_json(_ArborDocument const *const document, FILE *const out) {
    trace_log_push(LOG_METADATA);

    char timestamp[32] = DEFAULT_INITIALIZATION;

    _arbor_meta_timestamp(timestamp, sizeof(timestamp));

    fprintf(out, "{\n  \"arbor\": { \"version\": \"%s\", \"generated_at\": \"%s\", \"roots\": [", ARBOR_VERSION, timestamp);

    // "roots" is an array whatever the count: unlike the tree itself there is no existing
    // consumer of this key to keep compatible, so the honest shape wins over the terse one.
    for (USize i = 0; i < document->roots_size; i += 1) {
        fputs(i == 0 ? " \"" : ", \"", out);
        _arbor_json_escape(out, document->roots[i]);
        fputc('"', out);
    }

    fputs(" ] },\n  \"tree\":", out);

    trace_log_pop();
}

// csv has no comment syntax, so the envelope rides in '#'-prefixed preamble lines ahead of
// the header row - the widespread convention, and the reason --meta is opt-in: a strict
// reader would choke on them.
static void _arbor_meta_csv(_ArborDocument const *const document, FILE *const out) {
    trace_log_push(LOG_METADATA);

    char timestamp[32] = DEFAULT_INITIALIZATION;

    _arbor_meta_timestamp(timestamp, sizeof(timestamp));

    fprintf(out, "#arbor version=%s\n#arbor generated_at=%s\n", ARBOR_VERSION, timestamp);

    for (USize i = 0; i < document->roots_size; i += 1) {
        fputs("#arbor root=", out);

        // A directory name may legally contain a newline on POSIX; emitted raw it would forge
        // an extra preamble line. A double quote cannot forge anything here (the line is a
        // comment, and its newline is already substituted), but a reader that tracks quotes
        // across the whole file before discarding '#' lines would enter a quoted state on the
        // preamble and swallow the header row - so both are neutralized. Written out rather
        // than routed through _arbor_csv_field because this is a comment line, not a field:
        // the field writer would wrap it in quotes and prepend the formula guard.
        for (USize j = 0; document->roots[i][j] != '\0'; j += 1) {
            U8 const c = (U8) document->roots[i][j];

            fputc(c < 0x20 || c == 0x7F ? '?' : c == '"' ? '\'' : (int) c, out);
        }

        fputc('\n', out);
    }

    trace_log_pop();
}

static void _arbor_document_open(_ArborDocument const *const document, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    FILE *const out = options->out;

    switch (options->format) {
        case ARBOR_FORMAT_JSON:
            if (options->meta) {
                _arbor_meta_json(document, out);
            }

            if (document->roots_size > 1) {
                fputs(options->meta ? " [" : "[", out);
            }

            break;
        case ARBOR_FORMAT_CSV:
            if (options->meta) {
                _arbor_meta_csv(document, out);
            }

            fputs("path,name,type,depth", out);

            if (options->show_size || options->du) {
                fputs(",size", out);
            }

            if (options->show_mtime) {
                fputs(",mtime", out);
            }

            fputc('\n', out);

            break;
        case ARBOR_FORMAT_MERMAID:
            // --no-fence emits the bare graph, for embedding straight into a .mmd file or a
            // host that supplies its own fence.
            if (!options->no_fence) {
                fputs("```mermaid\n", out);
            }

            fputs("graph TD\n  " _ARBOR_MERMAID_DIRECTORY_STYLE, out);

            break;
        case ARBOR_FORMAT_HTML:
            // The document is named after the FIRST root; with several, the per-root <h1>
            // headings below are what identify each tree.
            fputs("<!DOCTYPE html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n<title>", out);
            _arbor_html_escape(out, document->roots[0]);
            fputs("</title>\n<style>body{font-family:monospace;} ul{list-style:none;}</style>\n</head>\n<body>\n", out);

            break;
        case ARBOR_FORMAT_TREE:
        case ARBOR_FORMAT_MARKDOWN:
        case ARBOR_FORMAT_YAML:
        case ARBOR_FORMAT_PATHS:
            break;
    }

    trace_log_pop();
}

// Render one root's tree into the already-open document. `color` is resolved once per run so
// every root agrees, and the summary tallies accumulate across roots into `document`.
static void _arbor_document_root(_ArborDocument *const document, ArborNode const *const tree, char const *const root, bool const color, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    FILE *const out = options->out;

    switch (options->format) {
        case ARBOR_FORMAT_TREE: {
            USize const size_width = (options->show_size || options->du) ? _arbor_size_column_width(tree, options) : 0;

            // Blank line between trees; nothing at all for a single root, so the one-root
            // output stays byte-identical.
            if (document->rendered > 0) {
                fputc('\n', out);
            }

            _arbor_render_columns(tree, size_width, options);
            _arbor_safe_name(out, root);

            // The root never passes through the child loop, so its own --filelimit cut would
            // otherwise be invisible: a bare root name and an empty tree, with nothing saying
            // a limit removed everything. --filelimit is the only thing that can truncate a
            // root, so this line adds output in a case that could not previously occur.
            if (tree->filelimited) {
                fputs(" (...)", out);
            }

            fputc('\n', out);
            _arbor_render_tree(tree, "", color, size_width, 1, options);

            if (options->summary) {
                _arbor_count(tree, &document->dirs, &document->files, 1, options);
            }

            break;
        }
        case ARBOR_FORMAT_MARKDOWN:
            // Separated so two roots are two lists rather than one malformed one.
            if (document->rendered > 0) {
                fputc('\n', out);
            }

            _arbor_render_markdown(tree, 0, out);

            break;
        case ARBOR_FORMAT_JSON: {
            U32 const base = (U32) ((options->meta ? 1 : 0) + (document->roots_size > 1 ? 1 : 0));

            if (document->rendered > 0) {
                fputs(",\n", out);
            }
            else if (base > 0) {
                fputc('\n', out);
            }

            _arbor_render_json(tree, base, options, out);

            break;
        }
        case ARBOR_FORMAT_YAML:
            // Already a top-level sequence, so consecutive roots simply extend it.
            _arbor_render_yaml(tree, 0, options, out);

            break;
        case ARBOR_FORMAT_MERMAID: {
            U32 const id = document->next_id;

            document->next_id += 1;

            _arbor_render_mermaid_node(tree, id, &document->next_id, out);

            break;
        }
        case ARBOR_FORMAT_HTML:
            fputs("<h1>", out);
            _arbor_html_escape(out, root);
            fputs("</h1>\n<ul class=\"arbor\">\n", out);
            _arbor_render_html_node(tree, 0, options, out);
            fputs("</ul>\n", out);

            break;
        case ARBOR_FORMAT_CSV:
            _arbor_render_csv(tree, root, 0, options, out);

            break;
        case ARBOR_FORMAT_PATHS:
            _arbor_render_paths(tree, root, options, out);

            break;
    }

    document->rendered += 1;

    trace_log_pop();
}

static void _arbor_document_close(_ArborDocument const *const document, ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    FILE *const out = options->out;

    switch (options->format) {
        case ARBOR_FORMAT_TREE:
            if (options->summary) {
                fprintf(out, "\n%llu %s, %llu %s\n",
                    (unsigned long long) document->dirs, document->dirs == 1 ? "directory" : "directories",
                    (unsigned long long) document->files, document->files == 1 ? "file" : "files");
            }

            break;
        case ARBOR_FORMAT_JSON:
            // Nothing rendered and no wrapper to close: write nothing, so a run whose only
            // root was unreadable leaves an empty file rather than a stray newline.
            if (document->rendered == 0 && document->roots_size == 1 && !options->meta) {
                break;
            }

            if (document->roots_size > 1) {
                fputc('\n', out);
                _arbor_indent(out, options->meta ? 1 : 0);
                fputc(']', out);
            }
            else if (document->rendered == 0) {
                // --meta is on and the single root failed: "tree" still needs a value.
                fputs(" null", out);
            }

            if (options->meta) {
                fputs("\n}", out);
            }

            fputc('\n', out);

            break;
        case ARBOR_FORMAT_MERMAID:
            if (!options->no_fence) {
                fputs("```\n", out);
            }

            break;
        case ARBOR_FORMAT_HTML:
            fputs("</body>\n</html>\n", out);

            break;
        case ARBOR_FORMAT_MARKDOWN:
        case ARBOR_FORMAT_YAML:
        case ARBOR_FORMAT_CSV:
        case ARBOR_FORMAT_PATHS:
            break;
    }

    trace_log_pop();
}

/*==============================================================================
 * MARK: - API
 *============================================================================*/

bool arbor_run(ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "options", (void*) options);
    error_check_null(LOG_METADATA, "options->out", (void*) options->out);

    _arbor_sort_options = options;

    bool const from_file = !memory_empty((void*) options->from_file);

    // --from-file reads ONE stream, so it produces exactly one tree however many roots were
    // named, and the first root is its label. main_arbor.c rejects the combination with a
    // message; this is the library-level backstop behind it.
    USize const roots_size = from_file ? 1 : _arbor_root_count(options);
    char **const roots     = (char**) memory_alloc(roots_size * sizeof(char*));

    error_check_null(LOG_METADATA, "roots", (void*) roots);

    // Same reason as _arbor_node_new: error_check_null is a no-op in the shipped build and the
    // loop below writes straight into this array.
    if (memory_empty((void*) roots)) {
        _arbor_out_of_memory("the root list");
    }

    for (USize i = 0; i < roots_size; i += 1) {
        char const *const raw = _arbor_root_at(options, i);

        // memory_empty only catches nullptr, and an empty root should mean the current
        // directory rather than an unnamed tree, so a zero-length root takes "." as well.
        roots[i] = _arbor_trim_root((memory_empty((void*) raw) || raw[0] == '\0') ? "." : raw);
    }

    _ArborDocument document = DEFAULT_INITIALIZATION;

    document.roots      = (char const *const *) roots;
    document.roots_size = roots_size;

    bool const color = (options->color == ARBOR_COLOR_ALWAYS) || (options->color == ARBOR_COLOR_AUTO && _arbor_is_terminal(options->out));
    bool ok          = true;

    _arbor_document_open(&document, options);

    // An unreadable root costs that root, not the run: the others still render and the
    // document still closes well-formed. The return value reports that something failed.
    for (USize i = 0; i < roots_size; i += 1) {
        ArborNode *const tree = _arbor_tree_build(roots[i], from_file, options);

        if (memory_empty((void*) tree)) {
            ok = false;

            continue;
        }

        if (options->prune) {
            _arbor_prune(tree);
        }

        _arbor_document_root(&document, tree, roots[i], color, options);
        _arbor_node_free(tree);
    }

    _arbor_document_close(&document, options);

    for (USize i = 0; i < roots_size; i += 1) {
        char_delete(roots[i]);
    }

    memory_free(roots);

    // The comparators read the run's options through this static because qsort has no context
    // parameter, so it borrows a pointer that is usually the CALLER's stack. Nothing reads it
    // outside a run today, but leaving it set means the one borrowed pointer in the file
    // outlives its owner - cleared here so a future static that sorts outside a run faults
    // immediately instead of reading a dead frame.
    _arbor_sort_options = nullptr;

    trace_log_pop();

    return ok;
}