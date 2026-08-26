/*
 * string.h - Canonical String Object for the C Libraries Framework
 *
 * Provides a high-level, mutable string object with dynamic or arena-backed memory management.
 *
 * Features:
 *   - Dynamic and arena-allocated string support
 *   - Interoperability with Str and C strings
 *   - API for construction, mutation, comparison, slicing, and conversion
 *   - Canonical error checking and memory safety
 *
 * Usage Examples:
 *   @code
 *   String str = string_init_1();
 *   string_add_1(&str, "Hello", 0);
 *   string_upper(&str);
 *   string_clear(&str);
 *   @endcode
 *
 * Error Handling:
 *   - All functions check for null pointers and invalid arguments. If invalid, the
 *     function logs an error and returns early (or returns nullptr/0/false as appropriate).
 *   - Out-of-range indices that routinely arrive from data (string_add_2, string_erase)
 *     REFUSE as no-ops rather than aborting; each such function notes it.
 *
 * Thread Safety:
 *   - Not thread-safe. Caller must synchronize if used from multiple threads.
 *
 * Memory Management:
 *   - A String is either an OWNER or a VIEW; `owned` tells them apart (see the String
 *     typedef below for the full ownership contract).
 *   - Functions returning `String*` allocate the struct; free with string_delete().
 *     By-value Strings release their buffer via string_uninit().
 *   - Arena-backed `alloc` variants take `Arena *const allocator` last and release
 *     back to the same arena.
 *
 * Performance Characteristics:
 *   - string_add_* grows geometrically through string_reserve, so appending in a
 *     loop is amortized O(n). Comparison, search, split, and replace operations are
 *     linear in the sizes involved.
 *
 * Dependencies:
 *   - container/str/str.h
 *
 * See string.c for implementation details.
 */
#ifndef CONTAINER_STRING_H
#define CONTAINER_STRING_H

/*==============================================================================
 * MARK: - Includes
 *============================================================================*/
#include <container/str/str.h>

/*==============================================================================
 * MARK: - Typedefs
 *============================================================================*/
/**
 * @brief Mutable string object (dynamic or arena-backed).
 *
 * A String is either an OWNER or a VIEW, and `owned` is what tells them apart.
 *
 * VIEW - takes the caller's pointer and never releases it: string_init_3/_4,
 * string_new_3/_4 and their arena twins. The memory may be an lws payload, a
 * request's interior buffer, or a string literal.
 *
 * OWNER - allocates its own buffer, released by string_uninit: string_init_2,
 * string_init_static, string_from_replace_*, string_from_trim, string_join_*,
 * string_split_*, string_slice_range, string_from_numbers_*, string_move_2, and any
 * growth through string_reserve or string_shrink.
 *
 * INHERITS - string_move_3/_4 carry the source's flag over, so moving a view yields
 * a view, and they clear the source so only one String ever claims the buffer.
 *
 * NEITHER - string_format mutates in place and does NOT allocate or change `owned`.
 * On a VIEW it writes straight through the borrowed pointer, and it can reach the last
 * claimed byte - see the capacity rule below.
 *
 * PROMOTES - string_repeat and string_copy write in place while the result still fits,
 * and become OWNERs the moment they grow through string_reserve. string_shrink goes the
 * other way at size 0: it releases and demotes to the empty state. On a VIEW, note that
 * "while the result still fits" IS the reaching-the-last-byte case, not the safe one.
 *
 * EMPTY - string_init_1 owns nothing and holds no buffer (`data == nullptr`,
 * `owned == false`); string_uninit on it is a no-op.
 *
 * A VIEW's buffer must be WRITABLE and carry at least data_size + CHAR_END_CHARACTER
 * bytes, because a view claims that capacity and the in-place writers use it. A view
 * over a string literal is a segfault the first time anything writes through it.
 *
 * THAT EXTRA BYTE IS A PRECONDITION ON YOUR BUFFER, not a courtesy the writers extend. The
 * rule is: every writer that can place a byte at an index THE CURRENT BUFFER BOUNDS ONLY BY
 * CAPACITY - a terminator at the size the write leaves behind, or payload filled up to
 * capacity - may write index data_size. Do not carry a census of which ones; that list has
 * been written twice and been wrong twice. Apply the rule.
 *
 * A capacity comparison alone is NOT the test. string_remove guards its terminator with one
 * but writes at the LOWERED size, and string_shrink writes into the buffer it has just
 * borrowed rather than the borrowed one - neither can reach data_size. The known ones that
 * can, as examples of the rule:
 *   - string_replace_2, whose own comment says the bound deliberately omits the terminator
 *     byte so string_add_2 can fill capacity exactly before growing;
 *   - string_copy, on its in-place branch (capacity > data->size), terminating at data->size;
 *   - string_format, which hands self->capacity to vsnprintf - and re-renders into a grown
 *     buffer only AFTER that first render has already written through the borrowed pointer,
 *     so the promotion does not undo it. The rendered length is DATA;
 *   - string_repeat at count == 1, where the reserve is a no-op and the terminator
 *     lands at index data_size;
 *   - and an APPEND, once string_clear, string_erase or string_remove has lowered `size` while
 *     leaving capacity alone. On a view AS CONSTRUCTED an append always outgrows capacity and
 *     PROMOTES to an owner; that stops being true after the first call that frees bytes.
 *
 * The writers that bound on SIZE - string_clear, string_fill, string_lower, string_upper,
 * string_reverse, string_erase - stay inside the payload and merely destroy it, SO LONG AS
 * `size` STILL DESCRIBES THE PAYLOAD. That invariant is not self-enforcing: string_set_size is
 * an unchecked public setter that assigns `size` behind a null check and nothing else (its own
 * note says so). Raise `size` past the buffer with it and even these six run off the end, with
 * no bound at all - which is a larger hole than the one byte this whole section is about.
 *
 * The practical consequence: a view over a buffer sized EXACTLY data_size - an lws payload, a
 * slice of a request buffer - VIOLATES THIS CONTRACT before anything writes. Storing such a
 * view is safe, because nothing ever frees what a view did not claim; writing to it is not.
 *
 * Before this field existed, _string_uninit released whenever `data != nullptr`, so
 * uninit-ing a String built over borrowed memory freed an interior pointer or a
 * string literal. http_server worked around it with a separate `payload_borrowed`
 * bool kept alongside the String; that workaround is what this field replaces.
 *
 * The default is false, so a path that forgets to set it yields a view - that leaks
 * at worst, where the opposite default corrupts the heap. The guarantee covers
 * CONSTRUCTORS only: any function that releases or reallocates `data` (string_reserve
 * and everything that grows through it) must consult `owned` before releasing, or it
 * frees the caller's memory.
 */
