#include <file/file.h>

/*
 * Whether an open handle is a regular file.
 *
 * glibc's fopen SUCCEEDS on a directory. file_get_size then seeks to the end of
 * it and ftell reports LONG_MAX, so the readers below would ask the allocator
 * for 2^63 bytes and die there - a config path pointing at a folder became a
 * silent process death on Linux, while the same path merely failed to open on
 * Windows. Dropping the old file_exists_1 pre-check was right (it was racy), but
 * it also removed the only S_ISREG filter, so the test belongs here instead.
 */
static bool _file_is_regular(File *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    bool regular = true;

    #ifdef __linux__
    struct stat info = DEFAULT_INITIALIZATION;

    regular = fstat(fileno(self), &info) == 0 && S_ISREG(info.st_mode);
    #endif
    // Windows needs no test: its fopen already refuses a directory, so a handle
    // in hand is a real file.

    trace_log_pop();

    return regular;
}

static String _file_align_read_to(File *const self, USize const padding) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "padding", padding);

    // Same contract as the plain readers: an unopenable path, a directory, and a
    // file with nothing in it all report rather than end the process. This was
    // the one reader not collapsed onto the shared helpers, and it was the one
    // that still aborted - file_read_4 rejects a zero count one frame lower.
    USize file_size = memory_empty((void*) self) || !_file_is_regular(self) ? 0 : file_get_size(self);

    /* Over the cap is refused as if the file were empty, so this reader keeps the
     * same no-abort promise as the other two (string_init_2 below allocates
     * through the aborting memory_alloc). */
    if (file_size > FILE_READ_BYTES_MAX) {
        log_message_1(LOG_LEVEL_WARN, "file: refusing to read %llu bytes, over the FILE_READ_BYTES_MAX limit\n", (unsigned long long) file_size);

        file_size = 0;
    }

    if (file_size == 0) {
        // Still a padded, zeroed buffer rather than an empty String: the whole
        // promise of this reader is that a vector load past the content is in
        // bounds, and a caller scanning an empty document still issues one.
        String empty_buffer = string_init_2(padding * 2);

        memory_set(string_get_data(&empty_buffer), padding * 2, 0);

        trace_log_pop();

        return empty_buffer;
    }

    // Rounded up to a padding multiple AND given one more whole block. The
    // round-up alone is not enough for the caller this exists for: a SIMD
    // scanner that starts at a header offset runs its last load up to
    // file_size + padding, and a file whose size is already a multiple of the
    // padding would get only a single spare byte. The extra block is what makes
    // "read one vector past the last byte" safe by construction.
    USize const file_buffer_size = file_size + (padding - (file_size % padding)) + padding;

    String file_buffer = string_init_2(file_buffer_size);

    // Not file_read_3: its count is the capacity, and asking for the padding
    // back from the file is how the size ends up wrong on a short read.
    file_read_4(self, &file_buffer, file_size);

    // The slack is zeroed rather than left as whatever the allocator held, so a
    // vector load past the content sees delimiters that are not there instead
    // of stale bytes that may look like one.
    memory_set(string_get_data(&file_buffer) + string_get_size(&file_buffer), file_buffer_size - string_get_size(&file_buffer), 0);

    trace_log_pop();

    return file_buffer;
}

/*
 * Close a handle only if there is one.
 *
 * file_close treats a null handle as a programming error and ends the process.
 * The by-path readers now accept that an open can simply fail, so they need a
 * close that accepts it too.
 */
static void _file_close_try(File **const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (!memory_empty((void*) *self)) {
        file_close(self);
    }

    trace_log_pop();
}

static String _file_read_to(File *const self) {
    trace_log_push(LOG_METADATA);

    // A handle that could not be opened, a handle that is not a regular file,
    // and a file with nothing in it all read as an empty String rather than
    // ending the process. Callers detect failure by testing the returned size,
    // and that test only becomes reachable because of these guards.
    if (memory_empty((void*) self) || !_file_is_regular(self)) {
        trace_log_pop();

        return string_init_1();
    }

    USize const file_size = file_get_size(self);

    // string_init_2 rejects a zero capacity, and there is nothing to read.
    if (file_size == 0) {
        trace_log_pop();

        return string_init_1();
    }

    /* Refused like an unreadable file, and for the same reason the raw reader
     * refuses it: string_init_2 allocates through memory_alloc, which aborts
     * instead of failing, so an outsized file would end the process rather than
     * report. This reader is the one with real callers, so the cap has to live
     * here too - not only in _file_read_to_raw. */
    if (file_size > FILE_READ_BYTES_MAX) {
        log_message_1(LOG_LEVEL_WARN, "file: refusing to read %llu bytes, over the FILE_READ_BYTES_MAX limit\n", (unsigned long long) file_size);

        trace_log_pop();

        return string_init_1();
    }

    // One byte past the content, so the buffer is a valid C string. Callers
    // hand string_get_data straight to strlen-based APIs, and a read that
    // filled the allocation exactly would leave them running off the end.
    String file_buffer = string_init_2(file_size + CHAR_END_CHARACTER);

    // file_read_4 rather than file_read_3: the latter reads the capacity, which
    // is one byte more than the file holds.
    file_read_4(self, &file_buffer, file_size);

    // Unconditional on purpose (see the style guide's terminator rule): a
    // text-mode fread compacts CRLF in place and leaves stale bytes past the count
    // it reports, so this slot is dirty despite the always-zeroed allocation.
    // The count actually read - not file_size - is where the content ends.
    string_get_data(&file_buffer)[string_get_size(&file_buffer)] = '\0';

    trace_log_pop();

    return file_buffer;
}

