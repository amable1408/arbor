/*
 * file.h - Canonical file I/O interface for reading, writing, and managing files
 *
 * Features:
 *   - Cross-platform support (Linux, Windows)
 *   - Multiple string types (char*, Str, String)
 *   - File existence, size, and last-modified queries
 *   - Blocking file open (file_open_*), a non-aborting file_open_try_* family,
 *     and a retrying file_open_wait_* family
 *   - Read/write helpers for buffers and string types; the READ helpers clamp
 *     their count to the destination's own space (the write helpers honour the
 *     count they are given)
 *   - Whole-file readers: by path (file_read_to_*) and from an open handle
 *     (file_read_all_1/_2/_3), a padding-aligned variant for SIMD scanning
 *     (file_align_read_to_string), and the file_regular directory guard
 *
 * Usage Examples:
 *   @code
 *   File *file = file_open_try_1("data.txt", "r");
 *
 *   if (file != nullptr) {
 *       char *const contents = file_read_all_1(file);
 *
 *       file_close(&file);
 *       memory_free(contents);
 *   }
 *   @endcode
 *
 * Error Handling:
 *   - file_open_1/2/3 abort (through error_check_null) when the path cannot be
 *     opened; file_open_try_1/2/3 return nullptr instead and preserve the OS
 *     error state (errno / GetLastError) for the caller to classify.
 *   - The whole-file readers (file_read_to_*, file_read_all_*) never abort on a
 *     missing, empty, or over-FILE_READ_BYTES_MAX file - they report an empty
 *     result and log a warning instead.
 *
 * Thread Safety:
 *   - Not thread-safe unless the underlying FILE* is not shared between threads.
 *
 * Memory Management:
 *   - char* results from the whole-file readers are owned by the caller and
 *     freed with memory_free; Str/String results own their buffer and are
 *     released with str_uninit/string_uninit.
 *   - File* handles are owned by the caller and closed with file_close.
 *
 * Performance Characteristics:
 *   - Reads and writes go through buffered stdio (fread/fwrite); no additional
 *     internal buffering.
 *   - file_get_size answers by handle (fstat / GetFileSizeEx) without moving
 *     the stream position.
 *
 * Dependencies:
 *   - container/string (Str, String)
 *   - sys/stat.h, unistd.h (Linux) or platform/windows/windows.h, io.h,
 *     shlwapi.h (Windows)
 *
 * See file.c for implementation details.
 */
#ifndef FILE_H
#define FILE_H

/*==============================================================================
 * MARK: - Includes
 *============================================================================*/
#ifdef __linux__
#include <sys/stat.h>
#include <unistd.h>
#elif defined(_WIN32)
// The shim comes first by contract, ahead of alphabetical order: everything
// else here is an extras-after header (see platform/windows/windows.h).
#include <platform/windows/windows.h>
#include <io.h>
#include <shlwapi.h>
#endif
#include <container/string/string.h>

/*==============================================================================
 * MARK: - Macros and Constants
 *============================================================================*/
/**
 * @note TEXT MODE: the by-path readers open with "r", so on Windows a CRLF pair
 *       is collapsed to LF and a 0x1A byte ends the read. Callers that need the
 *       bytes verbatim (binary payloads, SIMD scanners) must open the handle
 *       themselves with "rb" and use the handle-taking readers.
 *
 * @def FILE_OPEN_WAIT_ATTEMPTS_MAX
 * @brief Number of open attempts the file_open_wait_* family makes before it
 *        gives up and returns nullptr. The wait is BOUNDED, not indefinite:
 *        the total blocking time is at most (FILE_OPEN_WAIT_ATTEMPTS_MAX - 1)
 *        multiplied by the caller's `ms` interval.
 */
#define FILE_OPEN_WAIT_ATTEMPTS_MAX 5

/**
 * @def FILE_READ_BYTES_MAX
 * @brief Largest file the whole-file readers will pull into memory (256 MiB).
 *
 *        These readers promise to report a failure as an empty buffer rather
 *        than to crash, but the allocation behind them aborts the process when
 *        it cannot be satisfied - so a file bigger than free memory would have
 *        broken that promise. A file over this size is refused exactly like an
 *        unreadable one: an empty buffer plus one logged warning. Stream a file
 *        this large instead of reading it whole.
 */