typedef struct {
#ifdef ARENA_IMPLEMENTATION
    Arena *allocator; /**< Arena allocator, if used. */
#endif // ARENA_IMPLEMENTATION
    USize capacity;   /**< Allocated buffer size. */
    char *data;       /**< Pointer to string data. */
    USize size;       /**< Current string length. */
    bool owned;       /**< True when this String owns data and string_uninit must release it. */
} String;

/*==============================================================================
 * MARK: - Arena-backed API
 *============================================================================*/
#ifdef ARENA_IMPLEMENTATION
/**
 * @brief Create a String from a floating-point number using an arena allocator.
 * @param number Floating-point value.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_from_numbers_float_1(FSize const number, Arena *const allocator);

/**
 * @brief Create a String from a floating-point number with precision using an arena allocator.
 * @param number Floating-point value.
 * @param precision Number of digits after the decimal point.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_from_numbers_float_2(FSize const number, U8 const precision, Arena *const allocator);

/**
 * @brief Create a String from an integer using an arena allocator.
 * @param number Integer value.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_from_numbers_int_1(ISize const number, Arena *const allocator);

/**
 * @brief Create a String from an integer with padding using an arena allocator.
 * @param number Integer value.
 * @param padding Number of padding characters.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_from_numbers_int_2(ISize const number, U8 const padding, Arena *const allocator);

/**
 * @brief Create a String from an unsigned integer using an arena allocator.
 * @param number Unsigned integer value.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_from_numbers_uint_1(USize const number, Arena *const allocator);

/**
 * @brief Create a String from an unsigned integer with padding using an arena allocator.
 * @param number Unsigned integer value.
 * @param padding Number of padding characters.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_from_numbers_uint_2(USize const number, U8 const padding, Arena *const allocator);

/**
 * @brief Create an arena-backed copy of a String with find replaced by replace.
 * @param self Source String.
 * @param find C string to replace.
 * @param replace Replacement C string.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_from_replace_1(String const *const self, char const *const find, char const *const replace, Arena *const allocator);

/**
 * @brief Create an arena-backed copy of a String with find (of given size) replaced by replace.
 * @param self Source String.
 * @param find Data to replace.
 * @param find_size Size of find.
 * @param replace Replacement data.
 * @param replace_size Size of replace.
 * @param allocator Arena allocator to use.
 * @return String by value.
 * @note A find_size of 0 matches nothing, so the result is a verbatim copy of self.
 */
String string_alloc_from_replace_2(String const *const self, char const *const find, USize const find_size, char const *const replace, USize const replace_size, Arena *const allocator);

/**
 * @brief Create an arena-backed trimmed copy of a String.
 * @param self Source String.
 * @param allocator Arena allocator to use.
 * @return Trimmed String copy.
 */
String string_alloc_from_trim(String const *const self, Arena *const allocator);

/**
 * @brief Initialize an empty String using an arena allocator.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_init_1(Arena *const allocator);

/**
 * @brief Initialize a String with a given capacity using an arena allocator.
 * @param capacity Buffer capacity.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_init_2(USize const capacity, Arena *const allocator);

/**
 * @brief Initialize a String from data using an arena allocator.
 * @param data Pointer to data.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_init_3(char *const data, Arena *const allocator);

/**
 * @brief Initialize a String from data and size using an arena allocator.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_init_4(char *const data, USize const data_size, Arena *const allocator);

/**
 * @brief Initialize a String from a Str using an arena allocator.
 * @param data Pointer to Str.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_init_5(Str const *const data, Arena *const allocator);

/**
 * @brief Initialize a String from another String using an arena allocator.
 * @param data Pointer to String.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_init_6(String const *const data, Arena *const allocator);

/**
 * @brief Initialize a static String from data and size using an arena allocator.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_init_static(char const *const data, USize const data_size, Arena *const allocator);

/**
 * @brief Join an array of String with a C string separator using an arena allocator.
 * @param parts Array of String pointers.
 * @param count Number of String in parts.
 * @param separator Separator placed between parts.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_join_1(String const *const *const parts, USize const count, char const *const separator, Arena *const allocator);

/**
 * @brief Join an array of String with a separator of a specified size using an arena allocator.
 * @param parts Array of String pointers.
 * @param count Number of String in parts.
 * @param separator Separator placed between parts.
 * @param separator_size Size of the separator.
 * @param allocator Arena allocator to use.
 * @return String by value.
 */
String string_alloc_join_2(String const *const *const parts, USize const count, char const *const separator, USize const separator_size, Arena *const allocator);

/**
 * @brief Allocate a new String on the heap using an arena allocator.
 * @param allocator Arena allocator to use.
 * @return Pointer to new String, or nullptr when the arena was refused (a rejected
 *         arena_init_2 leaves a null handler). Caller must free with
 *         string_delete(). The whole string_alloc_new_* family propagates this.
 */
