#include <file/file.h>

static String _file_align_read_to(File *const self, USize const padding) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize const file_size = file_get_size(self);

    USize const file_buffer_size = file_size + (padding - (file_size % padding));

    String file_buffer = string_init_2(file_buffer_size);

    file_read_3(self, &file_buffer);

    trace_log_pop();

    return file_buffer;
}

static String _file_read_to(File *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize const file_size = file_get_size(self);

    String file_buffer = string_init_2(file_size);

    file_read_3(self, &file_buffer);

    trace_log_pop();

    return file_buffer;
}

void file_at(File *const self, USize const index, File_Position const position) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
#ifdef ERROR_CHECK_ENABLED
    USize const file_size = file_get_size(self);
    
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "file_size", file_size, "index > file_size", index > file_size);
#endif
    /* 64-bit seek: fseek's long offset truncates 'index' for files over 2 GiB. */
#ifdef _WIN32
    _fseeki64(self, (long long) index, position);
#else
    fseeko(self, (off_t) index, position);
#endif

    trace_log_pop();
}

char* file_basename_1(char const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    char const *result = path;

    for (char const *scan = path; *scan != '\0'; scan += 1) {
        if (*scan == '/' || *scan == '\\') {
            result = scan + 1;
        }
    }

    trace_log_pop();

    return (char*) result;
}

void file_close(File **const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "*self", (void*) *self);

    fclose(*self);

    *self = nullptr;

    trace_log_pop();
}

bool file_empty(File *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return file_get_size(self) == 0;
}

bool file_exists_1(char const *const file_name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    bool exists = false;

    #ifdef __linux__
    exists = true;
    #elif _WIN32
    DWORD dwAttrib = GetFileAttributes((LPCSTR) file_name);

    exists = (dwAttrib != INVALID_FILE_ATTRIBUTES && !(dwAttrib & FILE_ATTRIBUTE_DIRECTORY));
    #endif

    trace_log_pop();

    return exists;
}

bool file_exists_2(Str const *const file_name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    char *const data = char_new_3(str_get_data(file_name), str_get_size(file_name));

    bool exists = file_exists_1(data);

    char_delete(data);

    trace_log_pop();

    return exists;
}

bool file_exists_3(String const *const file_name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    char *const data = char_new_3(string_get_data(file_name), string_get_size(file_name));

    bool exists = file_exists_1(data);

    char_delete(data);

    trace_log_pop();

    return exists;
}

char* file_extension_1(char const *const path) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "path", (void*) path);

    char const *const base = file_basename_1(path);
    char const *dot        = nullptr;

    for (USize i = 0; base[i] != '\0'; i += 1) {
        if (base[i] == '.' && i != 0) {
            dot = &base[i + 1];
        }
    }

    trace_log_pop();

    return (char*) (dot != nullptr ? dot : "");
}

USize file_get_size(File *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize file_size = 0;
#ifdef __linux__
    fseek(self, 0, SEEK_END);

    file_size = ftell(self);
    
    rewind(self);

#elif _WIN32
    HANDLE _handle = (HANDLE) _get_osfhandle(fileno(self));
    
    GetFileSizeEx(_handle, (PLARGE_INTEGER) &file_size);
#endif

    trace_log_pop();

    return file_size;
}

bool file_modified_1(char const *const file_name, I64 *const out) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);
    error_check_null(LOG_METADATA, "out", (void*) out);

    bool success = false;
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA data = DEFAULT_INITIALIZATION;

    if (GetFileAttributesExA((LPCSTR) file_name, GetFileExInfoStandard, &data)) {
        ULARGE_INTEGER ticks = DEFAULT_INITIALIZATION;

        ticks.LowPart  = data.ftLastWriteTime.dwLowDateTime;
        ticks.HighPart = data.ftLastWriteTime.dwHighDateTime;

        // FILETIME counts 100ns ticks since 1601-01-01; 116444736000000000 of them reach the Unix epoch.
        ULONGLONG const epoch_ticks = 116444736000000000ULL;

        *out = ticks.QuadPart < epoch_ticks ? -(I64) ((epoch_ticks - ticks.QuadPart) / 10000000ULL) : (I64) ((ticks.QuadPart - epoch_ticks) / 10000000ULL);
        success = true;
    }