/*
 * A whole file as an owned, NUL-terminated raw buffer.
 *
 * Returns a buffer the caller frees whether or not the file could be opened, so
 * that a failed read is reported by an empty string rather than by a null the
 * caller has no reason to expect.
 */
static char* _file_read_to_raw(File *const self) {
    trace_log_push(LOG_METADATA);

    USize file_size = memory_empty((void*) self) || !_file_is_regular(self) ? 0 : file_get_size(self);

    /* This function's whole contract is that a read it cannot perform is reported
     * as an empty buffer, never as a crash - but memory_alloc aborts when malloc
     * fails, so sizing it straight from the file made that promise false for any
     * file larger than free memory. Refuse the outsized file the same way a
     * missing one is refused, and take the allocation non-abortively. */
    if (file_size > FILE_READ_BYTES_MAX) {
        log_message_1(LOG_LEVEL_WARN, "file: refusing to read %llu bytes, over the FILE_READ_BYTES_MAX limit\n", (unsigned long long) file_size);

        file_size = 0;
    }

    char *file_buffer = (char*) memory_try_alloc(file_size + CHAR_END_CHARACTER);

    /* Out of memory for the content still owes the caller the empty buffer this
     * function promises - callers are documented never to receive null - so fall
     * back to the terminator alone. That one is taken with memory_alloc on
     * purpose: a process that cannot spare a single byte is beyond anything this
     * function could report, and aborting there matches the framework's policy. */
    if (memory_empty(file_buffer)) {
        log_message_1(LOG_LEVEL_WARN, "file: not enough memory to read %llu bytes\n", (unsigned long long) file_size);

        file_size   = 0;
        file_buffer = (char*) memory_alloc(CHAR_END_CHARACTER);
    }

    // file_read_1 rejects a zero count, and an empty file has nothing to put in
    // the buffer anyway - the terminator below is then the whole content.
    USize const read_size = file_size > 0 ? file_read_1(self, (void*) file_buffer, sizeof(Byte), file_size) : 0;

    // Unconditional on purpose (see the style guide's terminator rule): a
    // text-mode fread compacts CRLF in place and leaves stale bytes past the count
    // it reports, so this slot is dirty despite the always-zeroed allocation.
    file_buffer[read_size] = '\0';

    trace_log_pop();

    return file_buffer;
}

/*
 * A whole file as a Str.
 */
static Str _file_read_to_str(File *const self) {
    trace_log_push(LOG_METADATA);

    String file_buffer = _file_read_to(self);

    // An empty read has to release the String here: there is no buffer to hand
    // over, and the zero-size Str carries nothing that could free it.
    if (string_get_size(&file_buffer) == 0) {
        string_uninit(&file_buffer);

        trace_log_pop();

        return str_init_1();
    }

    /* ADOPT the String's buffer rather than viewing it. str_init_3 builds a VIEW
     * (str.h's documented contract), so every call used to strand the whole file:
     * the local String went out of scope still owning the block and the Str never
     * released it. The claim is transferred explicitly - the Str becomes the owner
     * and the String's own claim is cleared, so exactly one object frees it. Both
     * are heap-allocated through the same allocator, so the release pairs. */
    Str file_str = str_init_3(string_get_data(&file_buffer), string_get_size(&file_buffer));

    file_str.owned    = true;
    file_buffer.owned = false;

    trace_log_pop();

    return file_str;
}