#define FILE_READ_BYTES_MAX ((USize) 256 * 1024 * 1024)

/*==============================================================================
 * MARK: - Typedefs and Enums
 *============================================================================*/
/**
 * @brief File handle type (alias for FILE*).
 */
typedef FILE File;

/**
 * @brief File seek position enumeration.
 */
typedef enum {
    FILE_POSITION_BEGIN,   /**< Seek from beginning of file. */
    FILE_POSITION_CURRENT, /**< Seek from current position. */
    FILE_POSITION_END,     /**< Seek from end of file. */
} File_Position;

/*==============================================================================
 * MARK: - Core File API
 *============================================================================*/
/**
 * @brief Read a whole file by path into a buffer padded for vector reads (String).
 *
 * Same missing/empty contract as the plain readers. The difference is the
 * allocation: the capacity is rounded up to a multiple of @p padding and then
 * given one further whole block, and every byte past the content is zeroed.
 *
 * That is what makes "load one vector past the last byte" safe by construction.
 * A SIMD scanner walks ceil(bytes / width) chunks, so its final load always
 * reads past the end of the document; on an exact-fit allocation that is an
 * out-of-bounds read, harmless only until the buffer ends on a page boundary.
 * The round-up alone is not enough - a file whose size is already a multiple of
 * the padding would get a single spare byte - which is why the extra block is
 * unconditional.
 *
 * @param file_name Path to read.
 * @param padding   Vector width in bytes to align and pad to; must be non-zero.
 * @return The file's contents, reporting the true byte count as the size while
 *         the capacity carries at least @p padding zeroed bytes beyond it, or an
 *         empty String when the file is missing or empty.
 */
String file_align_read_to_string(char const *const file_name, U16 const padding);

/**
 * @brief Seek to a position in the file.
 * @param self      Pointer to file handle.
 * @param index     Offset to seek to. UNSIGNED, so only forward offsets are
 *                  expressible - FILE_POSITION_CURRENT and FILE_POSITION_END
 *                  can therefore seek forward only, and a backward seek needs
 *                  FILE_POSITION_BEGIN with an absolute index.
 * @param position  Reference position (see File_Position).
 * @note The bound check no longer disturbs the stream: file_get_size answers by
 *       handle on both platforms, where the Linux branch used to seek and rewind
 *       (silently resetting the very position this call was about to seek from).
 */
void file_at(File *const self, USize const index, File_Position const position);

/**
 * @brief Get the final path component (basename) of a path, by pointer (char*).
 * @param path Null-terminated path, '/' or '\\' separated. Must not be nullptr.
 * @return Read-only pointer into `path` just past the last separator (the whole string
 *         when there is none). Do not free; valid only while `path` lives.
 */
char* file_basename_1(char const *const path);

/**
 * @brief Close a file and set pointer to nullptr.
 * @param self  Pointer to file handle pointer.
 */
void file_close(File **const self);

/**
 * @brief Check if file is empty.
 * @param self  Pointer to file handle.
 * @return true if file is empty, false otherwise.
 */
bool file_empty(File *const self);

/**
 * @brief Check if file exists (char*).
 * @param file_name File name as char*.
 * @return true if file exists, false otherwise.
 */
bool file_exists_1(char const *const file_name);

/**
 * @brief Check if file exists (Str).
 * @param file_name File name as Str*.
 * @return true if file exists, false otherwise.
 */
bool file_exists_2(Str const *const file_name);

/**
 * @brief Check if file exists (String).
 * @param file_name File name as String*.
 * @return true if file exists, false otherwise.
 */
bool file_exists_3(String const *const file_name);

/**
 * @brief Get a file's extension by pointer — the text after the last '.' of the final
 *        path component (char*). A leading dot (e.g. ".gitignore") is not an extension.
 * @param path Null-terminated path. Must not be nullptr.
 * @return Read-only pointer into `path` just past the basename's last '.', or an empty
 *         string when there is none. Do not free; valid only while `path` lives.
 */
char* file_extension_1(char const *const path);