String* string_alloc_new_1(Arena *const allocator);

/**
 * @brief Allocate a new String on the heap with a given capacity using an arena allocator.
 * @param capacity Buffer capacity.
 * @param allocator Arena allocator to use.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_alloc_new_2(USize const capacity, Arena *const allocator);

/**
 * @brief Allocate a new String on the heap from data using an arena allocator.
 * @param data Pointer to data.
 * @param allocator Arena allocator to use.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_alloc_new_3(char *const data, Arena *const allocator);

/**
 * @brief Allocate a new String on the heap from data and size using an arena allocator.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @param allocator Arena allocator to use.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_alloc_new_4(char *const data, USize const data_size, Arena *const allocator);

/**
 * @brief Allocate a new String on the heap from a Str using an arena allocator.
 * @param data Pointer to Str.
 * @param allocator Arena allocator to use.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_alloc_new_5(Str const *const data, Arena *const allocator);

/**
 * @brief Allocate a new String on the heap from another String using an arena allocator.
 * @param data Pointer to String.
 * @param allocator Arena allocator to use.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_alloc_new_6(String const *const data, Arena *const allocator);

/**
 * @brief Allocate a new static String from data and size using an arena allocator.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @param allocator Arena allocator to use.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_alloc_new_static(char const *const data, USize const data_size, Arena *const allocator);

/**
 * @brief Trim whitespace in place using an arena allocator.
 * @param self Pointer to the String object.
 * @param allocator Arena allocator to use.
 */
void string_alloc_trim(String *const self, Arena *const allocator);
#endif // ARENA_IMPLEMENTATION

/*==============================================================================
 * MARK: - Standard API
 *============================================================================*/
/**
 * @brief Add data to a String at a specified index.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to add.
 * @param index Index at which to add the data.
 */
void string_add_1(String *const self, char const *const data, USize const index);

/**
 * @brief Add data to a String with a specified size at a specified index.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to add.
 * @param data_size Size of the data to add.
 * @param index Index at which to add the data.
 */
void string_add_2(String *const self, char const *const data, USize const data_size, USize const index);

/**
 * @brief Add a Str to a String at a specified index.
 * @param self Pointer to the String object.
 * @param data Pointer to the Str to add.
 * @param index Index at which to add the Str.
 */
void string_add_3(String *const self, Str const *const data, USize const index);

/**
 * @brief Add another String to a String at a specified index.
 * @param self Pointer to the String object.
 * @param data Pointer to the String to add.
 * @param index Index at which to add the String.
 */
void string_add_4(String *const self, String const *const data, USize const index);

/**
 * @brief Add data to the beginning of a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to add.
 */
void string_add_first_1(String *const self, char const *const data);

/**
 * @brief Add data to the beginning of a String with a specified size.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to add.
 * @param data_size Size of the data to add.
 */
void string_add_first_2(String *const self, char const *const data, USize const data_size);

/**
 * @brief Add a Str to the beginning of a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the Str to add.
 */
void string_add_first_3(String *const self, Str const *const data);

/**
 * @brief Add another String to the beginning of a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the String to add.
 */
void string_add_first_4(String *const self, String const *const data);

/**
 * @brief Add data to the end of a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to add.
 */
void string_add_last_1(String *const self, char const *const data);

/**
 * @brief Add data to the end of a String with a specified size.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to add.
 * @param data_size Size of the data to add.
 */
void string_add_last_2(String *const self, char const *const data, USize const data_size);

/**
 * @brief Add a Str to the end of a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the Str to add.
 */
void string_add_last_3(String *const self, Str const *const data);

/**
 * @brief Add another String to the end of a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the String to add.
 */
void string_add_last_4(String *const self, String const *const data);

/**
 * @brief Get a character from a String at a specified index.
 * @param self Pointer to the String object.
 * @param index Index of the character to get. An index at or past the end is legal
 *              and answers '\0' (char_at/str_at parity).
 * @return Character at the specified index, or '\0' when index is at or past the
 *         end (the empty String included).
 */
char string_at(String const *const self, USize const index);

/**
 * @brief Clear the contents of a String.
 * @param self Pointer to the String object.
 */
void string_clear(String *const self);

/**
 * @brief Compare a String to a C string for equality.
 * @param self Pointer to the String object.
 * @param data Pointer to the C string to compare.
 * @return true if equal, false otherwise.
 */
bool string_compare_equal_1(String const *const self, char const *const data);

/**
 * @brief Compare a String to a C string with a specified size for equality.
 * @param self Pointer to the String object.
 * @param data Pointer to the C string to compare.
 * @param data_size Size of the data to compare.
 * @return true if equal, false otherwise.
 */
bool string_compare_equal_2(String const *const self, char const *const data, USize const data_size);

/**
 * @brief Compare a String to a Str for equality.
 * @param self Pointer to the String object.
 * @param data Pointer to the Str to compare.
 * @return true if equal, false otherwise.
 */
bool string_compare_equal_3(String const *const self, Str const *const data);

/**
 * @brief Compare a String to another String for equality.
 * @param self Pointer to the String object.
 * @param data Pointer to the String to compare.
 * @return true if equal, false otherwise.
 */
bool string_compare_equal_4(String const *const self, String const *const data);

/**
 * @brief Timing-safe (constant-time) equality of a String and a C string. Use it
 *        to compare secrets; folds every byte with no early exit.
 * @param self Pointer to the String object.
 * @param data Pointer to the C string to compare.
 * @return true if equal, false otherwise.
 */
bool string_compare_equal_comptime_1(String const *const self, char const *const data);