String file_align_read_to_string(char const *const file_name, U16 const padding) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_try_1(file_name, "r");

    String const file_buffer = _file_align_read_to(file, padding);

    _file_close_try(&file);

    trace_log_pop();

    return (String) file_buffer;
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
    // Was `exists = true;` unconditionally, which reported every path as present
    // - including paths that are not. Every caller guarding a read with this
    // function was therefore unguarded on Linux.
    struct stat info = DEFAULT_INITIALIZATION;

    exists = stat(file_name, &info) == 0 && S_ISREG(info.st_mode);
    #elif defined(_WIN32)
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

    return (char*) (!memory_empty((void*) dot) ? dot : "");
}

bool file_flush(File *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* fflush is otherwise unreachable in-framework: callers that must know the
     * bytes reached the OS (an upload endpoint answering 200) had to rely on
     * fclose, which reports nothing. */
    bool const flushed = fflush(self) == 0;

    trace_log_pop();

    return flushed;
}

USize file_get_size(File *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize file_size = 0;
#ifdef __linux__
    /* fstat by HANDLE, not fseek/ftell: the seek pair moved the stream position
     * (rewinding it to 0), so file_at's bound check silently reset the very
     * position it was about to seek from, and a stat-less error turned ftell's
     * -1 into a huge USize. This also removes the platform caveat the whole-file
     * readers used to document. */
    struct stat file_status = DEFAULT_INITIALIZATION;

    /* The magnitude check runs BEFORE the narrowing cast: on a 32-bit target
     * off_t outranges USize, and a >4 GiB file would otherwise wrap to a small
     * size that sails through FILE_READ_BYTES_MAX. */
    if (fstat(fileno(self), &file_status) == 0 && file_status.st_size > 0 && (U64) file_status.st_size <= (U64) USIZE_MAX) {
        file_size = (USize) file_status.st_size;
    }
#elif defined(_WIN32)
    HANDLE _handle = (HANDLE) _get_osfhandle(fileno(self));

    // Into a LARGE_INTEGER and then assigned, never straight into file_size:
    // GetFileSizeEx always writes 8 bytes, so casting a USize to
    // PLARGE_INTEGER overwrites 4 bytes of stack past it on a 32-bit target.
    LARGE_INTEGER _file_size = DEFAULT_INITIALIZATION;

    if (GetFileSizeEx(_handle, &_file_size)) {
        file_size = (USize) _file_size.QuadPart;
    }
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

    File *file = file_open_try_1(file_name, file_mode);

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

File* file_open_try_1(char const *const file_name, char const *const file_mode) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);
    error_check_null(LOG_METADATA, "file_mode", (void*) file_mode);

    // No error_check_null on the result: a path that is not there is an ordinary
    // outcome to report, not a programming error to abort on. This is what makes
    // the difference race-free - testing file_exists_1 first would leave a window
    // in which the file is deleted between the test and the open.
    // CONTRACT (file.h): nothing may run between a failed fopen and the return
    // that could overwrite errno / GetLastError - callers classify the failure
    // from that state.
    File *file = fopen(file_name, file_mode);

    trace_log_pop();

    return file;
}

File* file_open_try_2(Str const *const file_name, char const *const file_mode) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_try_1(str_get_data(file_name), file_mode);

    trace_log_pop();

    return file;
}

File* file_open_try_3(String const *const file_name, char const *const file_mode) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_try_1(string_get_data(file_name), file_mode);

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

        if (memory_empty((void*) file)) {
            attempts += 1;

            if (attempts >= 5) {
                break;
            }
            #ifdef __linux__
            // usleep, not sleep: the parameter is documented in milliseconds and
            // sleep takes SECONDS, so every caller waited a thousand times too
            // long - a 30 ms retry became half a minute.
            usleep((useconds_t) ms * 1000);
            #elif defined(_WIN32)
            Sleep(ms);
            #endif
        }
    } while (memory_empty((void*) file));

    trace_log_pop();

    return file;
}

File* file_open_wait_2(Str const *const file_name, char const *const file_mode, U32 const ms) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_wait_1(str_get_data(file_name), file_mode, ms);

    trace_log_pop();

    return file;
}

File* file_open_wait_3(String const *const file_name, char const *const file_mode, U32 const ms) {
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

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Bounded by the Str's own space: the count is caller-supplied and fread
     * honours it literally, so an oversized count wrote past the allocation and
     * str_set_size then recorded a size the buffer never had. */
    USize const usable = str_get_size(data);
    USize const bounded = data_count > usable ? usable : data_count;

    /* Zero the size rather than leaving the PRIOR read's count standing: the
     * caller's idiom is "read, then test the size", so a stale value reports old
     * bytes as freshly read. */
    if (bounded == 0) {
        str_set_size(data, 0);

        trace_log_pop();

        return;
    }

    str_set_size(data, file_read_1(self, str_get_data(data), sizeof(char), bounded));

    trace_log_pop();
}

