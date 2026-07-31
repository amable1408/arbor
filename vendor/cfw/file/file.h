/* ============================================================================
 *  File I/O Module
 *  --------------------------------------------------------------------------
 *  @file    file.h
 *  @brief   Canonical file I/O interface for reading, writing, and managing files.
 *  @author  (Your Name or Project)
 *  @date    2025-06-15
 *  @license MIT (see LICENSE file)
 *
 *  This module provides a canonical, cross-platform interface for file operations,
 *  including opening, reading, writing, and querying files. It supports multiple
 *  string types and blocking/non-blocking open modes.
 *
 *  Features:
 *    - Cross-platform support (Linux, Windows)
 *    - Multiple string types (char*, Str, String)
 *    - File existence and size queries
 *    - Blocking and wait-based file open
 *    - Read/write helpers for buffers and string types
 *
 *  Usage:
 *    1. Open a file with file_open_1/2/3 or file_open_wait_1/2/3
 *    2. Read or write using the provided helpers
 *    3. Close the file with file_close
 *
 *  Thread Safety:
 *    - File operations are not thread-safe unless the underlying FILE* is not shared.
 *    - User must ensure thread safety for shared file handles.
 *
 *  Error Handling:
 *    - All API functions perform null and value checks; see return values and error macros.
 *    - Functions returning bool indicate success (true) or failure (false).
 * ============================================================================
 */
#ifndef FILE_H
#define FILE_H

// -----------------------------------------------------------------------------
//  Includes
// -----------------------------------------------------------------------------
#ifdef __linux__
#include <sys/stat.h>
#include <unistd.h>
#elif _WIN32
#include <io.h>
#include <platform/windows/windows.h>
#include <shlwapi.h>
#endif
#include <container/string/string.h>

// -----------------------------------------------------------------------------
//  Typedefs and Enums
// -----------------------------------------------------------------------------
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

// -----------------------------------------------------------------------------
//  Core File API
// -----------------------------------------------------------------------------
/**
 * @brief Seek to a position in the file.
 * @param self      Pointer to file handle.
 * @param index     Offset to seek to.
 * @param position  Reference position (see File_Position).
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
 * @brief Get file size in bytes.
 * @param self  Pointer to file handle.
 * @return File size in bytes.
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
 * @return Pointer to opened file, or nullptr on failure.
 */
File* file_open_1(char const *const file_name, char const *const file_mode);

/**
 * @brief Open a file (Str).
 * @param file_name File name as Str*.
 * @param file_mode File mode string.
 * @return Pointer to opened file, or nullptr on failure.
 */
File* file_open_2(Str const *const file_name, char const *const file_mode);

/**
 * @brief Open a file (String).
 * @param file_name File name as String*.
 * @param file_mode File mode string.
 * @return Pointer to opened file, or nullptr on failure.
 */
File* file_open_3(String const *const file_name, char const *const file_mode);

/**
 * @brief Open a file, waiting until available (char*).
 * @param file_name File name as char*.
 * @param file_mode File mode string.
 * @param ms        Milliseconds to wait between attempts.
 * @return Pointer to opened file, or nullptr on failure.
 */
File* file_open_wait_1(char const *const file_name, char const *const file_mode, U32 const ms);

/**
 * @brief Open a file, waiting until available (Str).
 * @param file_name File name as Str*.
 * @param file_mode File mode string.
 * @param ms        Milliseconds to wait between attempts.
 * @return Pointer to opened file, or nullptr on failure.
 */
File* file_open_wait_2(Str *const file_name, char const *const file_mode, U32 const ms);

/**
 * @brief Open a file, waiting until available (String).
 * @param file_name File name as String*.
 * @param file_mode File mode string.
 * @param ms        Milliseconds to wait between attempts.
 * @return Pointer to opened file, or nullptr on failure.
 */
File* file_open_wait_3(String *const file_name, char const *const file_mode, U32 const ms);

/**
 * @brief Read from file into buffer.
 * @param self       Pointer to file handle.
 * @param data       Buffer to read into.
 * @param data_size  Size of each element.
 * @param Data_count Number of elements to read.
 * @return Number of elements read.
 */
USize file_read_1(File *const self, void *const data, USize const data_size, USize const Data_count);

/**
 * @brief Read from file into Str buffer.
 * @param self          Pointer to file handle.
 * @param data          Str buffer to read into.
 * @param Data_count    Number of characters to read.
 */
void file_read_2(File *const self, Str *const data, USize const Data_count);

/**
 * @brief Read from file into String buffer (entire capacity).
 * @param self   Pointer to file handle.
 * @param data   String buffer to read into.
 */
void file_read_3(File *const self, String *const data);

/**
 * @brief Read from file into String buffer (up to Data_count).
 * @param self       Pointer to file handle.
 * @param data       String buffer to read into.
 * @param Data_count Number of characters to read.
 */
void file_read_4(File *const self, String *const data, USize const Data_count);

char* file_read_to_char(char const *const file_name);
Str file_read_to_str(char const *const file_name);
String file_read_to_string(char const *const file_name);

String file_align_read_to_string(char const *const file_name, U16 const padding);

char* file_read_to_char_wait(char const *const file_name, U32 const ms);
Str file_read_to_str_wait(char const *const file_name, U32 const ms);
String file_read_to_string_wait(char const *const file_name, U32 const ms);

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
 * @param data       Buffer to write from.
 * @param data_size  Size of each element.
 * @param Data_count Number of elements to write.
 */
void file_write_1(File *const self, void *const data, USize const data_size, USize const Data_count);

/**
 * @brief Write from Str buffer to file (entire size).
 * @param self   Pointer to file handle.
 * @param data   Str buffer to write from.
 */
void file_write_2(File *const self, Str *const data);

/**
 * @brief Write from Str buffer to file (up to Data_count).
 * @param self       Pointer to file handle.
 * @param data       Str buffer to write from.
 * @param Data_count Number of characters to write.
 */
void file_write_3(File *const self, Str *const data, USize const Data_count);

/**
 * @brief Write from String buffer to file (entire size).
 * @param self   Pointer to file handle.
 * @param data   String buffer to write from.
 */
void file_write_4(File *const self, String *const data);

/**
 * @brief Write from String buffer to file (up to Data_count).
 * @param self       Pointer to file handle.
 * @param data       String buffer to write from.
 * @param Data_count Number of characters to write.
 */
void file_write_5(File *const self, String *const data, USize const Data_count);

#endif // FILE_H
// @audited cfw style=61b52d5f08a9 memsec=b2ac8ff8d6ff test=61b52d5f08a9