/**
 * @brief Timing-safe (constant-time) equality of a String and a sized C string.
 * @param self Pointer to the String object.
 * @param data Pointer to the C string to compare.
 * @param data_size Size of the data to compare.
 * @return true if equal, false otherwise.
 */
bool string_compare_equal_comptime_2(String const *const self, char const *const data, USize const data_size);

/**
 * @brief Timing-safe (constant-time) equality of a String and a Str.
 * @param self Pointer to the String object.
 * @param data Pointer to the Str to compare.
 * @return true if equal, false otherwise.
 */
bool string_compare_equal_comptime_3(String const *const self, Str const *const data);

/**
 * @brief Timing-safe (constant-time) equality of two String.
 * @param self Pointer to the String object.
 * @param data Pointer to the String to compare.
 * @return true if equal, false otherwise.
 */
bool string_compare_equal_comptime_4(String const *const self, String const *const data);

/**
 * @brief Compare a String to a C string for case-insensitive equality.
 * @param self Pointer to the String object.
 * @param data Pointer to the C string to compare.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool string_compare_iequal_1(String const *const self, char const *const data);

/**
 * @brief Compare a String to a C string (with size) for case-insensitive equality.
 * @param self Pointer to the String object.
 * @param data Pointer to the C string to compare.
 * @param data_size Size of the data to compare.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool string_compare_iequal_2(String const *const self, char const *const data, USize const data_size);

/**
 * @brief Compare a String to a Str for case-insensitive equality.
 * @param self Pointer to the String object.
 * @param data Pointer to the Str to compare.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool string_compare_iequal_3(String const *const self, Str const *const data);

/**
 * @brief Compare a String to another String for case-insensitive equality.
 * @param self Pointer to the String object.
 * @param data Pointer to the String to compare.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool string_compare_iequal_4(String const *const self, String const *const data);

/**
 * @brief Timing-safe case-insensitive equality of a String and a C string. Use it
 *        to compare secrets; folds every byte with no early exit.
 * @param self Pointer to the String object.
 * @param data Pointer to the C string to compare.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool string_compare_iequal_comptime_1(String const *const self, char const *const data);

/**
 * @brief Timing-safe case-insensitive equality of a String and a sized C string.
 * @param self Pointer to the String object.
 * @param data Pointer to the C string to compare.
 * @param data_size Size of the data to compare.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool string_compare_iequal_comptime_2(String const *const self, char const *const data, USize const data_size);

/**
 * @brief Timing-safe case-insensitive equality of a String and a Str.
 * @param self Pointer to the String object.
 * @param data Pointer to the Str to compare.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool string_compare_iequal_comptime_3(String const *const self, Str const *const data);

/**
 * @brief Timing-safe case-insensitive equality of two String.
 * @param self Pointer to the String object.
 * @param data Pointer to the String to compare.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool string_compare_iequal_comptime_4(String const *const self, String const *const data);

/**
 * @brief Check whether a C string occurs anywhere in a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the C string to search for.
 * @return true if data occurs in self, false otherwise.
 */
bool string_contains_1(String const *const self, char const *const data);

/**
 * @brief Check whether data of a specified size occurs anywhere in a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to search for.
 * @param data_size Size of the data.
 * @return true if data occurs in self, false otherwise.
 * @note A data_size of 0 occurs inside every String, the empty String included: returns true.
 */
bool string_contains_2(String const *const self, char const *const data, USize const data_size);

/**
 * @brief Check whether a Str occurs anywhere in a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the Str to search for.
 * @return true if data occurs in self, false otherwise.
 */
bool string_contains_3(String const *const self, Str const *const data);

/**
 * @brief Check whether another String occurs anywhere in a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the String to search for.
 * @return true if data occurs in self, false otherwise.
 */
bool string_contains_4(String const *const self, String const *const data);

/**
 * @brief Copy the contents of one String to another.
 * @param self Pointer to the destination String object.
 * @param data Pointer to the source String to copy from.
 */
void string_copy(String *const self, String const *const data);

/**
 * @brief Delete a String, freeing its resources.
 * @param self Pointer to the String object to delete.
 */
void string_delete(String **const self);

/**
 * @brief Check if a String is empty.
 * @param self Pointer to the String object.
 * @return true if empty, false otherwise.
 */
bool string_empty(String const *const self);

/**
 * @brief Check whether a String ends with a C string suffix.
 * @param self Pointer to the String object.
 * @param data Pointer to the suffix C string.
 * @return true if self ends with data, false otherwise.
 */
bool string_ends_with_1(String const *const self, char const *const data);

/**
 * @brief Check whether a String ends with a suffix of a specified size.
 * @param self Pointer to the String object.
 * @param data Pointer to the suffix.
 * @param data_size Size of the suffix.
 * @return true if self ends with data, false otherwise.
 * @note A data_size of 0 matches every String, the empty String included: returns true.
 */
bool string_ends_with_2(String const *const self, char const *const data, USize const data_size);

/**
 * @brief Check whether a String ends with a Str suffix.
 * @param self Pointer to the String object.
 * @param data Pointer to the suffix Str.
 * @return true if self ends with data, false otherwise.
 */
bool string_ends_with_3(String const *const self, Str const *const data);

/**
 * @brief Check whether a String ends with another String suffix.
 * @param self Pointer to the String object.
 * @param data Pointer to the suffix String.
 * @return true if self ends with data, false otherwise.
 */
bool string_ends_with_4(String const *const self, String const *const data);

