/*
 * str.h - Canonical string buffer (Str) utilities for the C Libraries Framework
 *
 * Features:
 *   - Flexible, error-checked string buffer abstraction (Str)
 *   - Arena and standard allocation support
 *   - Rich API for add, remove, slice, repeat, compare, copy, and more
 *   - Canonical memory ownership and free function
 *
 * Usage Example:
 *   @code
 *   Str *s = str_new_2("hello");
 *   str_add_last_1(s, " world");
 *   // ... use s ...
 *   str_delete(&s); // Always free when done
 *   @endcode
 *
 * Error Handling:
 *   All functions check for null pointers and invalid arguments. If invalid, the function logs an error and returns early (or returns nullptr/0/false as appropriate).
 *
 * Thread Safety:
 *   Not thread-safe. Caller must synchronize if used from multiple threads.
 *
 * Memory Ownership:
 *   - Functions returning `Str *const` allocate new heap memory. Caller must free with str_delete().
 *   - Functions returning `Str` by value do not allocate; ownership remains with the caller.
 *   - Functions that modify Str in place expect the caller to manage memory.
 *   - The canonical free function for heap-allocated Str is str_delete().
 */
#ifndef CONTAINER_STRBUF_H
#define CONTAINER_STRBUF_H

// === Includes ===
#include <char/char.h>

// === Typedefs ===
/**
 * @brief String buffer abstraction for dynamic and arena-backed strings.
 *
 * A Str is either an OWNER or a VIEW, and `owned` is what tells them apart.
 * str_init_2/str_init_3 (and their arena twins) build a VIEW over memory the
 * caller supplies - possibly a string literal or a stack buffer - and never
 * release it. The copying and producing constructors (str_init_static,
 * str_from_replace_*, str_from_trim, str_format, str_repeat, str_slice*,
 * str_move_*) build an OWNER, and str_uninit releases only those.
 *
 * Ownership is tracked explicitly rather than inferred from `size` or from
 * `data != nullptr`: neither can distinguish the two cases, so before this
 * field existed str_uninit on a view handed a literal to free().
 *
 * The default is false, so a CONSTRUCTOR that forgets to set it yields a view,
 * which leaks rather than double-frees. That guarantee does NOT extend to the
 * mutating functions: str_add_* and str_remove replace the buffer and release
 * the old one, so they must consult `owned` before releasing or they free the
 * caller's memory. Any new function that releases self->data has to check it.
 *
 * A view must be over WRITABLE memory if it is passed to a mutator - str_lower,
 * str_upper, str_reverse, str_fill, str_erase and str_replace_* all write
 * through `data` in place, so a view over a string literal is a segfault there.
 * str_init_3 takes `char *` rather than `char const *` for that reason.
 *
 * Str is a VALUE type carrying an ownership flag, so copying an owner duplicates
 * the claim: `Str b = a;` leaves two Strs both believing they must release the
 * same buffer, and uninit-ing both is a double free. Pass owners by pointer, or
 * hand ownership over explicitly with str_move_3, which clears the source.
 *
 * `allocator` is part of the contract too, not just `owned`: a Str must be
 * released through the SAME allocator its buffer was borrowed from. A function
 * that produces a Str from an arena-backed one has to carry the arena across
 * (str_alloc_init_3, not str_init_3), or str_uninit sends arena memory to free().
 */
typedef struct {
#ifdef ARENA_IMPLEMENTATION
    Arena *allocator; /**< Arena allocator if used */
#endif // ARENA_IMPLEMENTATION
    char *data;       /**< Pointer to string data */
    USize size;       /**< Size of the string (bytes) */
    bool owned;       /**< True when this Str owns data and str_uninit must release it */
} Str;

// === Public API ===
#ifdef ARENA_IMPLEMENTATION
/**
 * @brief Create Str from a floating-point number using arena allocator.
 * @param number Floating-point value.
 * @param allocator Arena allocator to use.
 * @return Str by value.
 */
Str str_alloc_from_numbers_float_1(FSize const number, Arena *const allocator);
/**
 * @brief Create Str from a floating-point number with precision using arena allocator.
 * @param number Floating-point value.
 * @param precision Number of digits after the decimal point.
 * @param allocator Arena allocator to use.
 * @return Str by value.
 */
