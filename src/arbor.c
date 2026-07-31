#include "arbor.h"

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

/*==============================================================================
 * MARK: - Macros and Constants
 *============================================================================*/

// Hard recursion backstop when following links, in case link resolution fails to catch a
// cycle (e.g. an unreadable target whose canonical path can't be computed).
#define _ARBOR_FOLLOW_MAX_DEPTH 512

// Always-on recursion ceiling (defense-in-depth). Real trees are bounded far below this by
// PATH_MAX (disk walk) and the 4096-char line limit (--from-file), so it never truncates a
// reachable tree; it just guarantees the walk/render recursion is provably bounded on any
// platform. arbor assumes a conventional (>= ~1 MB) stack — see the header note.
#define _ARBOR_MAX_DEPTH 4096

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
    bool               cycle;             /**< A followed link that would re-enter an ancestor. */
    USize              size;              /**< File size in bytes (when collected). */
    I64                mtime;             /**< Last-modified epoch seconds (when collected). */
    struct ArborNode **children;          /**< Child nodes (directories only). */
    USize              children_size;     /**< Number of children. */
    USize              children_capacity; /**< Capacity of the children array. */
} ArborNode;

/*==============================================================================
 * MARK: - Path Helpers
 *============================================================================*/

static char* _arbor_concat(char const *const left, char const *const right) {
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

    return joined;
}

static char* _arbor_join(char const *const parent, char const *const name) {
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

    return joined;
}

// Owned copy of root with trailing '/'/'\' stripped, so a completed path never gains a
// double separator (e.g. `src/` -> `src`). A lone "/" or a drive root ("C:\") is kept.
static char* _arbor_trim_root(char const *const root) {
    USize length = char_length(root);

    while (length > 1 && (root[length - 1] == '/' || root[length - 1] == '\\') && root[length - 2] != ':') {
        length -= 1;
    }

    return char_new_3(root, length);
}

// Canonical absolute path (owned), or nullptr if it cannot be resolved. Resolves reparse
// points / symlinks (not just lexically), so the ancestor cycle-guard actually fires on a
// junction that points back up the tree.
static char* _arbor_real_path(char const *const path) {
    char buffer[4096] = DEFAULT_INITIALIZATION;

#ifdef _WIN32
    // FILE_FLAG_BACKUP_SEMANTICS is required to open a directory handle; the final path
    // name follows reparse points, unlike _fullpath (which is purely lexical).
    HANDLE const handle = CreateFileA(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);

    if (handle == INVALID_HANDLE_VALUE) {
        return nullptr;
    }

    DWORD const written = GetFinalPathNameByHandleA(handle, buffer, sizeof(buffer), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);

    CloseHandle(handle);

    if (written == 0 || written >= sizeof(buffer)) {
        return nullptr;
    }

    // Drop the "\\?\" long-path prefix GetFinalPathNameByHandle prepends.
    char const *resolved = buffer;

    if (buffer[0] == '\\' && buffer[1] == '\\' && buffer[2] == '?' && buffer[3] == '\\') {
        resolved += 4;
    }
#else
    if (realpath(path, buffer) == nullptr) {
        return nullptr;
    }

    char const *const resolved = buffer;
#endif

    USize const length = char_length(resolved);

    return length == 0 ? nullptr : char_new_3(resolved, length);
}

// Symlink target text (owned) for `name -> target` rendering, or nullptr when unknown.
// POSIX yields the raw target via readlink; Windows resolves the reparse point's final
// path (the same call the cycle-guard uses), so junction targets render there too.
static char* _arbor_link_target(char const *const path) {
#ifdef _WIN32
    return _arbor_real_path(path);
#else
    char buffer[4096] = DEFAULT_INITIALIZATION;
    I64 const length  = (I64) readlink(path, buffer, sizeof(buffer) - 1);

    if (length > 0) {
        buffer[length] = '\0';

        return char_new_3(buffer, (USize) length);
    }

    return nullptr;
#endif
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
    if (!options->all && name[0] == '.') {
        return false;
    }

    if (options->exclude != nullptr) {
        for (USize i = 0; options->exclude[i] != nullptr; i += 1) {
            if (_arbor_glob_hit(options->exclude[i], name, rel)) {
                return false;
            }
        }
    }

    // Include patterns filter files by name; directories are always kept so that a
    // matching entry is never hidden inside a pruned parent (mirrors `tree -P`).
    if (!is_dir && options->include != nullptr) {
        bool matched = false;

        for (USize i = 0; options->include[i] != nullptr; i += 1) {
            if (_arbor_glob_hit(options->include[i], name, rel)) {
                matched = true;

                break;
            }
        }

        if (!matched) {
            return false;
        }
    }

    return true;
}