/**
 * @brief Erase a range of characters in a String.
 *        Removes the half-open range [from, to): `to` is EXCLUSIVE, matching
 *        str_erase and the one-past-end convention regex match ends use. (The
 *        slice_range functions are INCLUSIVE - the two families differ deliberately
 *        and each says so.)
 * @param self Pointer to the String object.
 * @param from Start index of the range to erase (inclusive).
 * @param to End index (exclusive); to == size erases through the end.
 * @note REFUSES rather than aborting on an out-of-range span (from > to, or
 *       to > size): the indices are regex-match-shaped values. from == to is the
 *       legal empty erase.
 */
void string_erase(String *const self, USize const from, USize const to);

/**
 * @brief Fill a String with a character. Modifies self in place.
 * @param self Pointer to the String object.
 * @param c Character to fill with.
 */
void string_fill(String *const self, char const c);

/**
 * @brief Find the index of the first occurrence of data in a String.
 * @param self Pointer to the String object.
 * @param self_index Starting index for the search.
 * @param data Pointer to the data to find.
 * @return Index of the first occurrence, or SIZE_MAX if not found.
 */
USize string_find_1(String const *const self, USize const self_index, char const *const data);

/**
 * @brief Find the index of the first occurrence of data with a specified size in a String.
 * @param self Pointer to the String object.
 * @param self_index Starting index for the search.
 * @param data Pointer to the data to find.
 * @param data_size Size of the data to find.
 * @return Index of the first occurrence, or SIZE_MAX if not found.
 * @note A data_size of 0 is found at self_index (the search origin); a non-empty
 *       data searched in an empty self returns SIZE_MAX.
 */
USize string_find_2(String const *const self, USize const self_index, char const *const data, USize const data_size);

/**
 * @brief Find the index of the first occurrence of a Str in a String.
 * @param self Pointer to the String object.
 * @param self_index Starting index for the search.
 * @param data Pointer to the Str to find.
 * @return Index of the first occurrence, or SIZE_MAX if not found.
 */
USize string_find_3(String const *const self, USize const self_index, Str const *const data);

/**
 * @brief Find the index of the first occurrence of another String in a String.
 * @param self Pointer to the String object.
 * @param self_index Starting index for the search.
 * @param data Pointer to the String to find.
 * @return Index of the first occurrence, or SIZE_MAX if not found.
 */
USize string_find_4(String const *const self, USize const self_index, String const *const data);

/**
 * @brief Find the first index in a String matching any character of a set.
 * @param self Pointer to the String object.
 * @param set Pointer to the set of characters to match.
 * @return Index of the first matching character, or SIZE_MAX if none match.
 */
USize string_find_any_1(String const *const self, char const *const set);

/**
 * @brief Find the first index in a String matching any character of a set of a specified size.
 * @param self Pointer to the String object.
 * @param set Pointer to the set of characters to match.
 * @param set_size Number of characters in the set.
 * @return Index of the first matching character, or SIZE_MAX if none match.
 * @note A set_size of 0 holds no candidate character, so nothing matches: returns SIZE_MAX.
 */
USize string_find_any_2(String const *const self, char const *const set, USize const set_size);

/**
 * @brief Count occurrences of data in a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to count.
 * @return Number of occurrences.
 */
USize string_find_count_1(String const *const self, char const *const data);

/**
 * @brief Count occurrences of data with a specified size in a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to count.
 * @param data_size Size of the data to count.
 * @return Number of occurrences.
 * @note A data_size of 0 counts as 0 occurrences, deliberately not one match per gap as in
 *       Python: the replace family sizes its output buffer from this count, so a positive
 *       answer would splice a replacement into every gap.
 */
USize string_find_count_2(String const *const self, char const *const data, USize const data_size);

/**
 * @brief Check whether a C string exists in a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to check for.
 * @return true if data exists in self, false otherwise.
 */
bool string_find_exists_1(String const *const self, char const *const data);

/**
 * @brief Check whether data of a specified size exists in a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to check for.
 * @param data_size Size of the data.
 * @return true if data exists in self, false otherwise.
 * @note A data_size of 0 exists inside every String, the empty String included: returns true.
 */
bool string_find_exists_2(String const *const self, char const *const data, USize const data_size);

/**
 * @brief Check whether a Str exists in a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the Str to check for.
 * @return true if data exists in self, false otherwise.
 */
bool string_find_exists_3(String const *const self, Str const *const data);

/**
 * @brief Check whether another String exists in a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the String to check for.
 * @return true if data exists in self, false otherwise.
 */
bool string_find_exists_4(String const *const self, String const *const data);

/**
 * @brief Find the index of the last occurrence of data in a String.
 * @param self Pointer to the String object.
 * @param self_index Starting index for the search (from the end).
 * @param data Pointer to the data to find.
 * @return Index of the last occurrence, or SIZE_MAX if not found.
 */
USize string_find_reverse_1(String const *const self, USize const self_index, char const *const data);

/**
 * @brief Find the index of the last occurrence of data with a specified size in a String.
 * @param self Pointer to the String object.
 * @param self_index Starting index for the search (from the end).
 * @param data Pointer to the data to find.
 * @param data_size Size of the data to find.
 * @return Index of the last occurrence, or SIZE_MAX if not found.
 * @note Mirrors string_find_2: a data_size of 0 is found at self->size (the far end),
 *       not at self_index.
 */
USize string_find_reverse_2(String const *const self, USize const self_index, char const *const data, USize const data_size);

/**
 * @brief Format data into an existing String.
 * @param self String instance.
 * @param format Format string.
 * @note GROWS on overflow: when the rendered length reaches capacity the String is
 *       reserved up to the full length and re-rendered - the rendered length is
 *       data (it once carried a User-Agent header), so it must never abort. A VIEW
 *       grown here becomes an OWNER (string_reserve's documented behavior). On a
 *       refused arena the growth is impossible; the truncated render (capacity - 1
 *       bytes, terminated) is kept.
 * @note ON A VIEW THE PROMOTION DOES NOT UNDO THE FIRST RENDER. vsnprintf is handed
 *       self->capacity, so a render reaching the view's size has already terminated at
 *       index data_size - through the BORROWED pointer - before the grow path runs. See
 *       the capacity rule on `owned` in this header: that byte is a precondition on the
 *       buffer you viewed, and the rendered length is data.
 */