Str str_alloc_from_numbers_float_2(FSize const number, U8 const precision, Arena *const allocator);
/**
 * @brief Create Str from integer using arena allocator.
 * @param number Integer value.
 * @param allocator Arena allocator to use.
 * @return Str by value. Caller does not free result.
 */
Str str_alloc_from_numbers_int_1(ISize const number, Arena *const allocator);
/**
 * @brief Create Str from integer with padding using arena allocator.
 * @param number Integer value.
 * @param padding Number of padding characters.
 * @param allocator Arena allocator to use.
 * @return Str by value. Caller does not free result.
 */
Str str_alloc_from_numbers_int_2(ISize const number, U8 const padding, Arena *const allocator);
/**
 * @brief Create Str from unsigned integer using arena allocator.
 * @param number Unsigned integer value.
 * @param allocator Arena allocator to use.
 * @return Str by value. Caller does not free result.
 */
Str str_alloc_from_numbers_uint_1(USize const number, Arena *const allocator);
/**
 * @brief Create Str from unsigned integer with padding using arena allocator.
 * @param number Unsigned integer value.
 * @param padding Number of padding characters.
 * @param allocator Arena allocator to use.
 * @return Str by value. Caller does not free result.
 */
Str str_alloc_from_numbers_uint_2(USize const number, U8 const padding, Arena *const allocator);
/**
 * @brief Initialize empty Str using arena allocator.
 * @param allocator Arena allocator to use.
 * @return Str by value.
 */
Str str_alloc_init_1(Arena *const allocator);
/**
 * @brief Initialize Str from data using arena allocator.
 * @param data Pointer to data.
 * @param allocator Arena allocator to use.
 * @return Str by value.
 */
Str str_alloc_init_2(char const *const data, Arena *const allocator);
/**
 * @brief Initialize Str from data and size using arena allocator.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @param allocator Arena allocator to use.
 * @return Str by value.
 */
Str str_alloc_init_3(char const *const data, USize const data_size, Arena *const allocator);
/**
 * @brief Initialize Str from another Str using arena allocator.
 * @param data Pointer to source Str.
 * @param allocator Arena allocator to use.
 * @return Str by value.
 */
Str str_alloc_init_4(Str const *const data, Arena *const allocator);
/**
 * @brief Initialize static Str from data and size using arena allocator.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @param allocator Arena allocator to use.
 * @return Str by value.
 */
Str str_alloc_init_static(char const *const data, USize const data_size, Arena *const allocator);

/**
 * @brief Create an arena-backed copy of Str with find replaced by replace.
 * @param self Source Str.
 * @param find C-string to replace.
 * @param replace Replacement C-string.
 * @param allocator Arena allocator to use.
 * @return Str by value.
 */
Str str_alloc_from_replace_1(Str const *const self, char const *const find, char const *const replace, Arena *const allocator);
/**
 * @brief Create an arena-backed copy of Str with find (of given size) replaced by replace.
 * @param self Source Str.
 * @param find Data to replace.
 * @param find_size Size of find.
 * @param replace Replacement data.
 * @param replace_size Size of replace.
 * @param allocator Arena allocator to use.
 * @return Str by value.
 * @note A find_size of 0 matches nothing, so the result is a verbatim copy of self.
 */
Str str_alloc_from_replace_2(Str const *const self, char const *const find, USize const find_size, char const *const replace, USize const replace_size, Arena *const allocator);
/**
 * @brief Join an array of Str with a C-string separator using arena allocator.
 * @param parts Array of Str pointers.
 * @param count Number of Str in parts.
 * @param separator Separator placed between parts.
 * @param allocator Arena allocator to use.
 * @return Str by value.
 */
Str str_alloc_join_1(Str const *const *const parts, USize const count, char const *const separator, Arena *const allocator);
/**
 * @brief Join an array of Str with a separator of given size using arena allocator.
 * @param parts Array of Str pointers.
 * @param count Number of Str in parts.
 * @param separator Separator placed between parts.
 * @param separator_size Size of separator.
 * @param allocator Arena allocator to use.
 * @return Str by value.
 */
Str str_alloc_join_2(Str const *const *const parts, USize const count, char const *const separator, USize const separator_size, Arena *const allocator);
/**
 * @brief Create an arena-backed trimmed copy of a Str.
 * @param self Source Str.
 * @param allocator Arena allocator to use.
 * @return Trimmed Str copy.
 */
Str str_alloc_from_trim(Str const *const self, Arena *const allocator);

