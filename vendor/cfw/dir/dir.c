#include <dir/dir.h>

/*==============================================================================
 * MARK: - Macros and Constants
 *============================================================================*/
#define _DIR_COPY_CHUNK_SIZE    65536
#define _DIR_CURRENT_CAPACITY   4096
#define _DIR_REMOVE_RETRY_COUNT 10
#define _DIR_REMOVE_RETRY_MS    50

/*==============================================================================
 * MARK: - Private Functions
 *============================================================================*/
static bool _dir_copy_file(char const *const path, char const *const path_new);
static bool _dir_entry_name_valid(char const *const name);
static char* _dir_path_join(char const *const parent, USize const parent_size, char const *const name, USize const name_size);

static bool _dir_copy_all_recurse(char const *const path, char const *const path_new) {
    trace_log_push(LOG_METADATA);

    USize const path_size     = char_length(path);
    USize const path_new_size = char_length(path_new);

    bool copied = dir_create_1(path_new);

#ifdef __linux__
    DIR *const dir = opendir(path);

    copied = copied && !memory_empty(dir);

    if (copied) {
        for (struct dirent const *entry = readdir(dir); !memory_empty(entry); entry = readdir(dir)) {
            if (!_dir_entry_name_valid(entry->d_name)) {
                continue;
            }

            USize const name_size = char_length(entry->d_name);

            char *const child     = _dir_path_join(path, path_size, entry->d_name, name_size);
            char *const child_new = _dir_path_join(path_new, path_new_size, entry->d_name, name_size);

            struct stat info = DEFAULT_INITIALIZATION;

            if (lstat(child, &info) != 0) {
                copied = false;
            }
            else if (S_ISLNK(info.st_mode)) {
                char target[_DIR_CURRENT_CAPACITY] = DEFAULT_INITIALIZATION;

                ISize const target_size = (ISize) readlink(child, target, sizeof target - 1);

                unlink(child_new);

                copied = target_size > 0 && symlink(target, child_new) == 0 && copied;
            }
            else if (S_ISDIR(info.st_mode)) {
                copied = _dir_copy_all_recurse(child, child_new) && copied;
            }
            else if (S_ISREG(info.st_mode)) {
                copied = _dir_copy_file(child, child_new) && copied;
            }
            else {
                copied = false;
            }

            char_delete(child);
            char_delete(child_new);
        }
    }

    if (!memory_empty(dir)) {
        closedir(dir);
    }
#elif OS_WINDOWS
    char *const search = _dir_path_join(path, path_size, "*", 1);

    WIN32_FIND_DATAA data = DEFAULT_INITIALIZATION;

    HANDLE const find = FindFirstFileA(search, &data);

    char_delete(search);

    copied = copied && find != INVALID_HANDLE_VALUE;

    if (copied) {
        do {
            if (!_dir_entry_name_valid(data.cFileName)) {
                continue;
            }

            USize const name_size = char_length(data.cFileName);

            char *const child     = _dir_path_join(path, path_size, data.cFileName, name_size);
            char *const child_new = _dir_path_join(path_new, path_new_size, data.cFileName, name_size);

            bool const directory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            bool const link      = (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && IsReparseTagNameSurrogate(data.dwReserved0);

            if (link) {
                /* Recreating a symlink/junction needs elevation; report failure. */
                copied = false;
            }
            else if (directory) {
                copied = _dir_copy_all_recurse(child, child_new) && copied;
            }
            else {
                copied = _dir_copy_file(child, child_new) && copied;
            }

            char_delete(child);
            char_delete(child_new);
        } while (FindNextFileA(find, &data));
    }

    if (find != INVALID_HANDLE_VALUE) {
        FindClose(find);
    }
#endif

    trace_log_pop();

    return copied;
}

static bool _dir_copy_file(char const *const path, char const *const path_new) {
    trace_log_push(LOG_METADATA);

    bool copied = false;

#ifdef __linux__
    FILE *const source = fopen(path, "rb");

    if (!memory_empty(source)) {
        FILE *const destination = fopen(path_new, "wb");

        if (!memory_empty(destination)) {
            char *const buffer = char_new_1(_DIR_COPY_CHUNK_SIZE);

            copied = true;

            for (USize read = fread(buffer, 1, _DIR_COPY_CHUNK_SIZE, source); read > 0; read = fread(buffer, 1, _DIR_COPY_CHUNK_SIZE, source)) {
                copied = fwrite(buffer, 1, read, destination) == read && copied;
            }

            copied = ferror(source) == 0 && copied;

            char_delete(buffer);

            fclose(destination);
        }

        fclose(source);
    }
#elif OS_WINDOWS
    copied = CopyFileA(path, path_new, FALSE) != 0;
#endif

    trace_log_pop();

    return copied;
}

#ifdef OS_WINDOWS
static bool _dir_delete_retry(char const *const path, bool const directory) {
    trace_log_push(LOG_METADATA);

    bool removed = (directory ? RemoveDirectoryA(path) : DeleteFileA(path)) != 0;

    /* Deletes are asynchronous on Windows and sync clients (Dropbox, OneDrive)
     * hold transient handles on fresh entries; retry briefly before reporting
     * failure. */
    for (USize i = 0; i < _DIR_REMOVE_RETRY_COUNT && !removed; i += 1) {
        DWORD const error = GetLastError();

        if (error != ERROR_DIR_NOT_EMPTY && error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED) {
            break;
        }

        Sleep(_DIR_REMOVE_RETRY_MS);

        removed = (directory ? RemoveDirectoryA(path) : DeleteFileA(path)) != 0;
    }

    trace_log_pop();

    return removed;
}
#endif

static bool _dir_entry_name_valid(char const *const name) {
    trace_log_push(LOG_METADATA);

    bool const dot     = name[0] == '.' && name[1] == '\0';
    bool const dot_dot = name[0] == '.' && name[1] == '.' && name[2] == '\0';

    trace_log_pop();

    return !dot && !dot_dot;
}

static char* _dir_path_join(char const *const parent, USize const parent_size, char const *const name, USize const name_size) {
    trace_log_push(LOG_METADATA);

    char *const path = char_new_1(parent_size + 1 + name_size);

    char_copy_2(path, parent, parent_size);

    path[parent_size] = '/';

    char_copy_2(path + parent_size + 1, name, name_size);

    path[parent_size + 1 + name_size] = '\0';

    trace_log_pop();

    return path;
}

static bool _dir_path_within(char const *const parent, USize const parent_size, char const *const path, USize const path_size) {
    trace_log_push(LOG_METADATA);

    bool within = parent_size > 0 && path_size >= parent_size;

    for (USize i = 0; i < parent_size && within; i += 1) {
        bool const parent_separator = parent[i] == '/' || parent[i] == '\\';
        bool const path_separator   = path[i] == '/' || path[i] == '\\';

        within = (parent_separator && path_separator) || parent[i] == path[i];
    }

    if (within && path_size > parent_size) {
        within = path[parent_size] == '/' || path[parent_size] == '\\';
    }

    trace_log_pop();

    return within;
}

static bool _dir_remove_all_allowed(char const *const path, USize const path_size) {
    trace_log_push(LOG_METADATA);

    bool allowed = path_size > 0;

    if (allowed) {
        bool separators_only = true;

        for (USize i = 0; i < path_size && separators_only; i += 1) {
            separators_only = path[i] == '/' || path[i] == '\\';
        }

        allowed = !separators_only;
    }

    if (allowed && path_size <= 3 && path_size >= 2 && path[1] == ':') {
        allowed = false;
    }

    if (allowed) {
        USize segment_start = 0;

        for (USize i = 0; i <= path_size && allowed; i += 1) {
            if (i == path_size || path[i] == '/' || path[i] == '\\') {
                USize const segment_size = i - segment_start;

                bool const dot     = segment_size == 1 && path[segment_start] == '.';
                bool const dot_dot = segment_size == 2 && path[segment_start] == '.' && path[segment_start + 1] == '.';

                allowed = !dot && !dot_dot;

                segment_start = i + 1;
            }
        }
    }

    trace_log_pop();

    return allowed;
}

static bool _dir_remove_all_recurse(char const *const path) {
    trace_log_push(LOG_METADATA);

    USize const path_size = char_length(path);

    bool removed = false;

#ifdef __linux__
    DIR *const dir = opendir(path);

    if (!memory_empty(dir)) {
        removed = true;

        for (struct dirent const *entry = readdir(dir); !memory_empty(entry); entry = readdir(dir)) {
            if (!_dir_entry_name_valid(entry->d_name)) {
                continue;
            }

            char *const child = _dir_path_join(path, path_size, entry->d_name, char_length(entry->d_name));

            struct stat info = DEFAULT_INITIALIZATION;

            if (lstat(child, &info) != 0) {
                removed = false;
            }
            else if (S_ISDIR(info.st_mode)) {
                removed = _dir_remove_all_recurse(child) && removed;
            }
            else {
                removed = unlink(child) == 0 && removed;
            }

            char_delete(child);
        }

        closedir(dir);

        removed = rmdir(path) == 0 && removed;
    }
#elif OS_WINDOWS
    char *const search = _dir_path_join(path, path_size, "*", 1);

    WIN32_FIND_DATAA data = DEFAULT_INITIALIZATION;

    HANDLE const find = FindFirstFileA(search, &data);

    char_delete(search);

    if (find != INVALID_HANDLE_VALUE) {
        removed = true;

        do {
            if (!_dir_entry_name_valid(data.cFileName)) {
                continue;
            }

            char *const child = _dir_path_join(path, path_size, data.cFileName, char_length(data.cFileName));

            bool const directory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            /* Name-surrogate reparse points only (symlinks, junctions): cloud
             * placeholders (Dropbox, OneDrive) also set the reparse attribute
             * but are real directories/files that must be traversed. */
            bool const link      = (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && IsReparseTagNameSurrogate(data.dwReserved0);

            if (link) {
                removed = _dir_delete_retry(child, directory) && removed;
            }
            else if (directory) {
                removed = _dir_remove_all_recurse(child) && removed;
            }
            else {
                removed = _dir_delete_retry(child, false) && removed;
            }

            char_delete(child);
        } while (FindNextFileA(find, &data));

        FindClose(find);

        removed = _dir_delete_retry(path, true) && removed;
    }
#endif

    trace_log_pop();

    return removed;
}

/*==============================================================================
 * MARK: - Public API
 *============================================================================*/
bool dir_copy_all_1(char const *const path, char const *const path_new) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);
    error_check_null(LOG_METADATA, "path_new", (void*) path_new);

    USize const path_size     = char_length(path);
    USize const path_new_size = char_length(path_new);

    bool copied = path_size > 0 && path_new_size > 0 && !_dir_path_within(path, path_size, path_new, path_new_size);

#ifdef __linux__
    struct stat info = DEFAULT_INITIALIZATION;

    copied = copied && lstat(path, &info) == 0 && S_ISDIR(info.st_mode);
#elif OS_WINDOWS
    if (copied) {
        WIN32_FIND_DATAA info = DEFAULT_INITIALIZATION;

        HANDLE const find = FindFirstFileA(path, &info);

        copied = find != INVALID_HANDLE_VALUE;

        if (copied) {
            bool const directory = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            bool const link      = (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && IsReparseTagNameSurrogate(info.dwReserved0);

            copied = directory && !link;

            FindClose(find);
        }
    }
#endif

    copied = copied && dir_create_all_1(path_new) && _dir_copy_all_recurse(path, path_new);

    trace_log_pop();

    return copied;
}

bool dir_copy_all_2(Str const *const path, Str const *const path_new) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);
    error_check_null(LOG_METADATA, "path_new", (void*) path_new);

    bool copied = false;

    if (str_get_size(path) > 0 && str_get_size(path_new) > 0) {
        char *const data     = char_new_3(str_get_data(path), str_get_size(path));
        char *const data_new = char_new_3(str_get_data(path_new), str_get_size(path_new));

        copied = dir_copy_all_1(data, data_new);

        char_delete(data);
        char_delete(data_new);
    }

    trace_log_pop();

    return copied;
}