#else
    struct stat status = DEFAULT_INITIALIZATION;

    if (stat(file_name, &status) == 0) {
        *out = (I64) status.st_mtime;
        success = true;
    }
#endif

    trace_log_pop();

    return success;
}

bool file_modified_2(Str const *const file_name, I64 *const out) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);
    error_check_null(LOG_METADATA, "out", (void*) out);

    if (str_get_size(file_name) == 0) {
        trace_log_pop();

        return false;
    }

    char *const data = char_new_3(str_get_data(file_name), str_get_size(file_name));

    bool const success = file_modified_1(data, out);

    char_delete(data);

    trace_log_pop();

    return success;
}

bool file_modified_3(String const *const file_name, I64 *const out) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);
    error_check_null(LOG_METADATA, "out", (void*) out);

    if (string_get_size(file_name) == 0) {
        trace_log_pop();

        return false;
    }

    char *const data = char_new_3(string_get_data(file_name), string_get_size(file_name));

    bool const success = file_modified_1(data, out);

    char_delete(data);

    trace_log_pop();

    return success;
}

File* file_open_1(char const *const file_name, char const *const file_mode) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);
    error_check_null(LOG_METADATA, "file_mode", (void*) file_mode);

    File *file = fopen(file_name, file_mode);

    error_check_null(LOG_METADATA, "file", (void*) file);

    trace_log_pop();

    return file;
}

File* file_open_2(Str const *const file_name, char const *const file_mode) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_1(str_get_data(file_name), file_mode);

    trace_log_pop();

    return file;
}

File* file_open_3(String const *const file_name, char const *const file_mode) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_1(string_get_data(file_name), file_mode);

    trace_log_pop();

    return file;
}

File* file_open_wait_1(char const *const file_name, char const *const file_mode, U32 const ms) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);
    error_check_null(LOG_METADATA, "file_mode", (void*) file_mode);

    File *file = nullptr;
    I32 attempts = 0;

    do {
        file = fopen(file_name, file_mode);

        if (file == nullptr) {
            attempts += 1;
            if (attempts >= 5) {
                break;
            }
            #ifdef __linux__
            sleep(ms);
            #elif _WIN32
            Sleep(ms);
            #endif
        }
    } while (file == nullptr);

    trace_log_pop();

    return file;
}

File* file_open_wait_2(Str *const file_name, char const *const file_mode, U32 const ms) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_wait_1(str_get_data(file_name), file_mode, ms);

    trace_log_pop();

    return file;
}

File* file_open_wait_3(String *const file_name, char const *const file_mode, U32 const ms) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_wait_1(string_get_data(file_name), file_mode, ms);

    trace_log_pop();

    return file;
}

USize file_read_1(File *const self, void *const data, USize const data_size, USize const data_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_non_value_uint(LOG_METADATA, "data_count", data_count);

    USize const file_size = fread(data, data_size, data_count, self);

    trace_log_pop();

    return file_size;
}

void file_read_2(File *const self, Str *const data, USize const data_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    str_set_size(data, file_read_1(self, str_get_data(data), sizeof(char), data_count));

    trace_log_pop();
}

void file_read_3(File *const self, String *const data) {
    trace_log_push(LOG_METADATA);

    file_read_4(self, data, string_get_capacity(data));

    trace_log_pop();
}

void file_read_4(File *const self, String *const data, USize const data_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    string_set_size(data, file_read_1(self, string_get_data(data), sizeof(char), data_count));

    trace_log_pop();
}

String file_align_read_to_string(char const *const file_name, U16 const padding) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_1(file_name, "r");

    String const file_buffer = _file_align_read_to(file, padding);

    file_close(&file);

    trace_log_pop();

    return (String) file_buffer;
}