void string_format(String *const self, char const *const format, ...);

/**
 * @brief Create a String from a floating-point number.
 * @param number Floating-point value.
 * @return String by value.
 */
String string_from_numbers_float_1(FSize const number);

/**
 * @brief Create a String from a floating-point number with a given precision.
 * @param number Floating-point value.
 * @param precision Number of digits after the decimal point.
 * @return String by value.
 */
String string_from_numbers_float_2(FSize const number, U8 const precision);

/**
 * @brief Create a String from an integer.
 * @param number Integer value.
 * @return String by value.
 */
String string_from_numbers_int_1(ISize const number);

/**
 * @brief Create a String from an integer with padding.
 * @param number Integer value.
 * @param padding Number of padding characters.
 * @return String by value.
 */
String string_from_numbers_int_2(ISize const number, U8 const padding);

/**
 * @brief Create a String from an unsigned integer.
 * @param number Unsigned integer value.
 * @return String by value.
 */
String string_from_numbers_uint_1(USize const number);

/**
 * @brief Create a String from an unsigned integer with padding.
 * @param number Unsigned integer value.
 * @param padding Number of padding characters.
 * @return String by value.
 */
String string_from_numbers_uint_2(USize const number, U8 const padding);

/**
 * @brief Create a copy of a String with every occurrence of find replaced by replace.
 * @param self Source String.
 * @param find C string to replace.
 * @param replace Replacement C string.
 * @return String by value. Caller must free with string_uninit() or string_delete().
 */
String string_from_replace_1(String const *const self, char const *const find, char const *const replace);

/**
 * @brief Create a copy of a String with every occurrence of find (of given size) replaced by replace.
 * @param self Source String.
 * @param find Data to replace.
 * @param find_size Size of find.
 * @param replace Replacement data.
 * @param replace_size Size of replace.
 * @return String by value. Caller must free with string_uninit() or string_delete().
 * @note A find_size of 0 matches nothing, so the result is a verbatim copy of self.
 */
String string_from_replace_2(String const *const self, char const *const find, USize const find_size, char const *const replace, USize const replace_size);

/**
 * @brief Create a trimmed copy of a String.
 * @param self Source String.
 * @return Trimmed String copy.
 */
String string_from_trim(String const *const self);

/**
 * @brief Get the capacity of a String.
 * @param self Pointer to the String object.
 * @return The capacity, by value.
 */
USize string_get_capacity(String const *const self);

/**
 * @brief Get a pointer to the data of a String.
 * @param self Pointer to the String object.
 * @return Pointer to the data.
 */
char* string_get_data(String const *const self);

/**
 * @brief Get the size of a String.
 * @param self Pointer to the String object.
 * @return The size, by value.
 */
USize string_get_size(String const *const self);

/**
 * @brief Initialize an empty String.
 * @return String by value.
 */
String string_init_1(void);

/**
 * @brief Initialize a String with a given capacity.
 * @param capacity Buffer capacity. Must be non-zero; a zero capacity is a
 *        programming error and aborts.
 * @return String by value.
 */
String string_init_2(USize const capacity);

/**
 * @brief Initialize a String from data.
 * @param data Pointer to data.
 * @return String by value.
 */
String string_init_3(char *const data);

/**
 * @brief Initialize a String from data and size.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @return String by value.
 */
String string_init_4(char *const data, USize const data_size);

/**
 * @brief Initialize a String from a Str.
 * @param data Pointer to Str.
 * @return String by value.
 */
String string_init_5(Str const *const data);

/**
 * @brief Initialize a String from another String.
 * @param data Pointer to String.
 * @return String by value.
 */
String string_init_6(String const *const data);

/**
 * @brief Initialize a static String from data and size.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @return String by value.
 */
String string_init_static(char const *const data, USize const data_size);

/**
 * @brief Join an array of String with a C string separator.
 * @param parts Array of String pointers.
 * @param count Number of String in parts.
 * @param separator Separator placed between parts.
 * @return String by value. Caller must free with string_uninit() or string_delete().
 */
String string_join_1(String const *const *const parts, USize const count, char const *const separator);

/**
 * @brief Join an array of String with a separator of a specified size.
 * @param parts Array of String pointers.
 * @param count Number of String in parts.
 * @param separator Separator placed between parts.
 * @param separator_size Size of the separator.
 * @return String by value. Caller must free with string_uninit() or string_delete().
 */
String string_join_2(String const *const *const parts, USize const count, char const *const separator, USize const separator_size);

/**
 * @brief Convert a String to lowercase.
 * @param self Pointer to the String object.
 */
void string_lower(String *const self);

/**
 * @brief Move data from a source pointer to a String.
 * @param self Pointer to the String object.
 * @param data Pointer to the source data pointer.
 */
void string_move_1(String *const self, char **const data);

/**
 * @brief Move data from a source pointer to a String with a specified size.
 * @param self Pointer to the String object.
 * @param data Pointer to the source data pointer.
 * @param data_size Size of the data to move.
 * @note The buffer must come from the SAME allocator this object was built with - a
 *       bare pointer carries no provenance, so the release at uninit goes through
 *       self->allocator whatever the buffer's real origin was. Moving a heap buffer
 *       into an arena-backed object (or the reverse) is a wrong-allocator release.
 *       The object-taking str_move_3 / string_move_3 / string_move_4 forms do NOT
 *       solve this: `allocator` also records where the STRUCT was borrowed from, so
 *       they cannot adopt the source's without breaking *_delete. They refuse to
 *       cross allocators instead - both objects must share one.
 */