/**
 * @brief Trim whitespace in place using an arena allocator.
 * @param self Pointer to Str. Modified in place.
 * @param allocator Arena allocator to use.
 */
void str_alloc_trim(Str *const self, Arena *const allocator);

/**
 * @brief Allocate new Str on heap using arena allocator.
 * @param allocator Arena allocator to use.
 * @return Pointer to new Str. Caller must free with str_delete().
 */
Str* str_alloc_new_1(Arena *const allocator);
/**
 * @brief Allocate new Str from data using arena allocator.
 * @param data Pointer to data.
 * @param allocator Arena allocator to use.
 * @return Pointer to new Str. Caller must free with str_delete().
 */
Str* str_alloc_new_2(char const *const data, Arena *const allocator);
/**
 * @brief Allocate new Str from data and size using arena allocator.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @param allocator Arena allocator to use.
 * @return Pointer to new Str. Caller must free with str_delete().
 */
Str* str_alloc_new_3(char const *const data, USize const data_size, Arena *const allocator);
/**
 * @brief Allocate new Str from another Str using arena allocator.
 * @param data Pointer to source Str.
 * @param allocator Arena allocator to use.
 * @return Pointer to new Str. Caller must free with str_delete().
 */
Str* str_alloc_new_4(Str const *const data, Arena *const allocator);
/**
 * @brief Allocate new static Str from data and size using arena allocator.
 * @param data Pointer to data.
 * @param data_size Size of data.
 * @param allocator Arena allocator to use.
 * @return Pointer to new Str. Caller must free with str_delete().
 */
Str* str_alloc_new_static(char const *const data, USize const data_size, Arena *const allocator);
#endif // ARENA_IMPLEMENTATION

/**
 * @brief Add data at index. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to data to add.
 * @param index Index at which to add data.
 */
void str_add_1(Str *const self, char const *const data, USize const index);
/**
 * @brief Add data of given size at index. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to data to add.
 * @param data_size Size of data to add.
 * @param index Index at which to add data.
 */
void str_add_2(Str *const self, char const *const data, USize const data_size, USize const index);
/**
 * @brief Add another Str at index. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to source Str.
 * @param index Index at which to add data.
 */
void str_add_3(Str *const self, Str const *const data, USize const index);
/**
 * @brief Add data to beginning. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to data to add.
 */
void str_add_first_1(Str *const self, char const *const data);
/**
 * @brief Add data of given size to beginning. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to data to add.
 * @param data_size Size of data to add.
 */
void str_add_first_2(Str *const self, char const *const data, USize const data_size);
/**
 * @brief Add another Str to beginning. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to source Str.
 */
void str_add_first_3(Str *const self, Str const *const data);
/**
 * @brief Add data to end. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to data to add.
 */
void str_add_last_1(Str *const self, char const *const data);
/**
 * @brief Add data of given size to end. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to data to add.
 * @param data_size Size of data to add.
 */
void str_add_last_2(Str *const self, char const *const data, USize const data_size);
/**
 * @brief Add another Str to end. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to source Str.
 */
void str_add_last_3(Str *const self, Str const *const data);
/**
 * @brief Get character at index.
 * @param self Pointer to Str.
 * @param index Index of character to retrieve.
 * @return Character at index.
 */
char str_at(Str const *const self, USize const index);
/**
 * @brief Clear Str (set to empty). Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 */
void str_uninit(Str *const self);
/**
 * @brief Compare Str to C-string for equality.
 * @param self Pointer to Str.
 * @param data Pointer to C-string.
 * @return true if equal, false otherwise.
 */
bool str_compare_equal_1(Str const *const self, char const *const data);
/**
 * @brief Compare Str to C-string (with size) for equality.
 * @param self Pointer to Str.
 * @param data Pointer to C-string.
 * @param data_size Size of C-string.
 * @return true if equal, false otherwise.
 */
bool str_compare_equal_2(Str const *const self, char const *const data, USize const data_size);
/**
 * @brief Compare two Str for equality.
 * @param self Pointer to Str.
 * @param data Pointer to other Str.
 * @return true if equal, false otherwise.
 */
bool str_compare_equal_3(Str const *const self, Str const *const data);
/**
 * @brief Timing-safe (constant-time) equality of Str and a C-string. Use it to
 *        compare secrets; folds every byte with no early exit.
 * @param self Pointer to Str.
 * @param data Pointer to C-string.
 * @return true if equal, false otherwise.
 */
