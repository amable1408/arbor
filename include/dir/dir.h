/*
 * dir.h - Directory operations for the C Libraries Framework
 *
 * Features:
 *   - Cross-platform directory operations (Linux, Windows)
 *   - Idempotent single-level and recursive directory creation
 *   - Existence and emptiness queries that require the path to be a directory
 *   - Directory listing into an AL_String of entry names ("." and ".." excluded)
 *   - Directory listing with per-entry metadata (type/size/mtime) gathered in one scan
 *   - Guarded recursive copy that merges into the destination
 *   - Current working directory query and change
 *   - Empty-directory removal, guarded recursive removal, and rename
 *
 * Usage Examples:
 *   @code
 *   dir_create_all_1("uploads/42/photos");
 *
 *   if (dir_exists_1("uploads/42")) {
 *       AL_String entries = DEFAULT_INITIALIZATION;
 *
 *       if (dir_list_1("uploads/42", &entries)) {
 *           for (USize i = 0; i < al_string_get_size(&entries); i += 1) {
 *               log_message_1(LOG_LEVEL_INFO, "%s\n", string_get_data(al_string_at(&entries, i)));
 *           }
 *
 *           dir_list_uninit(&entries);
 *       }
 *   }
 *   @endcode
 *
 * Error Handling:
 *   - All API functions null-check their arguments first; see the error macros.
 *   - Functions returning bool indicate success (true) or failure (false).
 *   - The Str (_2) and String (_3) variants return false for empty paths
 *     instead of converting them.
 *   - dir_remove_all refuses dangerous paths (empty, root, drive root, "." or
 *     ".." segments) and never follows symbolic links or reparse points.
 *   - dir_copy_all refuses a destination that textually equals or lies inside
 *     the source (paths are compared as given, not canonicalized).
 *
 * Thread Safety:
 *   - Stateless; safe to call from multiple threads on distinct paths.
 *   - Concurrent operations on the same path race at the filesystem level; the
 *     caller must synchronize them.
 *
 * Memory Management:
 *   - dir_get_current returns a framework-allocated buffer; free it with
 *     char_delete.
 *   - dir_list fills a caller-provided AL_String whose elements it allocates;
 *     release both with dir_list_uninit.
 *   - dir_list_entries returns a heap-allocated DirEntry array (each name owned);
 *     release it with dir_list_entries_uninit.
 *
 * String Type Support:
 *   - Every path-taking function follows the framework overload pattern:
 *     _1 takes char*, _2 takes Str, _3 takes String. The _2/_3 variants copy
 *     the path to a NUL-terminated buffer and forward to _1.
 *
 * Performance Characteristics:
 *   - dir_create/dir_exists/dir_remove/dir_rename/dir_set_current are single
 *     system calls; dir_create_all issues one mkdir per path segment.
 *   - dir_list/dir_empty/dir_copy_all/dir_remove_all stream directory entries;
 *     the recursive walks descend per subdirectory and allocate one joined
 *     path per entry.
 *   - dir_list_entries streams entries like dir_list; on Windows every field comes
 *     from the enumeration, on Linux it adds one lstat per entry (plus a stat per link).
 *   - dir_copy_all copies file bodies in 64 KiB chunks (Linux) or via
 *     CopyFileA (Windows).
 *   - On Windows, entry removal inside dir_remove_all retries briefly
 *     (up to 10 x 50 ms) to absorb asynchronous deletes and transient
 *     sync-client locks; the worst case adds 500 ms per stubborn entry.
 *
 * Dependencies:
 *   - <container/arrayList/al_string.h>
 *   - Linux: <dirent.h>, <errno.h>, <sys/stat.h>, <unistd.h>
 *   - Windows: <platform/windows/windows.h>
 *
 * See dir.c for implementation details.
 */

#ifndef DIR_H
#define DIR_H

/*==============================================================================
 * MARK: - Includes
 *============================================================================*/
#ifdef __linux__
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#elif _WIN32
#include <platform/windows/windows.h>
#endif
#include <container/arrayList/al_string.h>

/*==============================================================================
 * MARK: - Types
 *============================================================================*/
/**
 * @brief One directory entry with the metadata gathered during a single scan.
 *
 * Produced by dir_list_entries; released as a block with dir_list_entries_uninit.
 * is_dir reflects the link target (the type test follows a symbolic link), while
 * is_link reports whether the entry itself is a symbolic link or surrogate
 * reparse point — so a link to a directory has both flags set.
 */
typedef struct DirEntry {
    char  *name;    /**< Entry name (no path), heap-owned. */
    bool   is_dir;  /**< Whether the entry (target, for a link) is a directory. */
    bool   is_link; /**< Whether the entry is a symbolic link / surrogate reparse point. */
    USize  size;    /**< File size in bytes (0 for directories or on stat failure). */
    I64    mtime;   /**< Last-modified epoch seconds (0 on stat failure). */
} DirEntry;

/*==============================================================================
 * MARK: - Public API
 *============================================================================*/