void string_move_2(String *const self, char **const data, USize const data_size);

/**
 * @brief Move a Str from a source pointer to a String.
 *        The source's ownership flag is preserved across the move (a view stays a
 *        view), and the source object is emptied.
 * @param self Pointer to the String object.
 * @param data Pointer to the source Str pointer. Set to nullptr after the move.
 * @note A cross-allocator move is REFUSED as a no-op leaving both objects
 *       untouched. Only the source's FIELDS are harvested - the source STRUCT is
 *       never released; keep a second pointer to a heap-allocated source
 *       (str_new_*) or move from stack/value objects.
 */
void string_move_3(String *const self, Str **const data);

/**
 * @brief Move another String from a source pointer to a String.
 *        Ownership transfers with the buffer: moving a view yields a view.
 * @param self Pointer to the String object.
 * @param data Pointer to the source String pointer. Set to nullptr after the move;
 *             the source object is cleared so a retained alias cannot double-free.
 * @note A cross-allocator move is REFUSED as a no-op leaving both objects
 *       untouched - checked before the destination is released, so a refusal
 *       cannot destroy it. The source STRUCT is never released; keep a second
 *       pointer to a heap-allocated source (string_new_*) or move from stack
 *       objects.
 */
void string_move_4(String *const self, String **const data);

/**
 * @brief Allocate a new String on the heap.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_new_1(void);

/**
 * @brief Allocate a new String on the heap with a given capacity.
 * @param capacity Buffer capacity. Must be non-zero; a zero capacity is a
 *        programming error and aborts.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_new_2(USize const capacity);

/**
 * @brief Allocate a new String on the heap from data.
 * @param data Pointer to data.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_new_3(char *const data);

/**
 * @brief Allocate a new String on the heap from data and size.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_new_4(char *const data, USize const data_size);

/**
 * @brief Allocate a new String on the heap from a Str.
 * @param data Pointer to Str.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_new_5(Str const *const data);

/**
 * @brief Allocate a new String on the heap from another String.
 * @param data Pointer to String.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_new_6(String const *const data);

/**
 * @brief Allocate a new static String from data and size.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @return Pointer to new String. Caller must free with string_delete().
 */
String* string_new_static(char const *const data, USize const data_size);

/**
 * @brief Print a String to a specified output.
 * @param self Pointer to the String object.
 * @param data Pointer to the output destination.
 * @param log Log flag.
 */
void string_print(String const *const self, char const *const data, bool const log);

/**
 * @brief Remove a character from a String at a specified index.
 * @param self Pointer to the String object.
 * @param index Index of the character to remove.
 */
void string_remove(String *const self, USize const index);

/**
 * @brief Repeat a String's contents a number of times. Modifies self in place.
 * @param self Pointer to the String object.
 * @param count Number of repetitions. A count of 0 empties the String but KEEPS its
 *              allocation (an owned buffer at size 0) - unlike str_repeat, which
 *              releases. Both are empty; they differ in what they hold.
 */
void string_repeat(String *const self, USize const count);

/**
 * @brief Replace data in a String at a specified index.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to replace with.
 * @param index Index at which to replace the data.
 */
void string_replace_1(String *const self, char const *const data, USize const index);

/**
 * @brief Replace data in a String with a specified size at a specified index.
 * @param self Pointer to the String object.
 * @param data Pointer to the data to replace with.
 * @param data_size Size of the data to replace with.
 * @param index Index at which to replace the data.
 * @note CAPACITY-scoped, unlike str_replace_2 (which is content-scoped): this form
 *       may write into [size, capacity) - it is string_add_2's shift-then-write
 *       helper - and it does NOT move size or re-terminate. A direct caller writing
 *       past size must re-terminate and set size itself, or it leaves a gap of
 *       stale bytes the String still reports as content.
 */
void string_replace_2(String *const self, char const *const data, USize const data_size, USize const index);

/**
 * @brief Replace a Str in a String at a specified index.
 * @param self Pointer to the String object.
 * @param data Pointer to the Str to replace with.
 * @param index Index at which to replace the Str.
 * @note An empty data replaces nothing, leaving self unchanged.
 */
void string_replace_3(String *const self, Str const *const data, USize const index);

/**
 * @brief Replace another String in a String at a specified index.
 * @param self Pointer to the String object.
 * @param data Pointer to the String to replace with.
 * @param index Index at which to replace the String.
 */
void string_replace_4(String *const self, String const *const data, USize const index);

/**
 * @brief Reserve space for a specified capacity in a String.
 * @param self Pointer to the String object.
 * @param capacity Desired buffer capacity. Must be non-zero; a zero capacity is
 *        a programming error and aborts.
 */
void string_reserve(String *const self, USize const capacity);

/**
 * @brief Reverse a String's contents in place.
 * @param self Pointer to the String object.
 */
void string_reverse(String *const self);

/**
 * @brief Set the size of a String.
 *        UNCHECKED low-level setter: no bound against capacity is applied, and a
 *        size past the real buffer makes every subsequent read walk off it - and
 *        every size-bounded WRITER (clear, fill, lower, upper, reverse, erase)
 *        write off it, which is the worse half. LOWERING it on a VIEW re-arms the
 *        in-place append case; see the capacity rule on `owned` in this header.
 *        The caller guarantees size <= capacity - 1 (string_format's internal use
 *        passes a vsnprintf-verified length).
 * @param self Pointer to the String object.
 * @param size Desired string size. Must fit the allocation.
 */
void string_set_size(String *const self, USize const size);