bool str_compare_equal_comptime_1(Str const *const self, char const *const data);
/**
 * @brief Timing-safe (constant-time) equality of Str and a sized C-string.
 * @param self Pointer to Str.
 * @param data Pointer to C-string.
 * @param data_size Size of C-string.
 * @return true if equal, false otherwise.
 */
bool str_compare_equal_comptime_2(Str const *const self, char const *const data, USize const data_size);
/**
 * @brief Timing-safe (constant-time) equality of two Str.
 * @param self Pointer to Str.
 * @param data Pointer to other Str.
 * @return true if equal, false otherwise.
 */
bool str_compare_equal_comptime_3(Str const *const self, Str const *const data);
/**
 * @brief Compare Str to C-string for case-insensitive equality.
 * @param self Pointer to Str.
 * @param data Pointer to C-string.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool str_compare_iequal_1(Str const *const self, char const *const data);
/**
 * @brief Compare Str to C-string (with size) for case-insensitive equality.
 * @param self Pointer to Str.
 * @param data Pointer to C-string.
 * @param data_size Size of C-string.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool str_compare_iequal_2(Str const *const self, char const *const data, USize const data_size);
/**
 * @brief Compare two Str for case-insensitive equality.
 * @param self Pointer to Str.
 * @param data Pointer to other Str.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool str_compare_iequal_3(Str const *const self, Str const *const data);
/**
 * @brief Timing-safe case-insensitive equality of Str and a C-string. Use it to
 *        compare secrets; folds every byte with no early exit.
 * @param self Pointer to Str.
 * @param data Pointer to C-string.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool str_compare_iequal_comptime_1(Str const *const self, char const *const data);
/**
 * @brief Timing-safe case-insensitive equality of Str and a sized C-string.
 * @param self Pointer to Str.
 * @param data Pointer to C-string.
 * @param data_size Size of C-string.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool str_compare_iequal_comptime_2(Str const *const self, char const *const data, USize const data_size);
/**
 * @brief Timing-safe case-insensitive equality of two Str.
 * @param self Pointer to Str.
 * @param data Pointer to other Str.
 * @return true if equal ignoring ASCII case, false otherwise.
 */
bool str_compare_iequal_comptime_3(Str const *const self, Str const *const data);
/**
 * @brief Check whether a C-string occurs anywhere in Str.
 * @param self Pointer to Str.
 * @param data Pointer to C-string to search for.
 * @return true if data occurs in self, false otherwise.
 */
bool str_contains_1(Str const *const self, char const *const data);
/**
 * @brief Check whether data of given size occurs anywhere in Str.
 * @param self Pointer to Str.
 * @param data Pointer to data to search for.
 * @param data_size Size of data.
 * @return true if data occurs in self, false otherwise.
 * @note A data_size of 0 occurs inside every Str, the empty Str included: returns true.
 */
bool str_contains_2(Str const *const self, char const *const data, USize const data_size);
/**
 * @brief Check whether another Str occurs anywhere in Str.
 * @param self Pointer to Str.
 * @param data Pointer to Str to search for.
 * @return true if data occurs in self, false otherwise.
 */
bool str_contains_3(Str const *const self, Str const *const data);
/**
 * @brief Copy C-string into Str. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to C-string.
 */
void str_copy_1(Str *const self, char const *const data);
/**
 * @brief Copy C-string of given size into Str. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to C-string.
 * @param data_size Size of C-string.
 */
void str_copy_2(Str *const self, char const *const data, USize const data_size);
/**
 * @brief Copy another Str into Str. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to source Str.
 */
void str_copy_3(Str *const self, Str const *const data);
/**
 * @brief Delete Str and free memory. Canonical free function for heap-allocated Str.
 * @param self Pointer to Str pointer. After this call, *self is nullptr.
 * @note Only use on Str allocated with str_new_* or str_alloc_new_*. Safe to call on nullptr.
 */
void str_delete(Str **const self);
/**
 * @brief Check if Str is empty.
 * @param self Pointer to Str.
 * @return true if empty, false otherwise.
 */
bool str_empty(Str const *const self);
/**
 * @brief Check whether Str ends with a C-string suffix.
 * @param self Pointer to Str.
 * @param data Pointer to suffix C-string.
 * @return true if self ends with data, false otherwise.
 */