/**
 * @brief Flush buffered writes to the operating system.
 * @param self  Pointer to file handle.
 * @return True when the flush succeeded. Callers that must know the bytes left
 *         the process (an endpoint answering success) should flush and check
 *         rather than rely on fclose, which reports nothing.
 */
bool file_flush(File *const self);

/**
 * @brief Get file size in bytes.
 *        Answers BY HANDLE on both platforms (fstat / GetFileSizeEx) and never
 *        moves the stream position.
 * @param self  Pointer to file handle.
 * @return File size in bytes, or 0 when the size cannot be determined.
 */
USize file_get_size(File *const self);

/**
 * @brief Get a file's last-modified time as Unix epoch seconds, by path (char*).
 * @param file_name File path as char*.
 * @param out       Receives the epoch seconds on success; untouched on failure.
 * @return true on success; false if the path is missing or unreadable.
 */
bool file_modified_1(char const *const file_name, I64 *const out);

/**
 * @brief Get a file's last-modified time as Unix epoch seconds, by path (Str).
 * @param file_name File path as Str*.
 * @param out       Receives the epoch seconds on success; untouched on failure.
 * @return true on success; false if the path is missing or unreadable.
 */
bool file_modified_2(Str const *const file_name, I64 *const out);

/**
 * @brief Get a file's last-modified time as Unix epoch seconds, by path (String).
 * @param file_name File path as String*.
 * @param out       Receives the epoch seconds on success; untouched on failure.
 * @return true on success; false if the path is missing or unreadable.
 */
bool file_modified_3(String const *const file_name, I64 *const out);

/**
 * @brief Open a file (char*).
 * @param file_name File name as char*.
 * @param file_mode File mode string (e.g., "r", "w").
 * @return Pointer to the opened file. Does NOT return on failure: the result is
 *         run through error_check_null, which under ERROR_CHECK_ENABLED ends the
 *         process. Use file_open_try_1 when a missing or unreadable path is an
 *         outcome to handle rather than a bug - testing this function's result
 *         against null is dead code.
 */
File* file_open_1(char const *const file_name, char const *const file_mode);

/**
 * @brief Open a file (Str).
 * @param file_name File name as Str*.
 * @param file_mode File mode string.
 * @return Pointer to the opened file. Does NOT return on failure: the result is
 *         run through error_check_null, which under ERROR_CHECK_ENABLED ends the
 *         process. Use file_open_try_2 when a missing or unreadable path is an
 *         outcome to handle rather than a bug - testing this function's result
 *         against null is dead code.
 */
File* file_open_2(Str const *const file_name, char const *const file_mode);

/**
 * @brief Open a file (String).
 * @param file_name File name as String*.
 * @param file_mode File mode string.
 * @return Pointer to the opened file. Does NOT return on failure: the result is
 *         run through error_check_null, which under ERROR_CHECK_ENABLED ends the
 *         process. Use file_open_try_3 when a missing or unreadable path is an
 *         outcome to handle rather than a bug - testing this function's result
 *         against null is dead code.
 */
File* file_open_3(String const *const file_name, char const *const file_mode);

/**
 * @brief Open a file, reporting failure instead of aborting (char*).
 *
 * The counterpart to file_open_1 for callers that can handle a path not being
 * there. Checking the returned pointer is the whole point of this function, and
 * unlike a file_exists_1 pre-check it carries no race: the answer comes from the
 * open itself, so nothing can delete the file in between.
 *
 * CONTRACT: on failure the thread-local OS error state (errno / GetLastError)
 * set by the failed open is preserved for the caller to classify (e.g. via
 * result_from_os) - the failure path must never run code that could overwrite
 * it. Callers such as env_load_2 rely on this.
 *
 * @param file_name File name as char*.
 * @param file_mode File mode string (e.g., "r", "w").
 * @return Pointer to the opened file, or nullptr when it could not be opened.
 */
File* file_open_try_1(char const *const file_name, char const *const file_mode);

/**
 * @brief Open a file, reporting failure instead of aborting (Str).
 *
 * Carries file_open_try_1's contract: the OS error state from a failed open is
 * preserved for the caller to classify.
 *
 * @param file_name File name as Str*.
 * @param file_mode File mode string.
 * @return Pointer to the opened file, or nullptr when it could not be opened.
 */