/**
 * @brief Recursively copy a directory tree into a destination (char*).
 * @param path      Source directory; must exist and must not itself be a
 *                  symbolic link or junction. Symbolic links inside the tree
 *                  are recreated as links on Linux; on Windows, surrogate
 *                  reparse points are not recreated and make the call return
 *                  false. Other special entries are skipped and reported as
 *                  failure.
 * @param path_new  Destination directory; created (with parents) when missing,
 *                  merged into when present — existing files are overwritten.
 *                  Refused when it textually equals or lies inside the source.
 * @return true when the whole tree was copied, false when refused or when any
 *         entry could not be copied.
 */
bool dir_copy_all_1(char const *const path, char const *const path_new);

/**
 * @brief Recursively copy a directory tree into a destination (Str).
 * @param path      Source directory as Str*.
 * @param path_new  Destination directory as Str*.
 * @return true when the whole tree was copied, false otherwise.
 */
bool dir_copy_all_2(Str const *const path, Str const *const path_new);

/**
 * @brief Recursively copy a directory tree into a destination (String).
 * @param path      Source directory as String*.
 * @param path_new  Destination directory as String*.
 * @return true when the whole tree was copied, false otherwise.
 */
bool dir_copy_all_3(String const *const path, String const *const path_new);

/**
 * @brief Create a single-level directory, treating "already exists" as success (char*).
 * @param path  Directory path to create (parents must already exist).
 * @return true when the directory exists after the call, false on failure.
 */
bool dir_create_1(char const *const path);

/**
 * @brief Create a single-level directory (Str).
 * @param path  Directory path as Str*.
 * @return true when the directory exists after the call, false on failure.
 */
bool dir_create_2(Str const *const path);

/**
 * @brief Create a single-level directory (String).
 * @param path  Directory path as String*.
 * @return true when the directory exists after the call, false on failure.
 */
bool dir_create_3(String const *const path);

/**
 * @brief Create a directory and every missing parent, mkdir -p semantics (char*).
 * @param path  Directory path to create; each segment is created in turn and
 *              "already exists" counts as success per segment.
 * @return true when the full path exists after the call, false on failure.
 */
bool dir_create_all_1(char const *const path);

/**
 * @brief Create a directory and every missing parent (Str).
 * @param path  Directory path as Str*.
 * @return true when the full path exists after the call, false on failure.
 */
bool dir_create_all_2(Str const *const path);

/**
 * @brief Create a directory and every missing parent (String).
 * @param path  Directory path as String*.
 * @return true when the full path exists after the call, false on failure.
 */
bool dir_create_all_3(String const *const path);

/**
 * @brief Check if a directory exists and contains no entries (char*).
 * @param path  Directory path to check.
 * @return true if the path is an existing directory with no entries besides
 *         "." and "..", false otherwise (including when it does not exist).
 */
bool dir_empty_1(char const *const path);

/**
 * @brief Check if a directory exists and contains no entries (Str).
 * @param path  Directory path as Str*.
 * @return true if the path is an existing empty directory, false otherwise.
 */
bool dir_empty_2(Str const *const path);

/**
 * @brief Check if a directory exists and contains no entries (String).
 * @param path  Directory path as String*.
 * @return true if the path is an existing empty directory, false otherwise.
 */
bool dir_empty_3(String const *const path);

/**
 * @brief Check if a path exists and is a directory (char*).
 * @param path  Path to check.
 * @return true if the path exists and is a directory, false otherwise.
 */
bool dir_exists_1(char const *const path);

/**
 * @brief Check if a path exists and is a directory (Str).
 * @param path  Path as Str*.
 * @return true if the path exists and is a directory, false otherwise.
 */
bool dir_exists_2(Str const *const path);

/**
 * @brief Check if a path exists and is a directory (String).
 * @param path  Path as String*.
 * @return true if the path exists and is a directory, false otherwise.
 */
bool dir_exists_3(String const *const path);

/**
 * @brief Get the current working directory.
 * @return Framework-allocated copy of the current working directory path, or
 *         nullptr on failure. Free it with char_delete.
 */
char* dir_get_current(void);

/**
 * @brief List the entries of a directory, "." and ".." excluded (char*).
 * @param path  Directory path to list.
 * @param out   Receives the entry names on success; the previous contents are
 *              overwritten without being freed. Release with dir_list_uninit.
 * @return true when the directory was listed (an empty directory yields an
 *         empty list), false when it could not be opened.
 */
bool dir_list_1(char const *const path, AL_String *const out);

/**
 * @brief List the entries of a directory (Str).
 * @param path  Directory path as Str*.
 * @param out   Receives the entry names on success; release with dir_list_uninit.
 * @return true when the directory was listed, false otherwise.
 */
bool dir_list_2(Str const *const path, AL_String *const out);

/**
 * @brief List the entries of a directory (String).
 * @param path  Directory path as String*.
 * @param out   Receives the entry names on success; release with dir_list_uninit.
 * @return true when the directory was listed, false otherwise.
 */
bool dir_list_3(String const *const path, AL_String *const out);