bool str_ends_with_1(Str const *const self, char const *const data);
/**
 * @brief Check whether Str ends with a suffix of given size.
 * @param self Pointer to Str.
 * @param data Pointer to suffix.
 * @param data_size Size of suffix.
 * @return true if self ends with data, false otherwise.
 * @note A data_size of 0 matches every Str, the empty Str included: returns true.
 */
bool str_ends_with_2(Str const *const self, char const *const data, USize const data_size);
/**
 * @brief Check whether Str ends with another Str suffix.
 * @param self Pointer to Str.
 * @param data Pointer to suffix Str.
 * @return true if self ends with data, false otherwise.
 */
bool str_ends_with_3(Str const *const self, Str const *const data);
/**
 * @brief Erase range from Str. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param from Start index (inclusive).
 * @param to End index (exclusive).
 */
void str_erase(Str *const self, USize const from, USize const to);
/**
 * @brief Fill Str with a character. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param c Character to fill with.
 */
void str_fill(Str *const self, char const c);
/**
 * @brief Find data in Str starting at index.
 * @param self Pointer to Str.
 * @param self_index Index to start searching from.
 * @param data Pointer to data to search for.
 * @return Index of first occurrence, or (USize)-1 if not found.
 */
USize str_find_1(Str const *const self, USize const self_index, char const *const data);
/**
 * @brief Find data of given size in Str starting at index.
 * @param self Pointer to Str.
 * @param self_index Index to start searching from.
 * @param data Pointer to data to search for.
 * @param data_size Size of data to search for.
 * @return Index of first occurrence, or (USize)-1 if not found.
 * @note A data_size of 0 is found at self_index (the search origin); a non-empty
 *       data searched in an empty self returns (USize)-1.
 */
USize str_find_2(Str const *const self, USize const self_index, char const *const data, USize const data_size);
/**
 * @brief Find another Str in Str starting at index.
 * @param self Pointer to Str.
 * @param self_index Index to start searching from.
 * @param data Pointer to Str to search for.
 * @return Index of first occurrence, or (USize)-1 if not found.
 */
USize str_find_3(Str const *const self, USize const self_index, Str const *const data);
/**
 * @brief Find the first index in Str matching any character of a set.
 * @param self Pointer to Str.
 * @param set Pointer to set of characters to match.
 * @return Index of first matching character, or (USize)-1 if none match.
 */
USize str_find_any_1(Str const *const self, char const *const set);
/**
 * @brief Find the first index in Str matching any character of a set of given size.
 * @param self Pointer to Str.
 * @param set Pointer to set of characters to match.
 * @param set_size Number of characters in set.
 * @return Index of first matching character, or (USize)-1 if none match.
 * @note A set_size of 0 holds no candidate character, so nothing matches: returns (USize)-1.
 */
USize str_find_any_2(Str const *const self, char const *const set, USize const set_size);
/**
 * @brief Count occurrences of data in Str.
 * @param self Pointer to Str.
 * @param data Pointer to data to count.
 * @return Number of occurrences.
 */
USize str_find_count_1(Str const *const self, char const *const data);
/**
 * @brief Count occurrences of data of given size in Str.
 * @param self Pointer to Str.
 * @param data Pointer to data to count.
 * @param data_size Size of data to count.
 * @return Number of occurrences.
 * @note A data_size of 0 counts as 0 occurrences, deliberately not one match per gap as in
 *       Python: the replace family sizes its output buffer from this count, so a positive
 *       answer would splice a replacement into every gap.
 */
USize str_find_count_2(Str const *const self, char const *const data, USize const data_size);
/**
 * @brief Check whether a C-string exists in Str.
 * @param self Pointer to Str.
 * @param data Pointer to data to check for.
 * @return true if data exists in self, false otherwise.
 */
bool str_find_exists_1(Str const *const self, char const *const data);
/**
 * @brief Check whether data of given size exists in Str.
 * @param self Pointer to Str.
 * @param data Pointer to data to check for.
 * @param data_size Size of data.
 * @return true if data exists in self, false otherwise.
 * @note A data_size of 0 exists inside every Str, the empty Str included: returns true.
 */
bool str_find_exists_2(Str const *const self, char const *const data, USize const data_size);
/**
 * @brief Check whether another Str exists in Str.
 * @param self Pointer to Str.
 * @param data Pointer to Str to check for.
 * @return true if data exists in self, false otherwise.
 */
