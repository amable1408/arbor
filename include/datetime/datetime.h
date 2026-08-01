/*
 * datetime.h - Date and time utilities for the C Libraries Framework
 *
 * Features:
 *   - Datetime struct for calendar and clock values
 *   - Conversion, comparison, and formatting functions
 *   - Arena/heap allocation support for string output
 *
 * Usage Example:
 *   @code
 *   Datetime dt = datetime_init_1();
 *   char *date_str = datetime_to_date_char(&dt);
 *   @endcode
 *
 * Error Handling:
 *   All functions check for null pointers and invalid arguments. If invalid, the function returns early and logs an error.
 *
 * Thread Safety:
 *   Not thread-safe. Caller must synchronize if used from multiple threads.
 *
 * See datetime.c for implementation details.
 */

#ifndef DATETIME_H
#define DATETIME_H

// === Includes ===
#include <time.h>
#include <container/string/string.h>

// === Macros and Constants ===
#define DATETIME_MONTH_JANUARY      0
#define DATETIME_MONTH_FEBRUARY     1
#define DATETIME_MONTH_MARCH        2
#define DATETIME_MONTH_APRIL        3
#define DATETIME_MONTH_MAY          4
#define DATETIME_MONTH_JUNE         5
#define DATETIME_MONTH_JULY         6
#define DATETIME_MONTH_AUGUST       7
#define DATETIME_MONTH_SEPTEMBER    8
#define DATETIME_MONTH_OCTOBER      9
#define DATETIME_MONTH_NOVEMBER     10
#define DATETIME_MONTH_DECEMBER     11

// === Typedefs and Enums ===
typedef time_t Time;

/**
 * @brief Datetime struct for calendar and clock values.
 */
typedef struct {
    I32 seconds;   /**< Seconds [0, 59] */
    I32 minutes;   /**< Minutes [0, 59] */
    I32 hours;     /**< Hours [0, 23] */
    I32 date;      /**< Day of month [1, 31] */
    I32 month;     /**< Month [0, 11] */
    I32 year;      /**< Year (full, e.g. 2025) */
    I32 day_week;  /**< Day of week [0, 6] */
    I32 days;      /**< Days since epoch */
    I32 is_dst;    /**< Daylight Saving Time flag */
} Datetime;

// === Public API ===
#ifdef ARENA_IMPLEMENTATION
/**
 * @brief Format date as a C string (arena-allocated).
 * @param self Pointer to Datetime.
 * @param allocator Arena pointer.
 * @return Arena-allocated C string.
 */
char *const datetime_to_date_alloc_char_1(Datetime *const self, Arena *allocator);

/**
 * @brief Format date as a Str (arena-allocated).
 * @param self Pointer to Datetime.
 * @param allocator Arena pointer.
 * @return Arena-allocated Str.
 */
Str datetime_to_date_alloc_str_1(Datetime *const self, Arena *allocator);

/**
 * @brief Format date as a String (arena-allocated).
 * @param self Pointer to Datetime.
 * @param allocator Arena pointer.
 * @return Arena-allocated String.
 */
String datetime_to_date_alloc_string_1(Datetime *const self, Arena *allocator);
#endif // ARENA_IMPLEMENTATION

/**
 * @brief Compare two datetimes for full equality.
 * @param self Pointer to first Datetime.
 * @param data Pointer to second Datetime.
 * @return true if equal, false otherwise.
 */
bool datetime_compare_equal(Datetime const *const self, Datetime const *const data);

/**
 * @brief Compare two datetimes for date equality (ignores time).
 * @param self Pointer to first Datetime.
 * @param data Pointer to second Datetime.
 * @return true if dates are equal, false otherwise.
 */
bool datetime_compare_equal_date(Datetime const *const self, Datetime const *const data);

/**
 * @brief Compare two datetimes for time equality (ignores date).
 * @param self Pointer to first Datetime.
 * @param data Pointer to second Datetime.
 * @return true if times are equal, false otherwise.
 */
bool datetime_compare_equal_time(Datetime const *const self, Datetime const *const data);

/**
 * @brief Return true if self > data (full comparison).
 * @param self Pointer to first Datetime.
 * @param data Pointer to second Datetime.
 * @return true if self > data, false otherwise.
 */