File* file_open_try_2(Str const *const file_name, char const *const file_mode);

/**
 * @brief Open a file, reporting failure instead of aborting (String).
 *
 * Carries file_open_try_1's contract: the OS error state from a failed open is
 * preserved for the caller to classify.
 *
 * @param file_name File name as String*.
 * @param file_mode File mode string.
 * @return Pointer to the opened file, or nullptr when it could not be opened.
 */
File* file_open_try_3(String const *const file_name, char const *const file_mode);

/**
 * @brief Open a file, retrying while it is unavailable (char*).
 *        The retry is BOUNDED at FILE_OPEN_WAIT_ATTEMPTS_MAX attempts, not
 *        indefinite - after the last one it gives up and returns nullptr.
 * @param file_name File name as char*.
 * @param file_mode File mode string.
 * @param ms        Milliseconds to wait between attempts (at most
 *                  FILE_OPEN_WAIT_ATTEMPTS_MAX - 1 waits in total).
 * @return Pointer to opened file, or nullptr when every attempt failed.
 */
File* file_open_wait_1(char const *const file_name, char const *const file_mode, U32 const ms);

/**
 * @brief Open a file, retrying while it is unavailable (Str).
 *        The retry is BOUNDED at FILE_OPEN_WAIT_ATTEMPTS_MAX attempts, not
 *        indefinite - after the last one it gives up and returns nullptr.
 * @param file_name File name as Str*.
 * @param file_mode File mode string.
 * @param ms        Milliseconds to wait between attempts (at most
 *                  FILE_OPEN_WAIT_ATTEMPTS_MAX - 1 waits in total).
 * @return Pointer to opened file, or nullptr when every attempt failed.
 */
File* file_open_wait_2(Str const *const file_name, char const *const file_mode, U32 const ms);

/**
 * @brief Open a file, retrying while it is unavailable (String).
 *        The retry is BOUNDED at FILE_OPEN_WAIT_ATTEMPTS_MAX attempts, not
 *        indefinite - after the last one it gives up and returns nullptr.
 * @param file_name File name as String*.
 * @param file_mode File mode string.
 * @param ms        Milliseconds to wait between attempts (at most
 *                  FILE_OPEN_WAIT_ATTEMPTS_MAX - 1 waits in total).
 * @return Pointer to opened file, or nullptr when every attempt failed.
 */
File* file_open_wait_3(String const *const file_name, char const *const file_mode, U32 const ms);

/**
 * @brief Read from file into buffer.
 * @param self       Pointer to file handle.
 * @param data       Buffer to read into.
 * @param data_size  Size of each element.
 * @param data_count Number of elements to read.
 * @return Number of elements read.
 */
USize file_read_1(File *const self, void *const data, USize const data_size, USize const data_count);

/**
 * @brief Read from file into Str buffer.
 *        BOUNDED by the Str's own size: a data_count larger than the buffer is
 *        clamped rather than written past the allocation.
 * @param self          Pointer to file handle.
 * @param data          Str buffer to read into. Its size on entry is the space
 *                      available; on return it is the count actually read.
 * @param data_count    Number of characters to read (clamped to the Str's size).
 */
void file_read_2(File *const self, Str *const data, USize const data_count);

/**
 * @brief Read from file into String buffer (its capacity LESS the terminator).
 *        Reads capacity - 1 bytes, not capacity: the reserved byte is what keeps
 *        string_get_data usable as a C string. Size the String with
 *        file_get_size(file) + CHAR_END_CHARACTER to read a whole file.
 * @param self   Pointer to file handle.
 * @param data   String buffer to read into. Its size is set to the count read.
 */
void file_read_3(File *const self, String *const data);

/**
 * @brief Read from file into String buffer (up to data_count).
 *        BOUNDED by the String's capacity less one byte reserved for the
 *        terminator, so string_get_data stays usable as a C string.
 * @param self       Pointer to file handle.
 * @param data       String buffer to read into. Its size is set to the count
 *                   actually read.
 * @param data_count Number of characters to read (clamped to capacity - 1).
 */