bool str_find_exists_3(Str const *const self, Str const *const data);
/**
 * @brief Find data in Str in reverse starting at index.
 * @param self Pointer to Str.
 * @param self_index Index to start searching from.
 * @param data Pointer to data to search for.
 * @return Index of last occurrence, or (USize)-1 if not found.
 */
USize str_find_reverse_1(Str const *const self, USize const self_index, char const *const data);
/**
 * @brief Find data of given size in Str in reverse starting at index.
 * @param self Pointer to Str.
 * @param self_index Index to start searching from.
 * @param data Pointer to data to search for.
 * @param data_size Size of data to search for.
 * @return Index of last occurrence, or (USize)-1 if not found.
 * @note Mirrors str_find_2: a data_size of 0 is found at self->size (the far end),
 *       not at self_index.
 */
USize str_find_reverse_2(Str const *const self, USize const self_index, char const *const data, USize const data_size);
/**
 * @brief Create a Str from a printf-style format string.
 * @param format Format string.
 * @param ... Format arguments.
 * @return Str by value. Caller must free data with str_uninit() or str_delete().
 */
Str str_format(char const *const format, ...);
/**
 * @brief Create Str from a floating-point number.
 * @param number Floating-point value.
 * @return Str by value.
 */
Str str_from_numbers_float_1(FSize const number);
/**
 * @brief Create Str from a floating-point number with a given precision.
 * @param number Floating-point value.
 * @param precision Number of digits after the decimal point.
 * @return Str by value.
 */
Str str_from_numbers_float_2(FSize const number, U8 const precision);
/**
 * @brief Create Str from integer.
 * @param number Integer value.
 * @return Str by value.
 */
Str str_from_numbers_int_1(ISize const number);
/**
 * @brief Create Str from integer with padding.
 * @param number Integer value.
 * @param padding Number of padding characters.
 * @return Str by value.
 */
Str str_from_numbers_int_2(ISize const number, U8 const padding);
/**
 * @brief Create Str from unsigned integer.
 * @param number Unsigned integer value.
 * @return Str by value.
 */
Str str_from_numbers_uint_1(USize const number);
/**
 * @brief Create Str from unsigned integer with padding.
 * @param number Unsigned integer value.
 * @param padding Number of padding characters.
 * @return Str by value.
 */
Str str_from_numbers_uint_2(USize const number, U8 const padding);
/**
 * @brief Get pointer to Str data.
 * @param self Pointer to Str.
 * @return Pointer to data.
 */
char* str_get_data(Str const *const self);
/**
 * @brief Get the size of Str.
 * @param self Pointer to Str.
 * @return Pointer to size.
 */
USize str_get_size(Str const *const self);
/**
 * @brief Initialize empty Str.
 * @return Str by value.
 */
Str str_init_1(void);
/**
 * @brief Initialize Str from C-string.
 * @param data Pointer to C-string.
 * @return Str by value.
 */
Str str_init_2(char *const data);
/**
 * @brief Initialize Str from C-string and size.
 * @param data Pointer to C-string.
 * @param data_size Size of C-string.
 * @return Str by value.
 */
Str str_init_3(char *const data, USize const data_size);
/**
 * @brief Initialize Str from another Str.
 * @param data Pointer to source Str.
 * @return Str by value.
 */
Str str_init_4(Str const *const data);
/**
 * @brief Initialize static Str from C-string and size.
 * @param data Pointer to C-string.
 * @param data_size Size of C-string.
 * @return Str by value.
 */
Str str_init_static(char const *const data, USize const data_size);

/**
 * @brief Create a copy of Str with every occurrence of find replaced by replace.
 * @param self Source Str.
 * @param find C-string to replace.
 * @param replace Replacement C-string.
 * @return Str by value. Caller must free data with str_uninit() or str_delete().
 */
Str str_from_replace_1(Str const *const self, char const *const find, char const *const replace);
/**
 * @brief Create a copy of Str with every occurrence of find (of given size) replaced by replace.
 * @param self Source Str.
 * @param find Data to replace.
 * @param find_size Size of find.
 * @param replace Replacement data.
 * @param replace_size Size of replace.
 * @return Str by value. Caller must free data with str_uninit() or str_delete().
 * @note A find_size of 0 matches nothing, so the result is a verbatim copy of self.
 */