bool datetime_compare_greater(Datetime const *const self, Datetime const *const data);

/**
 * @brief Return true if self > data (date only).
 * @param self Pointer to first Datetime.
 * @param data Pointer to second Datetime.
 * @return true if self > data by date, false otherwise.
 */
bool datetime_compare_greater_date(Datetime const *const self, Datetime const *const data);

/**
 * @brief Return true if self > data (time only).
 * @param self Pointer to first Datetime.
 * @param data Pointer to second Datetime.
 * @return true if self > data by time, false otherwise.
 */
bool datetime_compare_greater_time(Datetime const *const self, Datetime const *const data);

/**
 * @brief Return true if self >= data (full comparison).
 * @param self Pointer to first Datetime.
 * @param data Pointer to second Datetime.
 * @return true if self >= data, false otherwise.
 */
bool datetime_compare_greater_equal(Datetime const *const self, Datetime const *const data);

/**
 * @brief Return true if self >= data (date only).
 * @param self Pointer to first Datetime.
 * @param data Pointer to second Datetime.
 * @return true if self >= data by date, false otherwise.
 */
bool datetime_compare_greater_equal_date(Datetime const *const self, Datetime const *const data);

/**
 * @brief Return true if self >= data (time only).
 * @param self Pointer to first Datetime.
 * @param data Pointer to second Datetime.
 * @return true if self >= data by time, false otherwise.
 */
bool datetime_compare_greater_equal_time(Datetime const *const self, Datetime const *const data);

/**
 * @brief Subtract two datetimes, returning the difference in days.
 * @param self Pointer to first Datetime.
 * @param data Pointer to second Datetime.
 * @return Difference in days.
 */
USize datetime_days_operation_sub(Datetime const *const self, Datetime const *const data);

/**
 * @brief Parse a Datetime from a C string and format.
 * @param date C string date.
 * @param format C string format.
 * @return Parsed Datetime.
 */
Datetime datetime_from_char_1(char const *const date, char const *const format);

/**
 * @brief Parse a Datetime from a C string and format with explicit format size.
 * @param date C string date.
 * @param format C string format.
 * @param format_size Size of format string.
 * @return Parsed Datetime.
 */
Datetime datetime_from_char_2(char const *const date, char const *const format, USize format_size);

/**
 * @brief Parse a Datetime from a C string with explicit date size and format.
 * @param date C string date.
 * @param date_size Size of date string.
 * @param format C string format.
 * @return Parsed Datetime.
 */
Datetime datetime_from_char_3(char const *const date, USize date_size, char const *const format);

/**
 * @brief Parse a Datetime from a C string with explicit date and format sizes.
 * @param date C string date.
 * @param date_size Size of date string.
 * @param format C string format.
 * @param format_size Size of format string.
 * @return Parsed Datetime.
 */
Datetime datetime_from_char_4(char const *const date, USize date_size, char const *const format, USize format_size);

/**
 * @brief Parse a Datetime from a Str and format.
 * @param date Str date.
 * @param format C string format.
 * @return Parsed Datetime.
 */
Datetime datetime_from_str_1(Str *const date, char const *const format);

/**
 * @brief Parse a Datetime from a Str and format with explicit format size.
 * @param date Str date.
 * @param format C string format.
 * @param format_size Size of format string.
 * @return Parsed Datetime.
 */
Datetime datetime_from_str_2(Str *const date, char const *const format, USize format_size);

/**
 * @brief Parse a Datetime from a String and format.
 * @param date String date.
 * @param format C string format.
 * @return Parsed Datetime.
 */
Datetime datetime_from_string_1(String *const date, char const *const format);

/**
 * @brief Parse a Datetime from a String and format with explicit format size.
 * @param date String date.
 * @param format C string format.
 * @param format_size Size of format string.
 * @return Parsed Datetime.
 */
Datetime datetime_from_string_2(String *const date, char const *const format, USize format_size);

/**
 * @brief Initialize Datetime to current time.
 * @return Datetime set to current time.
 */
Datetime datetime_init_1(void);