/**
 * @brief List a directory with per-entry metadata gathered in one scan (char*).
 *
 * Faster than dir_list + per-entry stat: on Windows every field comes from the
 * directory enumeration itself (no extra system call per entry); on Linux one
 * lstat per entry supplies the type/size/mtime, plus a follow-up stat only for
 * the occasional symbolic link. "." and ".." are excluded.
 *
 * @param path         Directory path to list.
 * @param out_entries  Receives a heap-allocated array of DirEntry on success
 *                     (nullptr when the directory is empty). Release the array
 *                     and every entry name with dir_list_entries_uninit.
 * @param out_count    Receives the number of entries written (0 when empty).
 * @return true when the directory was listed, false when it could not be opened.
 */
bool dir_list_entries_1(char const *const path, DirEntry **const out_entries, USize *const out_count);

/**
 * @brief List a directory with per-entry metadata (Str).
 * @param path         Directory path as Str*.
 * @param out_entries  Receives the entry array; release with dir_list_entries_uninit.
 * @param out_count    Receives the number of entries written.
 * @return true when the directory was listed, false otherwise.
 */
bool dir_list_entries_2(Str const *const path, DirEntry **const out_entries, USize *const out_count);

/**
 * @brief List a directory with per-entry metadata (String).
 * @param path         Directory path as String*.
 * @param out_entries  Receives the entry array; release with dir_list_entries_uninit.
 * @param out_count    Receives the number of entries written.
 * @return true when the directory was listed, false otherwise.
 */
bool dir_list_entries_3(String const *const path, DirEntry **const out_entries, USize *const out_count);

/**
 * @brief Release an entry array produced by dir_list_entries, including every name.
 * @param entries  Array to release; safe when nullptr.
 * @param count    Number of entries in the array.
 */
void dir_list_entries_uninit(DirEntry *const entries, USize const count);

/**
 * @brief Release a list produced by dir_list, including every element.
 * @param self  Pointer to the list to release; safe on an empty list.
 */
void dir_list_uninit(AL_String *const self);

/**
 * @brief Remove an empty directory (char*).
 * @param path  Directory path to remove; fails when the directory is not empty.
 * @return true when the directory was removed, false on failure.
 */
bool dir_remove_1(char const *const path);

/**
 * @brief Remove an empty directory (Str).
 * @param path  Directory path as Str*.
 * @return true when the directory was removed, false on failure.
 */
bool dir_remove_2(Str const *const path);

/**
 * @brief Remove an empty directory (String).
 * @param path  Directory path as String*.
 * @return true when the directory was removed, false on failure.
 */
bool dir_remove_3(String const *const path);

/**
 * @brief Recursively remove a directory and everything inside it (char*).
 * @param path  Directory path to remove. Refused when empty, a filesystem or
 *              drive root, made only of separators, containing a "." or ".."
 *              segment, or itself a symbolic link or junction. Symbolic links
 *              and junctions inside the tree are removed as links, never
 *              followed; non-surrogate reparse points (cloud placeholders) are
 *              traversed like plain entries.
 * @return true when the whole tree was removed, false when refused or when any
 *         entry could not be removed.
 */
bool dir_remove_all_1(char const *const path);

/**
 * @brief Recursively remove a directory and everything inside it (Str).
 * @param path  Directory path as Str*.
 * @return true when the whole tree was removed, false otherwise.
 */
bool dir_remove_all_2(Str const *const path);

/**
 * @brief Recursively remove a directory and everything inside it (String).
 * @param path  Directory path as String*.
 * @return true when the whole tree was removed, false otherwise.
 */
bool dir_remove_all_3(String const *const path);

/**
 * @brief Rename or move a directory (char*).
 * @param path      Existing directory path.
 * @param path_new  New directory path; must not already exist.
 * @return true when the directory was renamed, false on failure.
 */
bool dir_rename_1(char const *const path, char const *const path_new);

/**
 * @brief Rename or move a directory (Str).
 * @param path      Existing directory path as Str*.
 * @param path_new  New directory path as Str*.
 * @return true when the directory was renamed, false on failure.
 */
bool dir_rename_2(Str const *const path, Str const *const path_new);

/**
 * @brief Rename or move a directory (String).
 * @param path      Existing directory path as String*.
 * @param path_new  New directory path as String*.
 * @return true when the directory was renamed, false on failure.
 */
bool dir_rename_3(String const *const path, String const *const path_new);

/**
 * @brief Change the current working directory (char*).
 * @param path  Directory path to change into.
 * @return true when the working directory changed, false on failure.
 */
bool dir_set_current_1(char const *const path);

/**
 * @brief Change the current working directory (Str).
 * @param path  Directory path as Str*.
 * @return true when the working directory changed, false on failure.
 */
bool dir_set_current_2(Str const *const path);

/**
 * @brief Change the current working directory (String).
 * @param path  Directory path as String*.
 * @return true when the working directory changed, false on failure.
 */
bool dir_set_current_3(String const *const path);

#endif // DIR_H
// @audited cfw style=0e6153a47413 memsec=0e6153a47413 test=0e6153a47413