/**
 * @brief Shrink a String to fit its contents.
 * @param self Pointer to the String object.
 */
void string_shrink(String *const self);

/**
 * @brief Get a slice of a String starting at a specified index.
 *        The result is an OWNED copy carrying the source's allocator.
 * @param self Pointer to the String object.
 * @param index Start index of the slice. index == size is legal - the tail after
 *              the last delimiter - and yields the empty String, as does slicing an
 *              empty source. Only strictly past the end is caller error.
 * @return Substring object; an OWNED copy.
 */
String string_slice(String const *const self, USize const index);

/**
 * @brief Get a slice of a String within a specified range.
 *        Copies the INCLUSIVE range [from, to] - both endpoints are kept, so
 *        from == to is the legal single-character slice. (string_erase is
 *        exclusive; the two families differ deliberately and each says so.)
 * @param self Pointer to the String object.
 * @param from Start index of the range (inclusive).
 * @param to End index (INCLUSIVE). Must be < size.
 * @return Substring object; an OWNED copy carrying the source's allocator.
 */
String string_slice_range(String const *const self, USize const from, USize const to);

/**
 * @brief Split a String by a delimiter.
 * @param self Pointer to the String object.
 * @param delimiter Pointer to the delimiter string.
 * @return Substring object.
 */
String string_split_1(String const *const self, char const *const delimiter);

/**
 * @brief Split a String by a delimiter with a specified size.
 * @param self Pointer to the String object.
 * @param delimiter Pointer to the delimiter string.
 * @param delimiter_size Size of the delimiter.
 * @return Substring object.
 * @note An empty delimiter marks no split point, so the whole self is returned as
 *       one token. Splitting an empty self yields one empty token.
 */
String string_split_2(String const *const self, char const *const delimiter, USize const delimiter_size);

/**
 * @brief Split a String by a Str delimiter.
 * @param self Pointer to the String object.
 * @param delimiter Pointer to the Str delimiter.
 * @return Substring object.
 */
String string_split_3(String const *const self, Str const *const delimiter);

/**
 * @brief Split a String by another String delimiter.
 * @param self Pointer to the String object.
 * @param delimiter Pointer to the String delimiter.
 * @return Substring object.
 */
String string_split_4(String const *const self, String const *const delimiter);

/**
 * @brief Iterate the tokens of a String separated by a delimiter, without allocating.
 * @param self Pointer to the String object.
 * @param delimiter Delimiter separating tokens.
 * @param delimiter_size Size of the delimiter.
 * @param index Caller-owned iteration cursor. Set to 0 before the first call.
 * @param token_from Out: start index of the token.
 * @param token_size Out: byte length of the token.
 * @return true if a token was produced, false when iteration is complete.
 * @note An empty delimiter marks no split point, so the whole remaining string is
 *       returned as one final token. Splitting an empty self yields exactly one
 *       empty token, then reports iteration complete.
 */
bool string_split_next(String const *const self, char const *const delimiter, USize const delimiter_size, USize *const index, USize *const token_from, USize *const token_size);

/**
 * @brief Check whether a String starts with a C string prefix.
 * @param self Pointer to the String object.
 * @param data Pointer to the prefix C string.
 * @return true if self starts with data, false otherwise.
 */
bool string_starts_with_1(String const *const self, char const *const data);

/**
 * @brief Check whether a String starts with a prefix of a specified size.
 * @param self Pointer to the String object.
 * @param data Pointer to the prefix.
 * @param data_size Size of the prefix.
 * @return true if self starts with data, false otherwise.
 * @note A data_size of 0 matches every String, the empty String included: returns true.
 */
bool string_starts_with_2(String const *const self, char const *const data, USize const data_size);

/**
 * @brief Check whether a String starts with a Str prefix.
 * @param self Pointer to the String object.
 * @param data Pointer to the prefix Str.
 * @return true if self starts with data, false otherwise.
 */
bool string_starts_with_3(String const *const self, Str const *const data);

/**
 * @brief Check whether a String starts with another String prefix.
 * @param self Pointer to the String object.
 * @param data Pointer to the prefix String.
 * @return true if self starts with data, false otherwise.
 */
bool string_starts_with_4(String const *const self, String const *const data);

/**
 * @brief Convert a String to a floating-point number.
 * @param self Pointer to the String object.
 * @return Parsed floating-point value, or 0 on error.
 */
FSize string_to_numbers_float(String const *const self);

/**
 * @brief Convert a String to a signed integer.
 * @param self Pointer to the String object.
 * @return Parsed signed integer value, or 0 on error.
 */
ISize string_to_numbers_int(String const *const self);

/**
 * @brief Convert a String to an unsigned integer.
 * @param self Pointer to the String object.
 * @return Parsed unsigned integer value, or 0 on error.
 */
USize string_to_numbers_uint(String const *const self);

/**
 * @brief Trim whitespace in place.
 * @param self Pointer to the String object.
 */
void string_trim(String *const self);

/**
 * @brief Uninitialize a String, freeing its resources.
 * @param self Pointer to the String object to uninitialize.
 */
void string_uninit(String *const self);

/**
 * @brief Convert a String to uppercase.
 * @param self Pointer to the String object.
 */
void string_upper(String *const self);

/**
 * @brief Word-wrap a String to a column width, returning a new owned String.
 *        Greedy reflow (see char_wrap_2): words re-joined with single spaces, a newline
 *        inserted before any word that would overflow `width`; width is a byte count.
 * @param self Source String. Must not be nullptr.
 * @param width Maximum line width in bytes. Must be non-zero.
 * @return A newly-initialized String holding the wrapped text; release with string_uninit.
 */
String string_wrap(String const *const self, USize const width);

#endif // CONTAINER_STRING_H