/**
 * @brief Initialize Datetime from epoch value.
 * @param epoch Epoch time value.
 * @return Datetime set to epoch.
 */
Datetime datetime_init_2(USize epoch);

/**
 * @brief Initialize Datetime from year, month, and day.
 * @param year Year value.
 * @param month Month value.
 * @param day Day value.
 * @return Datetime set to specified date.
 */
Datetime datetime_init_3(I32 year, I32 month, I32 day);

/**
 * @brief Initialize Datetime from hours, minutes, and seconds.
 * @param hours Hours value.
 * @param minute Minutes value.
 * @param second Seconds value.
 * @return Datetime set to specified time.
 */
Datetime datetime_init_4(I32 hours, I32 minute, I32 second);

/**
 * @brief Initialize Datetime from full date and time.
 * @param year Year value.
 * @param month Month value.
 * @param day Day value.
 * @param hours Hours value.
 * @param minute Minutes value.
 * @param second Seconds value.
 * @return Datetime set to specified date and time.
 */
Datetime datetime_init_5(I32 year, I32 month, I32 day, I32 hours, I32 minute, I32 second);

ISize datetime_now(void);

/**
 * @brief Advance to the next day.
 * @param self Pointer to Datetime.
 */
void datetime_next_day(Datetime *const self);

/**
 * @brief Print the date (short format).
 * @param self Pointer to Datetime.
 */
void datetime_print(Datetime *const self);

/**
 * @brief Print the date and time (full format).
 * @param self Pointer to Datetime.
 */
void datetime_print_full(Datetime *const self);

char *const datetime_to_char(Datetime *const self);
Str         datetime_to_str(Datetime *const self);
String      datetime_to_string(Datetime *const self);

/**
 * @brief Format date as a C string (heap-allocated).
 * @param self Pointer to Datetime.
 * @return Heap-allocated C string.
 */
char *const datetime_to_date_char(Datetime *const self);

/**
 * @brief Format date as a Str (heap-allocated).
 * @param self Pointer to Datetime.
 * @return Heap-allocated Str.
 */
Str datetime_to_date_str(Datetime *const self);

/**
 * @brief Format date as a String (heap-allocated).
 * @param self Pointer to Datetime.
 * @return Heap-allocated String.
 */
String datetime_to_date_string(Datetime *const self);

/**
 * @brief Format a Datetime into a caller buffer using a strftime-style pattern.
 *
 * The output complement of the datetime_from_char parsers: writes the fields
 * selected by the format string into buffer, bounded by capacity and always
 * NUL-terminated when capacity is nonzero, with no allocation. Recognized
 * specifiers are %Y (full year), %m (2-digit month 01-12), %b (abbreviated
 * English month name, e.g. "Jul"), %d (2-digit day of month), %H (2-digit hour
 * 00-23), %M (2-digit minute), %S (2-digit second), and %% (a literal '%'); any
 * other character (and an unrecognized specifier) is copied through verbatim.
 *
 * @param self Pointer to Datetime (must not be NULL).
 * @param format NUL-terminated format string (must not be NULL).
 * @param buffer Destination buffer (must not be NULL).
 * @param capacity Capacity of buffer in bytes, including the terminator.
 * @return Bytes written, excluding the terminator.
 */
USize datetime_format(Datetime const *const self, char const *const format, char *const buffer, USize const capacity);

/**
 * @brief Convert Datetime to days since epoch.
 * @param self Pointer to Datetime.
 * @return Days since epoch.
 */
USize datetime_to_days(Datetime *const self);

/**
 * @brief Convert Datetime to timestamp (full).
 * @param self Pointer to Datetime.
 * @return Timestamp value.
 */
USize datetime_to_timestamp(Datetime *const self);

/**
 * @brief Convert Datetime to timestamp (date only).
 * @param self Pointer to Datetime.
 * @return Timestamp value (date only).
 */
USize datetime_to_timestamp_date(Datetime *const self);

/**
 * @brief Convert Datetime to timestamp (time only).
 * @param self Pointer to Datetime.
 * @return Timestamp value (time only).
 */
USize datetime_to_timestamp_time(Datetime *const self);

#endif // DATETIME_H
// @audited cfw style=f2a73a649b56 test=f2a73a649b56