void file_read_4(File *const self, String *const data, USize const data_count);

/**
 * @brief Read the whole file from an open handle (char*).
 *
 * The receiver-based sibling of file_read_to_char: same missing/empty contract
 * and the same directory guard, but no second open by path - the handle in hand
 * is the one read, so nothing can swap the file between classifying it and
 * reading it (env_load_2 is the canonical caller). Call it on a freshly opened
 * handle: the read starts at the CURRENT position on BOTH platforms, so a
 * non-fresh handle silently yields a partial document (the reported size is the
 * bytes actually read). The position is not preserved. Earlier revisions rewound
 * on Linux only; file_get_size now answers by handle and moves nothing, so the
 * two platforms finally agree.
 *
 * @param self Open file handle.
 * @return An owned, NUL-terminated buffer the caller frees with memory_free -
 *         never null, and empty when the handle is not a regular file or the
 *         file is empty.
 */
char* file_read_all_1(File *const self);

/**
 * @brief Read the whole file from an open handle (Str).
 *
 * As file_read_all_1; see it for the contract.
 *
 * @param self Open file handle.
 * @return The file's contents as a Str owning its buffer, or an empty Str when
 *         the handle is not a regular file or the file is empty.
 */
Str file_read_all_2(File *const self);

/**
 * @brief Read the whole file from an open handle (String).
 *
 * As file_read_all_1; see it for the contract.
 *
 * @param self Open file handle.
 * @return The file's contents, NUL-terminated one byte past the reported size,
 *         or an empty String when the handle is not a regular file or the file
 *         is empty.
 */
String file_read_all_3(File *const self);

/**
 * @brief Read a whole file by path (char*).
 *
 * A MISSING file and an EMPTY file both yield an empty result rather than ending
 * the process. That is the contract callers already assumed: the universal idiom
 * is to read and then test the returned size, and before these guards existed
 * that test was unreachable - a missing path aborted inside file_open_1's
 * error_check_null, and a zero-byte file aborted inside the buffer it was being
 * read into. A sweep found twelve callers written against the assumed contract
 * rather than the real one.
 *
 * file_open_1 keeps its own aborting behaviour: it is the low-level opener and
 * its write-mode callers rely on it. These readers use file_open_try_1 instead.
 *
 * @param file_name Path to read.
 * @return An owned, NUL-terminated buffer the caller frees with memory_free -
 *         never null, and empty when the file is missing or empty.
 */
char* file_read_to_char(char const *const file_name);

/**
 * @brief Read a whole file by path (Str).
 *
 * A MISSING file and an EMPTY file both yield an empty result rather than ending
 * the process. That is the contract callers already assumed: the universal idiom
 * is to read and then test the returned size, and before these guards existed
 * that test was unreachable - a missing path aborted inside file_open_1's
 * error_check_null, and a zero-byte file aborted inside the buffer it was being
 * read into. A sweep found twelve callers written against the assumed contract
 * rather than the real one.
 *
 * @param file_name Path to read.
 * @return The file's contents as a Str owning its buffer, or an empty Str when
 *         the file is missing or empty.
 */
Str file_read_to_str(char const *const file_name);

/**
 * @brief Read a whole file by path (String).
 *
 * A MISSING file and an EMPTY file both yield an empty result rather than ending
 * the process. That is the contract callers already assumed: the universal idiom
 * is to read and then test the returned size, and before these guards existed
 * that test was unreachable - a missing path aborted inside file_open_1's
 * error_check_null, and a zero-byte file aborted inside the buffer it was being
 * read into. A sweep found twelve callers written against the assumed contract
 * rather than the real one.
 *
 * @param file_name Path to read.
 * @return The file's contents, NUL-terminated one byte past the reported size,
 *         or an empty String when the file is missing or empty.
 */
String file_read_to_string(char const *const file_name);

/**
 * @brief Read a whole file by path, retrying briefly while unavailable (char*).
 *
 * A path that NEVER APPEARS and a file that is present but EMPTY both yield an
 * empty result rather than ending the process.
 *
 * @param file_name Path to read.
 * @param ms        Milliseconds to sleep between attempts.
 * @return An owned, NUL-terminated buffer the caller frees with memory_free -
 *         never null, and empty when the file never became readable.
 */