Str str_from_replace_2(Str const *const self, char const *const find, USize const find_size, char const *const replace, USize const replace_size);
/**
 * @brief Create a trimmed copy of a Str.
 * @param self Source Str.
 * @return Trimmed Str copy.
 */
Str str_from_trim(Str const *const self);

/**
 * @brief Join an array of Str with a C-string separator.
 * @param parts Array of Str pointers.
 * @param count Number of Str in parts.
 * @param separator Separator placed between parts.
 * @return Str by value. Caller must free data with str_uninit() or str_delete().
 */
Str str_join_1(Str const *const *const parts, USize const count, char const *const separator);
/**
 * @brief Join an array of Str with a separator of given size.
 * @param parts Array of Str pointers.
 * @param count Number of Str in parts.
 * @param separator Separator placed between parts.
 * @param separator_size Size of separator.
 * @return Str by value. Caller must free data with str_uninit() or str_delete().
 */
Str str_join_2(Str const *const *const parts, USize const count, char const *const separator, USize const separator_size);
/**
 * @brief Convert Str to lowercase in place.
 * @param self Pointer to Str. Modified in place.
 */
void str_lower(Str *const self);
/**
 * @brief Move C-string data into Str. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to C-string pointer. Set to nullptr after move.
 */
void str_move_1(Str *const self, char **const data);
/**
 * @brief Move C-string data of given size into Str. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to C-string pointer. Set to nullptr after move.
 * @param data_size Size of C-string.
 * @note The buffer must come from the SAME allocator this object was built with - a
 *       bare pointer carries no provenance, so the release at uninit goes through
 *       self->allocator whatever the buffer's real origin was. Moving a heap buffer
 *       into an arena-backed object (or the reverse) is a wrong-allocator release.
       The object-taking str_move_3 / string_move_3 / string_move_4 forms do NOT
 *       solve this: `allocator` also records where the STRUCT was borrowed from, so
 *       they cannot adopt the source's without breaking *_delete. They refuse to
 *       cross allocators instead - both objects must share one.
 */
void str_move_2(Str *const self, char **const data, USize const data_size);
/**
 * @brief Move another Str into Str. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to Str pointer. Set to nullptr after move.
 */
void str_move_3(Str *const self, Str **const data);
/**
 * @brief Allocate new empty Str on heap. Caller must free with str_delete().
 * @return Pointer to new Str.
 */
Str* str_new_1(void);
/**
 * @brief Allocate new Str from C-string. Caller must free with str_delete().
 * @param data Pointer to C-string.
 * @return Pointer to new Str.
 */
Str* str_new_2(char *const data);
/**
 * @brief Allocate new Str from C-string and size. Caller must free with str_delete().
 * @param data Pointer to C-string.
 * @param data_size Size of C-string.
 * @return Pointer to new Str.
 */
Str* str_new_3(char *const data, USize const data_size);
/**
 * @brief Allocate new Str from another Str. Caller must free with str_delete().
 * @param data Pointer to source Str.
 * @return Pointer to new Str.
 */
Str* str_new_4(Str const *const data);
/**
 * @brief Allocate new static Str from C-string and size. Caller must free with str_delete().
 * @param data Pointer to C-string.
 * @param data_size Size of C-string.
 * @return Pointer to new Str.
 */
Str* str_new_static(char const *const data, USize const data_size);
/**
 * @brief Print Str with optional logging.
 * @param self Pointer to Str.
 * @param data Label or message to print.
 * @param log If true, print with log metadata.
 */
void str_print(Str const *const self, char const *const data, bool const log);
/**
 * @brief Remove character at index. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param index Index of character to remove.
 */
void str_remove(Str *const self, USize const index);
/**
 * @brief Repeat Str contents a number of times. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param count Number of repetitions.
 */
void str_repeat(Str *const self, USize const count);
/**
 * @brief Replace data at index. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to data to copy from.
 * @param index Index at which to replace.
 */
void str_replace_1(Str *const self, char const *const data, USize const index);
/**
 * @brief Replace data of given size at index. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to data to copy from.
 * @param data_size Size of data to copy.
 * @param index Index at which to replace.
 */
void str_replace_2(Str *const self, char const *const data, USize const data_size, USize const index);
/**
 * @brief Replace with another Str at index. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param data Pointer to source Str.
 * @param index Index at which to replace.
 */