bool dir_copy_all_3(String const *const path, String const *const path_new) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);
    error_check_null(LOG_METADATA, "path_new", (void*) path_new);

    bool copied = false;

    if (string_get_size(path) > 0 && string_get_size(path_new) > 0) {
        char *const data     = char_new_3(string_get_data(path), string_get_size(path));
        char *const data_new = char_new_3(string_get_data(path_new), string_get_size(path_new));

        copied = dir_copy_all_1(data, data_new);

        char_delete(data);
        char_delete(data_new);
    }

    trace_log_pop();

    return copied;
}

bool dir_create_1(char const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool created = false;

#ifdef __linux__
    created = mkdir(path, 0755) == 0 || errno == EEXIST;
#elif OS_WINDOWS
    created = CreateDirectoryA(path, nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS;
#endif

    trace_log_pop();

    return created;
}

bool dir_create_2(Str const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool created = false;

    if (str_get_size(path) > 0) {
        char *const data = char_new_3(str_get_data(path), str_get_size(path));

        created = dir_create_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return created;
}

bool dir_create_3(String const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool created = false;

    if (string_get_size(path) > 0) {
        char *const data = char_new_3(string_get_data(path), string_get_size(path));

        created = dir_create_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return created;
}

bool dir_create_all_1(char const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    USize const path_size = char_length(path);

    bool created = path_size > 0;

    if (created) {
        char *const prefix = char_new_3(path, path_size);

        for (USize i = 1; i < path_size && created; i += 1) {
            bool const separator = prefix[i] == '/' || prefix[i] == '\\';
            bool const boundary  = separator && prefix[i - 1] != '/' && prefix[i - 1] != '\\' && prefix[i - 1] != ':';

            if (boundary) {
                prefix[i] = '\0';

                created = dir_create_1(prefix);

                prefix[i] = path[i];
            }
        }

        bool const trailing = path[path_size - 1] == '/' || path[path_size - 1] == '\\' || path[path_size - 1] == ':';

        if (created && !trailing) {
            created = dir_create_1(prefix);
        }

        char_delete(prefix);
    }

    trace_log_pop();

    return created;
}

bool dir_create_all_2(Str const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool created = false;

    if (str_get_size(path) > 0) {
        char *const data = char_new_3(str_get_data(path), str_get_size(path));

        created = dir_create_all_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return created;
}

bool dir_create_all_3(String const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool created = false;

    if (string_get_size(path) > 0) {
        char *const data = char_new_3(string_get_data(path), string_get_size(path));

        created = dir_create_all_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return created;
}

bool dir_empty_1(char const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool empty = false;

#ifdef __linux__
    DIR *const dir = opendir(path);

    if (!memory_empty(dir)) {
        empty = true;

        for (struct dirent const *entry = readdir(dir); !memory_empty(entry) && empty; entry = readdir(dir)) {
            empty = !_dir_entry_name_valid(entry->d_name);
        }

        closedir(dir);
    }
#elif OS_WINDOWS
    USize const path_size = char_length(path);

    if (path_size > 0 && dir_exists_1(path)) {
        char *const search = _dir_path_join(path, path_size, "*", 1);

        WIN32_FIND_DATAA data = DEFAULT_INITIALIZATION;

        HANDLE const find = FindFirstFileA(search, &data);

        char_delete(search);

        if (find != INVALID_HANDLE_VALUE) {
            empty = true;

            do {
                empty = !_dir_entry_name_valid(data.cFileName);
            } while (empty && FindNextFileA(find, &data));

            FindClose(find);
        }
    }
#endif

    trace_log_pop();

    return empty;
}

bool dir_empty_2(Str const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool empty = false;

    if (str_get_size(path) > 0) {
        char *const data = char_new_3(str_get_data(path), str_get_size(path));

        empty = dir_empty_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return empty;
}

bool dir_empty_3(String const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool empty = false;

    if (string_get_size(path) > 0) {
        char *const data = char_new_3(string_get_data(path), string_get_size(path));

        empty = dir_empty_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return empty;
}

bool dir_exists_1(char const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool exists = false;

#ifdef __linux__
    struct stat info = DEFAULT_INITIALIZATION;

    exists = stat(path, &info) == 0 && S_ISDIR(info.st_mode);
#elif OS_WINDOWS
    DWORD const attributes = GetFileAttributesA(path);

    exists = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
#endif

    trace_log_pop();

    return exists;
}

bool dir_exists_2(Str const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool exists = false;

    if (str_get_size(path) > 0) {
        char *const data = char_new_3(str_get_data(path), str_get_size(path));

        exists = dir_exists_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return exists;
}

bool dir_exists_3(String const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool exists = false;

    if (string_get_size(path) > 0) {
        char *const data = char_new_3(string_get_data(path), string_get_size(path));

        exists = dir_exists_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return exists;
}

char* dir_get_current(void) {
    trace_log_push(LOG_METADATA);

    char *current = nullptr;

    char buffer[_DIR_CURRENT_CAPACITY] = DEFAULT_INITIALIZATION;

#ifdef __linux__
    if (!memory_empty(getcwd(buffer, sizeof buffer))) {
        current = char_new_2(buffer);
    }
#elif OS_WINDOWS
    DWORD const size = GetCurrentDirectoryA(_DIR_CURRENT_CAPACITY, buffer);

    if (size > 0 && size < _DIR_CURRENT_CAPACITY) {
        current = char_new_2(buffer);
    }
#endif

    trace_log_pop();

    return current;
}

bool dir_list_1(char const *const path, AL_String *const out) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);
    error_check_null(LOG_METADATA, "out", (void*) out);

    bool listed = false;

#ifdef __linux__
    DIR *const dir = opendir(path);

    if (!memory_empty(dir)) {
        *out = al_string_init_1();

        for (struct dirent const *entry = readdir(dir); !memory_empty(entry); entry = readdir(dir)) {
            if (_dir_entry_name_valid(entry->d_name)) {
                USize const name_size = char_length(entry->d_name);

                String name = string_init_4(char_new_3(entry->d_name, name_size), name_size);

                al_string_add_last(out, &name);
            }
        }

        closedir(dir);

        listed = true;
    }
#elif OS_WINDOWS
    USize const path_size = char_length(path);

    if (path_size > 0 && dir_exists_1(path)) {
        char *const search = _dir_path_join(path, path_size, "*", 1);

        WIN32_FIND_DATAA data = DEFAULT_INITIALIZATION;

        HANDLE const find = FindFirstFileA(search, &data);

        char_delete(search);

        if (find != INVALID_HANDLE_VALUE) {
            *out = al_string_init_1();

            do {
                if (_dir_entry_name_valid(data.cFileName)) {
                    USize const name_size = char_length(data.cFileName);

                    String name = string_init_4(char_new_3(data.cFileName, name_size), name_size);

                    al_string_add_last(out, &name);
                }
            } while (FindNextFileA(find, &data));

            FindClose(find);

            listed = true;
        }
    }
#endif

    trace_log_pop();

    return listed;
}

bool dir_list_2(Str const *const path, AL_String *const out) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool listed = false;

    if (str_get_size(path) > 0) {
        char *const data = char_new_3(str_get_data(path), str_get_size(path));

        listed = dir_list_1(data, out);

        char_delete(data);
    }

    trace_log_pop();

    return listed;
}

bool dir_list_3(String const *const path, AL_String *const out) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool listed = false;

    if (string_get_size(path) > 0) {
        char *const data = char_new_3(string_get_data(path), string_get_size(path));

        listed = dir_list_1(data, out);

        char_delete(data);
    }

    trace_log_pop();

    return listed;
}

bool dir_list_entries_1(char const *const path, DirEntry **const out_entries, USize *const out_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);
    error_check_null(LOG_METADATA, "out_entries", (void*) out_entries);
    error_check_null(LOG_METADATA, "out_count", (void*) out_count);

    bool listed       = false;
    DirEntry *entries = nullptr;
    USize count       = 0;
    USize capacity    = 0;

#ifdef __linux__
    USize const path_size = char_length(path);
    DIR *const dir        = opendir(path);

    if (!memory_empty(dir)) {
        for (struct dirent const *entry = readdir(dir); !memory_empty(entry); entry = readdir(dir)) {
            if (!_dir_entry_name_valid(entry->d_name)) {
                continue;
            }

            USize const name_size = char_length(entry->d_name);
            char *const child     = _dir_path_join(path, path_size, entry->d_name, name_size);

            DirEntry item = DEFAULT_INITIALIZATION;

            item.name = char_new_3(entry->d_name, name_size);

            // One lstat covers non-links; a link needs a follow-up stat to resolve the
            // target's type and size (falling back to the link's own mtime if broken).
            struct stat link_info = DEFAULT_INITIALIZATION;

            if (lstat(child, &link_info) == 0) {
                item.is_link = S_ISLNK(link_info.st_mode);

                if (!item.is_link) {
                    item.is_dir = S_ISDIR(link_info.st_mode);
                    item.size   = (USize) link_info.st_size;
                    item.mtime  = (I64) link_info.st_mtime;
                }
                else {
                    struct stat target_info = DEFAULT_INITIALIZATION;

                    if (stat(child, &target_info) == 0) {
                        item.is_dir = S_ISDIR(target_info.st_mode);
                        item.size   = (USize) target_info.st_size;
                        item.mtime  = (I64) target_info.st_mtime;
                    }
                    else {
                        item.mtime = (I64) link_info.st_mtime;
                    }
                }
            }

            char_delete(child);

            if (count == capacity) {
                USize const next = capacity == 0 ? 16 : capacity * 2;

                entries = capacity == 0 ? (DirEntry*) memory_alloc(next * sizeof(DirEntry)) : (DirEntry*) memory_realloc(entries, next * sizeof(DirEntry));

                error_check_null(LOG_METADATA, "entries", (void*) entries);

                capacity = next;
            }

            entries[count] = item;
            count         += 1;
        }

        closedir(dir);

        listed = true;
    }
#elif OS_WINDOWS
    USize const path_size = char_length(path);

    if (path_size > 0 && dir_exists_1(path)) {
        char *const search = _dir_path_join(path, path_size, "*", 1);

        WIN32_FIND_DATAA data = DEFAULT_INITIALIZATION;

        HANDLE const find = FindFirstFileA(search, &data);

        char_delete(search);

        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (!_dir_entry_name_valid(data.cFileName)) {
                    continue;
                }

                USize const name_size = char_length(data.cFileName);

                DirEntry item = DEFAULT_INITIALIZATION;

                item.name    = char_new_3(data.cFileName, name_size);
                item.is_dir  = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
                item.is_link = (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && IsReparseTagNameSurrogate(data.dwReserved0);
                item.size    = ((USize) data.nFileSizeHigh << 32) | (USize) data.nFileSizeLow;

                // FILETIME is 100 ns ticks since 1601-01-01; convert to Unix epoch seconds.
                ULARGE_INTEGER write_time = DEFAULT_INITIALIZATION;

                write_time.LowPart  = data.ftLastWriteTime.dwLowDateTime;
                write_time.HighPart = data.ftLastWriteTime.dwHighDateTime;

                item.mtime = (I64) ((write_time.QuadPart - 116444736000000000ULL) / 10000000ULL);

                if (count == capacity) {
                    USize const next = capacity == 0 ? 16 : capacity * 2;

                    entries = capacity == 0 ? (DirEntry*) memory_alloc(next * sizeof(DirEntry)) : (DirEntry*) memory_realloc(entries, next * sizeof(DirEntry));

                    error_check_null(LOG_METADATA, "entries", (void*) entries);

                    capacity = next;
                }

                entries[count] = item;
                count         += 1;
            } while (FindNextFileA(find, &data));

            FindClose(find);

            listed = true;
        }
    }
#endif

    if (listed) {
        *out_entries = entries;
        *out_count   = count;
    }

    trace_log_pop();

    return listed;
}

bool dir_list_entries_2(Str const *const path, DirEntry **const out_entries, USize *const out_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool listed = false;

    if (str_get_size(path) > 0) {
        char *const data = char_new_3(str_get_data(path), str_get_size(path));

        listed = dir_list_entries_1(data, out_entries, out_count);

        char_delete(data);
    }

    trace_log_pop();

    return listed;
}

bool dir_list_entries_3(String const *const path, DirEntry **const out_entries, USize *const out_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool listed = false;

    if (string_get_size(path) > 0) {
        char *const data = char_new_3(string_get_data(path), string_get_size(path));

        listed = dir_list_entries_1(data, out_entries, out_count);

        char_delete(data);
    }

    trace_log_pop();

    return listed;
}

void dir_list_entries_uninit(DirEntry *const entries, USize const count) {
    trace_log_push(LOG_METADATA);

    if (memory_empty(entries)) {
        trace_log_pop();

        return;
    }

    for (USize i = 0; i < count; i += 1) {
        if (!memory_empty(entries[i].name)) {
            char_delete(entries[i].name);
        }
    }

    memory_free(entries);

    trace_log_pop();
}

void dir_list_uninit(AL_String *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    for (USize i = 0; i < al_string_get_size(self); i += 1) {
        string_uninit(al_string_at(self, i));
    }

    if (!memory_empty(al_string_get_data(self))) {
        al_string_uninit(self);
    }

    trace_log_pop();
}

bool dir_remove_1(char const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool removed = false;

#ifdef __linux__
    removed = rmdir(path) == 0;
#elif OS_WINDOWS
    removed = RemoveDirectoryA(path) != 0;
#endif

    trace_log_pop();

    return removed;
}

bool dir_remove_2(Str const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool removed = false;

    if (str_get_size(path) > 0) {
        char *const data = char_new_3(str_get_data(path), str_get_size(path));

        removed = dir_remove_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return removed;
}

bool dir_remove_3(String const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool removed = false;

    if (string_get_size(path) > 0) {
        char *const data = char_new_3(string_get_data(path), string_get_size(path));

        removed = dir_remove_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return removed;
}

bool dir_remove_all_1(char const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    USize const path_size = char_length(path);

    bool removed = _dir_remove_all_allowed(path, path_size);

#ifdef __linux__
    struct stat info = DEFAULT_INITIALIZATION;

    removed = removed && lstat(path, &info) == 0 && S_ISDIR(info.st_mode);
#elif OS_WINDOWS
    if (removed) {
        WIN32_FIND_DATAA info = DEFAULT_INITIALIZATION;

        HANDLE const find = FindFirstFileA(path, &info);

        removed = find != INVALID_HANDLE_VALUE;

        if (removed) {
            bool const directory = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            bool const link      = (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && IsReparseTagNameSurrogate(info.dwReserved0);

            removed = directory && !link;

            FindClose(find);
        }
    }
#endif

    removed = removed && _dir_remove_all_recurse(path);

    trace_log_pop();

    return removed;
}

bool dir_remove_all_2(Str const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool removed = false;

    if (str_get_size(path) > 0) {
        char *const data = char_new_3(str_get_data(path), str_get_size(path));

        removed = dir_remove_all_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return removed;
}

bool dir_remove_all_3(String const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool removed = false;

    if (string_get_size(path) > 0) {
        char *const data = char_new_3(string_get_data(path), string_get_size(path));

        removed = dir_remove_all_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return removed;
}

bool dir_rename_1(char const *const path, char const *const path_new) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);
    error_check_null(LOG_METADATA, "path_new", (void*) path_new);

    bool const renamed = dir_exists_1(path) && rename(path, path_new) == 0;

    trace_log_pop();

    return renamed;
}

bool dir_rename_2(Str const *const path, Str const *const path_new) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);
    error_check_null(LOG_METADATA, "path_new", (void*) path_new);

    bool renamed = false;

    if (str_get_size(path) > 0 && str_get_size(path_new) > 0) {
        char *const data     = char_new_3(str_get_data(path), str_get_size(path));
        char *const data_new = char_new_3(str_get_data(path_new), str_get_size(path_new));

        renamed = dir_rename_1(data, data_new);

        char_delete(data);
        char_delete(data_new);
    }

    trace_log_pop();

    return renamed;
}

bool dir_rename_3(String const *const path, String const *const path_new) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);
    error_check_null(LOG_METADATA, "path_new", (void*) path_new);

    bool renamed = false;

    if (string_get_size(path) > 0 && string_get_size(path_new) > 0) {
        char *const data     = char_new_3(string_get_data(path), string_get_size(path));
        char *const data_new = char_new_3(string_get_data(path_new), string_get_size(path_new));

        renamed = dir_rename_1(data, data_new);

        char_delete(data);
        char_delete(data_new);
    }

    trace_log_pop();

    return renamed;
}

bool dir_set_current_1(char const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool changed = false;

#ifdef __linux__
    changed = chdir(path) == 0;
#elif OS_WINDOWS
    changed = SetCurrentDirectoryA(path) != 0;
#endif

    trace_log_pop();

    return changed;
}

bool dir_set_current_2(Str const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool changed = false;

    if (str_get_size(path) > 0) {
        char *const data = char_new_3(str_get_data(path), str_get_size(path));

        changed = dir_set_current_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return changed;
}

bool dir_set_current_3(String const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    bool changed = false;

    if (string_get_size(path) > 0) {
        char *const data = char_new_3(string_get_data(path), string_get_size(path));

        changed = dir_set_current_1(data);

        char_delete(data);
    }

    trace_log_pop();

    return changed;
}
// @audited cfw style=acb988c8d4a8 memsec=acb988c8d4a8 test=acb988c8d4a8