char* file_read_to_char_wait(char const *const file_name, U32 const ms);

/**
 * @brief Read a whole file by path, retrying briefly while unavailable (Str).
 *
 * A path that NEVER APPEARS and a file that is present but EMPTY both yield an
 * empty result rather than ending the process.
 *
 * @param file_name Path to read.
 * @param ms        Milliseconds to sleep between attempts.
 * @return The file's contents as a Str owning its buffer, or an empty Str.
 */
Str file_read_to_str_wait(char const *const file_name, U32 const ms);

/**
 * @brief Read a whole file by path, retrying briefly while unavailable (String).
 *
 * A path that NEVER APPEARS and a file that is present but EMPTY both yield an
 * empty result rather than ending the process.
 *
 * @param file_name Path to read.
 * @param ms        Milliseconds to sleep between attempts.
 * @return The file's contents, NUL-terminated one byte past the reported size,
 *         or an empty String when the file never became readable.
 */
String file_read_to_string_wait(char const *const file_name, U32 const ms);

/**
 * @brief Report whether an open handle is a regular file.
 *
 * Public face of the internal directory guard: glibc's fopen SUCCEEDS on a
 * directory, and the whole-file readers then return empty - this query is how a
 * caller tells "empty file" from "not a file at all". On Windows an open handle
 * is always a regular file (fopen refuses directories), so it returns true.
 *
 * @param self Open file handle.
 * @return true when the handle refers to a regular file.
 */
bool file_regular(File *const self);

/**
 * @brief Get a file's size in bytes by path, without opening it (char*).
 * @param file_name File path as char*.
 * @param out       Receives the size on success; untouched on failure.
 * @return true on success; false if the path is missing or unreadable.
 */
bool file_size_1(char const *const file_name, USize *const out);

/**
 * @brief Get a file's size in bytes by path, without opening it (Str).
 * @param file_name File path as Str*.
 * @param out       Receives the size on success; untouched on failure.
 * @return true on success; false if the path is missing or unreadable.
 */
bool file_size_2(Str const *const file_name, USize *const out);

/**
 * @brief Get a file's size in bytes by path, without opening it (String).
 * @param file_name File path as String*.
 * @param out       Receives the size on success; untouched on failure.
 * @return true on success; false if the path is missing or unreadable.
 */
bool file_size_3(String const *const file_name, USize *const out);

/**
 * @brief Write from buffer to file.
 * @param self       Pointer to file handle.
 * @param data       Buffer to write from. Not modified.
 * @param data_size  Size of each element.
 * @param data_count Number of elements to write.
 * @return Number of ELEMENTS written. A value below data_count is a short write
 *         (disk full, quota, closed pipe) - callers that must not report a
 *         truncated file as saved have to compare it. Writing 0 elements is a
 *         legal no-op that returns 0, not an error.
 */
USize file_write_1(File *const self, void const *const data, USize const data_size, USize const data_count);

/**
 * @brief Write from Str buffer to file (entire size).
 * @param self   Pointer to file handle.
 * @param data   Str buffer to write from.
 * @return Number of characters written; below the Str's size on a short write.
 */
USize file_write_2(File *const self, Str const *const data);

/**
 * @brief Write from Str buffer to file (up to data_count).
 * @param self       Pointer to file handle.
 * @param data       Str buffer to write from.
 * @param data_count Number of characters to write.
 * @return Number of characters written; below data_count on a short write.
 */
USize file_write_3(File *const self, Str const *const data, USize const data_count);

/**
 * @brief Write from String buffer to file (entire size).
 * @param self   Pointer to file handle.
 * @param data   String buffer to write from.
 * @return Number of characters written; below the String's size on a short write.
 */
USize file_write_4(File *const self, String const *const data);

/**
 * @brief Write from String buffer to file (up to data_count).
 * @param self       Pointer to file handle.
 * @param data       String buffer to write from.
 * @param data_count Number of characters to write.
 * @return Number of characters written; below data_count on a short write.
 */
USize file_write_5(File *const self, String const *const data, USize const data_count);

#endif // FILE_H