void str_replace_3(Str *const self, Str const *const data, USize const index);
/**
 * @brief Reverse Str contents in place.
 * @param self Pointer to Str. Modified in place.
 */
void str_reverse(Str *const self);
/**
 * @brief Set Str size. Modifies self in place.
 * @param self Pointer to Str. Modified in place.
 * @param size New size to set.
 */
void str_set_size(Str *const self, USize const size);
/**
 * @brief Create slice of Str from index.
 * @param self Pointer to Str.
 * @param index Index to start slice.
 * @return Str by value.
 */
Str str_slice(Str const *const self, USize const index);
/**
 * @brief Create slice of Str from range.
 * @param self Pointer to Str.
 * @param from Start index (inclusive).
 * @param to End index (exclusive).
 * @return Str by value.
 */
Str str_slice_range(Str const *const self, USize const from, USize const to);
/**
 * @brief Split Str by delimiter.
 * @param self Pointer to Str.
 * @param delimiter Pointer to delimiter string.
 * @return Str by value.
 */
Str str_split_1(Str const *const self, char const *const delimiter);
/**
 * @brief Split Str by delimiter of given size.
 * @param self Pointer to Str.
 * @param delimiter Pointer to delimiter string.
 * @param delimiter_size Size of delimiter.
 * @return Str by value.
 * @note An empty delimiter marks no split point, so the whole self is returned as
 *       one token. Splitting an empty self yields one empty token.
 */
Str str_split_2(Str const *const self, char const *const delimiter, USize const delimiter_size);
/**
 * @brief Split Str by another Str delimiter.
 * @param self Pointer to Str.
 * @param delimiter Pointer to delimiter Str.
 * @return Str by value.
 */
Str str_split_3(Str const *const self, Str const *const delimiter);

/**
 * @brief Iterate the tokens of Str separated by a delimiter, without allocating.
 * @param self Pointer to Str.
 * @param delimiter Delimiter separating tokens.
 * @param delimiter_size Size of delimiter.
 * @param index Caller-owned iteration cursor. Set to 0 before the first call.
 * @param token_from Out: start index of the token.
 * @param token_size Out: byte length of the token.
 * @return true if a token was produced, false when iteration is complete.
 * @note An empty delimiter marks no split point, so the whole remaining string is
 *       returned as one final token. Splitting an empty self yields exactly one
 *       empty token, then reports iteration complete.
 */
bool str_split_next(Str const *const self, char const *const delimiter, USize const delimiter_size, USize *const index, USize *const token_from, USize *const token_size);
/**
 * @brief Check whether Str starts with a C-string prefix.
 * @param self Pointer to Str.
 * @param data Pointer to prefix C-string.
 * @return true if self starts with data, false otherwise.
 */
bool str_starts_with_1(Str const *const self, char const *const data);
/**
 * @brief Check whether Str starts with a prefix of given size.
 * @param self Pointer to Str.
 * @param data Pointer to prefix.
 * @param data_size Size of prefix.
 * @return true if self starts with data, false otherwise.
 * @note A data_size of 0 matches every Str, the empty Str included: returns true.
 */
bool str_starts_with_2(Str const *const self, char const *const data, USize const data_size);
/**
 * @brief Check whether Str starts with another Str prefix.
 * @param self Pointer to Str.
 * @param data Pointer to prefix Str.
 * @return true if self starts with data, false otherwise.
 */
bool str_starts_with_3(Str const *const self, Str const *const data);
/**
 * @brief Convert Str to a floating-point number.
 * @param self Pointer to Str.
 * @return Parsed floating-point value, or 0 on error.
 */
FSize str_to_numbers_float(Str const *const self);
/**
 * @brief Convert Str to a signed integer.
 * @param self Pointer to Str.
 * @return Parsed signed integer value, or 0 on error.
 */
ISize str_to_numbers_int(Str const *const self);
/**
 * @brief Convert Str to an unsigned integer.
 * @param self Pointer to Str.
 * @return Parsed unsigned integer value, or 0 on error.
 */
USize str_to_numbers_uint(Str const *const self);
/**
 * @brief Trim whitespace in place.
 * @param self Pointer to Str. Modified in place.
 */
void str_trim(Str *const self);

/**
 * @brief Convert Str to uppercase in place.
 * @param self Pointer to Str. Modified in place.
 */
void str_upper(Str *const self);

#endif // CONTAINER_STRBUF_H