/*==============================================================================
 * MARK: - Tree Model
 *============================================================================*/

static ArborNode* _arbor_node_new(char const *const name, USize const name_size, bool const is_dir) {
    ArborNode *const node = (ArborNode*) memory_alloc(sizeof(ArborNode));

    error_check_null(LOG_METADATA, "node", (void*) node);

    // memory_alloc zero-initializes under MEMORY_NON_GARBAGE_DATA, so children /
    // sizes / flags start cleared; only the set fields need writing.
    node->name   = char_new_3(name, name_size);
    node->is_dir = is_dir;

    return node;
}

static void _arbor_node_add_child(ArborNode *const parent, ArborNode *const child) {
    if (parent->children_size == parent->children_capacity) {
        USize const next = parent->children_capacity == 0 ? 8 : parent->children_capacity * 2;

        parent->children = parent->children_capacity == 0
            ? (ArborNode**) memory_alloc(next * sizeof(ArborNode*))
            : (ArborNode**) memory_realloc(parent->children, next * sizeof(ArborNode*));

        error_check_null(LOG_METADATA, "parent->children", (void*) parent->children);

        parent->children_capacity = next;
    }

    parent->children[parent->children_size] = child;
    parent->children_size += 1;
}

static void _arbor_node_free(ArborNode *const node) {
    if (node == nullptr) {
        return;
    }

    for (USize i = 0; i < node->children_size; i += 1) {
        _arbor_node_free(node->children[i]);
    }

    if (node->children != nullptr) {
        memory_free(node->children);
    }

    if (node->link_target != nullptr) {
        char_delete((char*) node->link_target);
    }

    char_delete((char*) node->name);
    memory_free(node);
}

/*==============================================================================
 * MARK: - Sorting
 *============================================================================*/

// qsort has no context parameter; the active run's options are read here. Safe because
// a run is single-threaded and the pointer is set once before any sort.
static ArborOptions const *_arbor_sort_options = nullptr;

static I32 _arbor_name_compare(char const *const left, char const *const right) {
    USize i = 0;

    while (left[i] != '\0' && left[i] == right[i]) {
        i += 1;
    }

    return (I32) (U8) left[i] - (I32) (U8) right[i];
}

// Human-friendly order: case-insensitive, with runs of digits compared by numeric value
// (so `file2` precedes `file10`). Returns 0 when the two names are equal under those
// rules; callers apply a byte tiebreak so the total order stays deterministic.
static I32 _arbor_natural_compare(char const *const left, char const *const right) {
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
                return left_digits < right_digits ? -1 : 1;
            }

            for (USize k = 0; k < left_digits; k += 1) {
                if (left[i + k] != right[j + k]) {
                    return left[i + k] < right[j + k] ? -1 : 1;
                }
            }

            if ((i - left_zeros) != (j - right_zeros)) {
                return (i - left_zeros) < (j - right_zeros) ? -1 : 1;
            }

            i = left_end;
            j = right_end;

            continue;
        }

        U8 const left_fold  = (lc >= 'A' && lc <= 'Z') ? (U8) (lc + 32) : lc;
        U8 const right_fold = (rc >= 'A' && rc <= 'Z') ? (U8) (rc + 32) : rc;

        if (left_fold != right_fold) {
            return left_fold < right_fold ? -1 : 1;
        }

        i += 1;
        j += 1;
    }

    if (left[i] != right[j]) {
        return left[i] == '\0' ? -1 : 1;
    }

    return 0;
}