void file_read_3(File *const self, String *const data) {
    trace_log_push(LOG_METADATA);

    file_read_4(self, data, string_get_capacity(data));

    trace_log_pop();
}

void file_read_4(File *const self, String *const data, USize const data_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Bounded by the String's capacity LESS the terminator slot: the count is
     * caller-supplied and fread honours it literally, so an oversized count wrote
     * past the allocation and string_set_size then recorded size > capacity. The
     * reserved byte keeps string_get_data usable as a C string, which is the
     * invariant every whole-file reader in this module relies on. */
    USize const capacity = string_get_capacity(data);
    USize const usable = capacity > CHAR_END_CHARACTER ? capacity - CHAR_END_CHARACTER : 0;
    USize const bounded = data_count > usable ? usable : data_count;

    /* Zero the size rather than leaving the PRIOR read's count standing (see
     * file_read_2). */
    if (bounded == 0) {
        string_set_size(data, 0);

        trace_log_pop();

        return;
    }

    string_set_size(data, file_read_1(self, string_get_data(data), sizeof(char), bounded));

    trace_log_pop();
}

char* file_read_all_1(File *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    char *const file_buffer = _file_read_to_raw(self);

    trace_log_pop();

    return file_buffer;
}

Str file_read_all_2(File *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    Str const file_buffer = _file_read_to_str(self);

    trace_log_pop();

    return file_buffer;
}

String file_read_all_3(File *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    String const file_buffer = _file_read_to(self);

    trace_log_pop();

    return file_buffer;
}

char* file_read_to_char(char const *const file_name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_try_1(file_name, "r");

    char *const file_buffer = _file_read_to_raw(file);

    _file_close_try(&file);

    trace_log_pop();

    return file_buffer;
}

Str file_read_to_str(char const *const file_name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_try_1(file_name, "r");

    Str const file_buffer = _file_read_to_str(file);

    _file_close_try(&file);

    trace_log_pop();

    return file_buffer;
}

String file_read_to_string(char const *const file_name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_try_1(file_name, "r");

    String const file_buffer = _file_read_to(file);

    _file_close_try(&file);

    trace_log_pop();

    return file_buffer;
}

char* file_read_to_char_wait(char const *const file_name, U32 const ms) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_wait_1(file_name, "r", ms);

    char *const file_buffer = _file_read_to_raw(file);

    _file_close_try(&file);

    trace_log_pop();

    return file_buffer;
}

Str file_read_to_str_wait(char const *const file_name, U32 const ms) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_wait_1(file_name, "r", ms);

    Str const file_buffer = _file_read_to_str(file);

    _file_close_try(&file);

    trace_log_pop();

    return file_buffer;
}

String file_read_to_string_wait(char const *const file_name, U32 const ms) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "file_name", (void*) file_name);

    File *file = file_open_wait_1(file_name, "r", ms);

    String const file_buffer = _file_read_to(file);

    _file_close_try(&file);

    trace_log_pop();

    return file_buffer;
}

bool file_regular(File *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    bool const regular = _file_is_regular(self);

    trace_log_pop();

    return regular;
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

USize file_write_1(File *const self, void const *const data, USize const data_size, USize const data_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    /* Writing an EMPTY buffer is a legal no-op (an empty Str/String forwards a
     * zero count), not caller error. This return sits ABOVE the buffer check on
     * purpose: the canonical empty container carries data == nullptr, so a null
     * check placed first would abort on exactly the case this guard exists for -
     * the fallback would be dead. A null buffer with a NON-zero count is still a
     * programming error and still aborts below. */
    if (data_count == 0) {
        trace_log_pop();

        return 0;
    }

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* fwrite's count is RETURNED, not discarded: a short write (disk full, quota,
     * a closed pipe) used to be indistinguishable from success, which is how an
     * upload endpoint reports a truncated file as saved. */
    USize const written = fwrite(data, data_size, data_count, self);

    trace_log_pop();

    return written;
}

USize file_write_2(File *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    USize const written = file_write_3(self, data, str_get_size(data));

    trace_log_pop();

    return written;
}

USize file_write_3(File *const self, Str const *const data, USize const data_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty container writes nothing and returns 0 (see file_write_1). */
    USize const written = file_write_1(self, str_get_data(data), sizeof(char), data_count);

    trace_log_pop();

    return written;
}

USize file_write_4(File *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    USize const written = file_write_5(self, data, string_get_size(data));

    trace_log_pop();

    return written;
}

USize file_write_5(File *const self, String const *const data, USize const data_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty container writes nothing and returns 0 (see file_write_1). */
    USize const written = file_write_1(self, string_get_data(data), sizeof(char), data_count);

    trace_log_pop();

    return written;
}