char* file_read_to_char(char const *const file_name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_1(file_name, "r");

    USize const file_size = file_get_size(file);

    char *file_buffer = memory_alloc(file_size + CHAR_END_CHARACTER);
    
    file_read_1(file, (void*) file_buffer, sizeof(Byte), file_size);

    file_close(&file);

    trace_log_pop();

    return (char*) file_buffer;
}

Str file_read_to_str(char const *const file_name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_1(file_name, "r");

    String const temp = _file_read_to(file);

    file_close(&file);

    trace_log_pop();

    return str_init_3(string_get_data(&temp), string_get_size(&temp));
}

String file_read_to_string(char const *const file_name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_1(file_name, "r");

    String const file_buffer = _file_read_to(file);

    file_close(&file);

    trace_log_pop();

    return (String) file_buffer;
}

char* file_read_to_char_wait(char const *const file_name, U32 const ms) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_wait_1(file_name, "r", ms);

    USize const file_size = file_get_size(file);

    char *file_buffer = memory_alloc(file_size + CHAR_END_CHARACTER);
    
    file_read_1(file, (void*) file_buffer, sizeof(Byte), file_size);

    file_close(&file);

    trace_log_pop();

    return (char*) file_buffer;
}

Str file_read_to_str_wait(char const *const file_name, U32 const ms) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_wait_1(file_name, "r", ms);

    String const temp = _file_read_to(file);

    file_close(&file);

    trace_log_pop();

    return str_init_3(string_get_data(&temp), string_get_size(&temp));
}

String file_read_to_string_wait(char const *const file_name, U32 const ms) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_wait_1(file_name, "r", ms);

    String const file_buffer = _file_read_to(file);

    file_close(&file);

    trace_log_pop();

    return (String) file_buffer;
}

bool file_size_1(char const *const file_name, USize *const out) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);
    error_check_null(LOG_METADATA, "out", (void*) out);

    bool success = false;
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA data = DEFAULT_INITIALIZATION;

    if (GetFileAttributesExA((LPCSTR) file_name, GetFileExInfoStandard, &data)) {
        *out = ((USize) data.nFileSizeHigh << 32) | (USize) data.nFileSizeLow;
        success = true;
    }
#else
    struct stat status = DEFAULT_INITIALIZATION;

    if (stat(file_name, &status) == 0) {
        *out = (USize) status.st_size;
        success = true;
    }
#endif

    trace_log_pop();

    return success;
}

bool file_size_2(Str const *const file_name, USize *const out) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);
    error_check_null(LOG_METADATA, "out", (void*) out);

    if (str_get_size(file_name) == 0) {
        trace_log_pop();

        return false;
    }

    char *const data = char_new_3(str_get_data(file_name), str_get_size(file_name));

    bool const success = file_size_1(data, out);

    char_delete(data);

    trace_log_pop();

    return success;
}

bool file_size_3(String const *const file_name, USize *const out) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);
    error_check_null(LOG_METADATA, "out", (void*) out);

    if (string_get_size(file_name) == 0) {
        trace_log_pop();

        return false;
    }

    char *const data = char_new_3(string_get_data(file_name), string_get_size(file_name));

    bool const success = file_size_1(data, out);

    char_delete(data);

    trace_log_pop();

    return success;
}

void file_write_1(File *const self, void *const data, USize const data_size, USize const data_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_non_value_uint(LOG_METADATA, "data_count", data_count);
    
    fwrite(data, data_size, data_count, self);

    trace_log_pop();
}

void file_write_2(File *const self, Str *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    file_write_3(self, data, str_get_size(data));

    trace_log_pop();
}

void file_write_3(File *const self, Str *const data, USize const data_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_count", data_count);

    file_write_1(self, str_get_data(data), sizeof(char), data_count);

    trace_log_pop();
}

void file_write_4(File *const self, String *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    file_write_5(self, data, string_get_size(data));

    trace_log_pop();
}

void file_write_5(File *const self, String *const data, USize const data_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_count", data_count);

    file_write_1(self, string_get_data(data), sizeof(char), data_count);

    trace_log_pop();
}
// @audited cfw style=8bce8a210a1c memsec=9fd2202cec55 test=8bce8a210a1c