static int _arbor_compare(void const *const left, void const *const right) {
    ArborNode const *const left_node   = *(ArborNode const *const *) left;
    ArborNode const *const right_node  = *(ArborNode const *const *) right;
    ArborOptions const *const options  = _arbor_sort_options;
    I32 result                          = 0;

    if (left_node->is_dir != right_node->is_dir) {
        result = left_node->is_dir ? -1 : 1;
    } else {
        switch (options->sort) {
            case ARBOR_SORT_SIZE:
                result = left_node->size < right_node->size ? -1 : (left_node->size > right_node->size ? 1 : 0);
                break;
            case ARBOR_SORT_MTIME:
                result = left_node->mtime < right_node->mtime ? -1 : (left_node->mtime > right_node->mtime ? 1 : 0);
                break;
            case ARBOR_SORT_EXT:
                result = _arbor_natural_compare(file_extension_1(left_node->name), file_extension_1(right_node->name));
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

    return (int) (options->reverse ? -result : result);
}

static void _arbor_sort_children(ArborNode *const node) {
    if (node->children_size < 2) {
        return;
    }

    qsort(node->children, node->children_size, sizeof(ArborNode*), _arbor_compare);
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
    for (; ancestor != nullptr; ancestor = ancestor->parent) {
        if (ancestor->canon != nullptr && _arbor_name_compare(ancestor->canon, canon) == 0) {
            return true;
        }
    }

    return false;
}

static ArborNode* _arbor_build(
    char const *const path, char const *const rel, char const *const name, USize const name_size, bool const is_dir, bool const is_link, USize const size, I64 const mtime, U32 const depth,
    _ArborAncestor const *const ancestors, ArborOptions const *const options) {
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
        return node;
    }

    // Defense-in-depth: bound recursion regardless of flags so a pathologically deep tree
    // cannot exhaust the stack. Normal trees never reach this (PATH_MAX / line limits stop
    // far sooner), so it truncates nothing reachable.
    if (depth >= _ARBOR_MAX_DEPTH) {
        node->truncated = true;

        return node;
    }

    // --du on the tree needs the full subtree to total correctly, so the depth cut is a
    // display limit there (applied by the renderer), not a walk limit. Every other case
    // stops the walk at --depth and marks the node so the renderer shows "(...)".
    if (options->depth != 0 && depth >= options->depth && !(options->du && options->format == ARBOR_FORMAT_TREE)) {
        node->truncated = true;

        return node;
    }

    // Cycle guard for followed links: refuse to descend a directory that resolves to one
    // of its own ancestors — a junction pointing back up would otherwise loop forever.
    _ArborAncestor self = { nullptr, ancestors };

    if (options->follow_symlinks) {
        // Backstop: if resolution ever fails to catch a cycle, this hard cap still halts.
        if (depth > _ARBOR_FOLLOW_MAX_DEPTH) {
            node->cycle = true;

            return node;
        }

        char *const canon = _arbor_real_path(path);

        if (canon != nullptr && _arbor_ancestor_seen(ancestors, canon)) {
            node->cycle = true;

            char_delete(canon);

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

        if (self.canon != nullptr) {
            char_delete((char*) self.canon);
        }

        return node;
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

        _arbor_node_add_child(node, child);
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

    if (self.canon != nullptr) {
        char_delete((char*) self.canon);
    }

    return node;
}

/*==============================================================================
 * MARK: - Path List Input
 *============================================================================*/

static ArborNode* _arbor_child_named(ArborNode *const node, char const *const name) {
    for (USize i = 0; i < node->children_size; i += 1) {
        if (_arbor_name_compare(node->children[i]->name, name) == 0) {
            return node->children[i];
        }
    }

    return nullptr;
}

// Insert one '/'-separated path under root, creating intermediate directory nodes. A
// trailing '/' marks the leaf a directory; otherwise it is a file. --depth stops the
// descent (marking the boundary node truncated), mirroring the disk walk. With size/mtime
// requested, the leaf is stat'd best-effort against stat_base+path (or the path as given
// when stat_base is nullptr). `line` is mutated.
static void _arbor_insert_path(ArborNode *const root, char *const line, char const *const stat_base, ArborOptions const *const options) {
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

            return;
        }

        bool const is_last = (line[i] == '\0');
        char const saved   = line[i];

        line[i] = '\0';

        char const *const segment = line + start;
        USize const segment_size  = i - start;
        ArborNode *child          = _arbor_child_named(current, segment);

        if (child == nullptr) {
            child = _arbor_node_new(segment, segment_size, is_last ? leaf_is_dir : true);

            _arbor_node_add_child(current, child);
        } else if (!is_last || leaf_is_dir) {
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
        return;
    }

    char *const stat_path        = stat_base != nullptr ? _arbor_join(stat_base, line) : nullptr;
    char const *const stat_which = stat_path != nullptr ? stat_path : line;

    if (options->show_size || options->du || options->sort == ARBOR_SORT_SIZE) {
        file_size_1(stat_which, &current->size);
    }

    if (options->show_mtime || options->sort == ARBOR_SORT_MTIME) {
        file_modified_1(stat_which, &current->mtime);
    }

    if (stat_path != nullptr) {
        char_delete(stat_path);
    }
}

static ArborNode* _arbor_from_paths(FILE *const input, char const *const root_name, char const *const stat_base, ArborOptions const *const options) {
    ArborNode *const root = _arbor_node_new(root_name, char_length(root_name), true);
    char line[4096]       = DEFAULT_INITIALIZATION;
    bool first            = true;

    while (fgets(line, sizeof(line), input) != nullptr) {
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

    return root;
}

/*==============================================================================
 * MARK: - Tree Post-Processing
 *============================================================================*/

// Apply the include/exclude/dirs-only filters to a path-list tree (the disk walk applies
// them inline). Runs before the --du roll-up: a --dirs-only file's size is folded into its
// parent before the file is dropped, so directory totals stay correct.
static void _arbor_filter_tree(ArborNode *const node, char const *const rel, ArborOptions const *const options) {
    USize kept = 0;

    for (USize i = 0; i < node->children_size; i += 1) {
        ArborNode *const child = node->children[i];
        char *const child_rel  = rel[0] == '\0' ? char_new_3(child->name, char_length(child->name)) : _arbor_join(rel, child->name);
        bool drop              = !_arbor_included(child->name, child_rel, child->is_dir, options);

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
}

// Drop directories with no file descendant (--prune). Returns whether `node` keeps any
// child, so an empty branch collapses all the way up. Files are always kept.
static bool _arbor_prune(ArborNode *const node) {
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

    return kept > 0;
}

static void _arbor_sort_tree(ArborNode *const node) {
    for (USize i = 0; i < node->children_size; i += 1) {
        _arbor_sort_tree(node->children[i]);
    }

    _arbor_sort_children(node);
}

// Post-order size roll-up for the path-list tree (the disk walk totals inline instead).
static void _arbor_accumulate_du(ArborNode *const node) {
    for (USize i = 0; i < node->children_size; i += 1) {
        _arbor_accumulate_du(node->children[i]);

        node->size += node->children[i]->size;
    }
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
    if (raw) {
        char_format(buffer, capacity, "%llu B", (unsigned long long) size);

        return;
    }

    char_from_bytes_human_1(buffer, capacity, size);
}

static void _arbor_format_mtime(char *const buffer, USize const capacity, I64 const mtime) {
    // A zero (or negative) epoch means "not collected" — render blank rather than a
    // misleading 1970-01-01 (dir/root nodes under --from-file, or a stat failure).
    if (mtime <= 0) {
        if (capacity > 0) {
            buffer[0] = '\0';
        }

        return;
    }

    Datetime const datetime = datetime_init_2((USize) mtime);

    datetime_format(&datetime, "%Y-%m-%d", buffer, capacity);
}

// Whether a node contributes a value to the size column: files when sizes are shown,
// directories only under --du (which also implies file sizes are shown).
static bool _arbor_node_shows_size(ArborNode const *const node, ArborOptions const *const options) {
    return node->is_dir ? options->du : (options->show_size || options->du);
}

// Widest formatted size string across the subtree, for right-aligning the size column.
static USize _arbor_size_column_width(ArborNode const *const node, ArborOptions const *const options) {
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

    return width;
}

// Fixed-width detail columns (size, then date) printed before the tree glyphs so every
// row's data aligns regardless of depth. Pure-ASCII columns keep alignment exact.
static void _arbor_render_columns(ArborNode const *const node, USize const size_width, ArborOptions const *const options) {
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
}

// Count only the rows the renderer would show: descend no deeper than the display depth
// so the summary agrees with the printed tree (matters when --du walks past the cut).
static void _arbor_count(ArborNode const *const node, USize *const dirs, USize *const files, U32 const depth, ArborOptions const *const options) {
    for (USize i = 0; i < node->children_size; i += 1) {
        ArborNode const *const child = node->children[i];

        if (child->is_dir) {
            *dirs += 1;
        } else {
            *files += 1;
        }

        if (options->depth == 0 || depth < options->depth) {
            _arbor_count(child, dirs, files, depth + 1, options);
        }
    }
}

/*==============================================================================
 * MARK: - Tree Renderer
 *============================================================================*/

static char const* _arbor_depth_color(U32 const depth) {
    static char const *const _PALETTE[] = {
        "\x1b[31m", "\x1b[33m", "\x1b[32m", "\x1b[36m", "\x1b[34m", "\x1b[35m"
    }; // red, yellow, green, cyan, blue, magenta — cycles by depth

    USize const count = sizeof(_PALETTE) / sizeof(_PALETTE[0]);

    return _PALETTE[(depth == 0 ? 0 : depth - 1) % (U32) count];
}

static void _arbor_render_tree(ArborNode const *const node, char const *const prefix, bool const color, USize const size_width, U32 const depth, ArborOptions const *const options) {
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

        if (!rainbow && name_color != nullptr) {
            fputs(name_color, options->out);
        } else if (rainbow && child->is_dir) {
            fputs("\x1b[1m", options->out); // keep directories bold on top of the depth hue
        }

        fputs(child->name, options->out);

        if (options->classify && child->is_link) {
            fputc('@', options->out);
        } else if (options->classify && child->is_dir) {
            fputc('/', options->out);
        }

        if (name_color != nullptr) {
            fputs("\x1b[0m", options->out);
        }

        if (child->is_link && child->link_target != nullptr) {
            fprintf(options->out, " -> %s", child->link_target);
        } else if (child->is_link) {
            fputs(" [link]", options->out); // target unknown (e.g. Windows) — still flag it
        }

        if (options->show_counts && child->is_dir && !child->is_link) {
            if (child->truncated) {
                fputs(" (...)", options->out);
            } else {
                fprintf(options->out, " (%llu)", (unsigned long long) child->children_size);
            }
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
}

/*==============================================================================
 * MARK: - Format Renderers
 *============================================================================*/

static void _arbor_indent(FILE *const out, U32 const level) {
    for (U32 i = 0; i < level; i += 1) {
        fputs("  ", out);
    }
}

static void _arbor_render_markdown(ArborNode const *const node, U32 const level, FILE *const out) {
    _arbor_indent(out, level);
    fputs("- ", out);
    fputs(node->name, out);

    if (node->is_dir) {
        fputc('/', out);
    }

    fputc('\n', out);

    for (USize i = 0; i < node->children_size; i += 1) {
        _arbor_render_markdown(node->children[i], level + 1, out);
    }
}

static void _arbor_json_escape(FILE *const out, char const *const text) {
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
                if (c < 0x20) {
                    fprintf(out, "\\u%04x", (U32) c);
                } else {
                    fputc((int) c, out);
                }

                break;
        }
    }
}

static void _arbor_render_json(ArborNode const *const node, U32 const level, ArborOptions const *const options, FILE *const out) {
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

        return;
    }

    if (node->children_size == 0) {
        fputs(", \"children\": [] }", out);

        return;
    }

    fputs(", \"children\": [\n", out);

    for (USize i = 0; i < node->children_size; i += 1) {
        _arbor_render_json(node->children[i], level + 1, options, out);
        fputs(i + 1 == node->children_size ? "\n" : ",\n", out);
    }

    _arbor_indent(out, level);
    fputs("] }", out);
}

static void _arbor_yaml_scalar(FILE *const out, char const *const text) {
    fputc('"', out);

    for (USize i = 0; text[i] != '\0'; i += 1) {
        char const c = text[i];

        if (c == '"' || c == '\\') {
            fputc('\\', out);
            fputc(c, out);
        } else if (c == '\n') {
            fputs("\\n", out);
        } else if (c == '\t') {
            fputs("\\t", out);
        } else {
            fputc(c, out);
        }
    }

    fputc('"', out);
}

static void _arbor_render_yaml(ArborNode const *const node, U32 const level, ArborOptions const *const options, FILE *const out) {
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
}

static void _arbor_render_paths(ArborNode const *const node, char const *const path, ArborOptions const *const options, FILE *const out) {
    // --print0 uses NUL separators (safe for paths with spaces/newlines, xargs -0 friendly).
    fputs(path, out);
    fputc(options->print0 ? '\0' : '\n', out);

    for (USize i = 0; i < node->children_size; i += 1) {
        char *const child_path = _arbor_join(path, node->children[i]->name);

        _arbor_render_paths(node->children[i], child_path, options, out);

        char_delete(child_path);
    }
}

static void _arbor_csv_field(FILE *const out, char const *const text) {
    bool needs_quote = false;

    for (USize i = 0; text[i] != '\0'; i += 1) {
        char const c = text[i];

        if (c == ',' || c == '"' || c == '\n' || c == '\r') {
            needs_quote = true;

            break;
        }
    }

    if (!needs_quote) {
        fputs(text, out);

        return;
    }

    fputc('"', out);

    for (USize i = 0; text[i] != '\0'; i += 1) {
        if (text[i] == '"') {
            fputc('"', out);
        }

        fputc(text[i], out);
    }

    fputc('"', out);
}

static void _arbor_render_csv(ArborNode const *const node, char const *const path, U32 const depth, ArborOptions const *const options, FILE *const out) {
    _arbor_csv_field(out, path);
    fputc(',', out);
    _arbor_csv_field(out, node->name);
    fprintf(out, ",%s,%u", node->is_link ? "symlink" : node->is_dir ? "directory" : "file", depth);

    if (options->show_size || options->du) {
        if (_arbor_node_shows_size(node, options)) {
            fprintf(out, ",%llu", (unsigned long long) node->size);
        } else {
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
}

static void _arbor_html_escape(FILE *const out, char const *const text) {
    for (USize i = 0; text[i] != '\0'; i += 1) {
        char const c = text[i];

        switch (c) {
            case '&': fputs("&amp;", out);  break;
            case '<': fputs("&lt;", out);   break;
            case '>': fputs("&gt;", out);   break;
            case '"': fputs("&quot;", out); break;
            default:  fputc(c, out);        break;
        }
    }
}

static void _arbor_render_html_node(ArborNode const *const node, U32 const level, FILE *const out) {
    _arbor_indent(out, level);

    if (!node->is_dir) {
        fputs("<li>", out);
        _arbor_html_escape(out, node->name);
        fputs("</li>\n", out);

        return;
    }

    fputs("<li><details open><summary>", out);
    _arbor_html_escape(out, node->name);
    fputs("</summary>\n", out);

    if (node->children_size > 0) {
        _arbor_indent(out, level);
        fputs("<ul>\n", out);

        for (USize i = 0; i < node->children_size; i += 1) {
            _arbor_render_html_node(node->children[i], level + 1, out);
        }

        _arbor_indent(out, level);
        fputs("</ul>\n", out);
    }

    _arbor_indent(out, level);
    fputs("</details></li>\n", out);
}

static void _arbor_render_html(ArborNode const *const node, FILE *const out) {
    fputs("<!DOCTYPE html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n<title>arbor</title>\n", out);
    fputs("<style>body{font-family:monospace;} ul{list-style:none;}</style>\n</head>\n<body>\n<ul class=\"arbor\">\n", out);

    _arbor_render_html_node(node, 0, out);

    fputs("</ul>\n</body>\n</html>\n", out);
}

static void _arbor_mermaid_label(FILE *const out, char const *const text) {
    for (USize i = 0; text[i] != '\0'; i += 1) {
        char const c = text[i];

        if (c == '"') {
            fputc('\'', out);
        } else if (c == '\n') {
            fputc(' ', out);
        } else {
            fputc(c, out);
        }
    }
}

static void _arbor_render_mermaid_node(ArborNode const *const node, U32 const id, U32 *const next_id, FILE *const out) {
    fprintf(out, "  n%u[\"", id);
    _arbor_mermaid_label(out, node->name);
    fputs("\"]\n", out);

    for (USize i = 0; i < node->children_size; i += 1) {
        U32 const child_id = *next_id;

        *next_id += 1;

        fprintf(out, "  n%u --> n%u\n", id, child_id);

        _arbor_render_mermaid_node(node->children[i], child_id, next_id, out);
    }
}

/*==============================================================================
 * MARK: - API
 *============================================================================*/

bool arbor_run(ArborOptions const *const options) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "options", (void*) options);
    error_check_null(LOG_METADATA, "options->out", (void*) options->out);

    // memory_empty only catches nullptr; an explicit "" would reach char_new_3(_, 0) and
    // abort, so treat a zero-length root as the "." default too.
    char const *const root_arg = (options->root == nullptr || options->root[0] == '\0') ? "." : options->root;
    char *const root           = _arbor_trim_root(root_arg);
    bool const from_file       = !memory_empty((void*) options->from_file);

    _arbor_sort_options = options;

    ArborNode *tree = nullptr;

    if (from_file) {
        FILE *input      = stdin;
        bool close_input = false;

        // "-" reads stdin; any other value is opened as a path-list file.
        if (!(options->from_file[0] == '-' && options->from_file[1] == '\0')) {
            input = file_open_1(options->from_file, "rb");

            if (memory_empty((void*) input)) {
                char_delete(root);

                trace_log_pop();

                return false;
            }

            close_input = true;
        }

        // When the root label names a real directory, stat leaves against it; otherwise the
        // paths are taken as-is (relative to the current directory).
        char const *const stat_base = dir_exists_1(root) ? root : nullptr;

        tree = _arbor_from_paths(input, root, stat_base, options);

        if (close_input) {
            file_close(&input);
        }

        // The disk walk filters inline; the path-list tree is filtered here, before the
        // --du roll-up so --dirs-only file sizes still fold into their directory totals.
        _arbor_filter_tree(tree, "", options);
        _arbor_sort_tree(tree);

        if (options->du) {
            _arbor_accumulate_du(tree);
        }
    } else {
        if (!dir_exists_1(root)) {
            char_delete(root);

            trace_log_pop();

            return false;
        }

        // The root has no parent listing to source its own metadata; stat its mtime once
        // (size stays 0 — a directory's size is the --du roll-up of its children).
        I64 root_mtime = 0;

        if (options->show_mtime || options->sort == ARBOR_SORT_MTIME) {
            file_modified_1(root, &root_mtime);
        }

        tree = _arbor_build(root, "", root, char_length(root), true, false, 0, root_mtime, 0, nullptr, options);

        // Root exists but could not be listed: honor the "false on unreadable root" contract.
        if (tree->unreadable) {
            _arbor_node_free(tree);
            char_delete(root);

            trace_log_pop();

            return false;
        }
    }

    if (options->prune) {
        _arbor_prune(tree);
    }

    bool const color = (options->color == ARBOR_COLOR_ALWAYS)
        || (options->color == ARBOR_COLOR_AUTO && _arbor_is_terminal(options->out));

    switch (options->format) {
        case ARBOR_FORMAT_TREE: {
            USize const size_width = (options->show_size || options->du) ? _arbor_size_column_width(tree, options) : 0;

            _arbor_render_columns(tree, size_width, options);
            fprintf(options->out, "%s\n", root);
            _arbor_render_tree(tree, "", color, size_width, 1, options);

            if (options->summary) {
                USize dirs  = 0;
                USize files = 0;

                _arbor_count(tree, &dirs, &files, 1, options);

                fprintf(options->out, "\n%llu %s, %llu %s\n",
                    (unsigned long long) dirs, dirs == 1 ? "directory" : "directories",
                    (unsigned long long) files, files == 1 ? "file" : "files");
            }

            break;
        }
        case ARBOR_FORMAT_MARKDOWN:
            _arbor_render_markdown(tree, 0, options->out);

            break;
        case ARBOR_FORMAT_JSON:
            _arbor_render_json(tree, 0, options, options->out);
            fputc('\n', options->out);

            break;
        case ARBOR_FORMAT_YAML:
            _arbor_render_yaml(tree, 0, options, options->out);

            break;
        case ARBOR_FORMAT_MERMAID: {
            U32 next_id = 1;

            fputs("```mermaid\ngraph TD\n", options->out);
            _arbor_render_mermaid_node(tree, 0, &next_id, options->out);
            fputs("```\n", options->out);

            break;
        }
        case ARBOR_FORMAT_HTML:
            _arbor_render_html(tree, options->out);

            break;
        case ARBOR_FORMAT_CSV:
            fputs("path,name,type,depth", options->out);

            if (options->show_size || options->du) {
                fputs(",size", options->out);
            }

            if (options->show_mtime) {
                fputs(",mtime", options->out);
            }

            fputc('\n', options->out);
            _arbor_render_csv(tree, root, 0, options, options->out);

            break;
        case ARBOR_FORMAT_PATHS:
            _arbor_render_paths(tree, root, options, options->out);

            break;
    }

    _arbor_node_free(tree);
    char_delete(root);

    trace_log_pop();

    return true;
}
// @audited cfw style=c2bf7f4c569f memsec=c2bf7f4c569f test=c2bf7f4c569f design=3a7f7304c766