/*
 * string.c - Implementation of dynamic string container for the C Libraries Framework
 *
 * Features:
 *   - Dynamic, growable string with arena or heap allocation
 *   - Multiple initialization, copy, and manipulation functions
 *   - Error checking, logging, and TraceLog integration
 *
 * Usage Example:
 *   @code
 *   String s = string_init_1();
 *   string_add_last_1(&s, "hello");
 *   string_print(&s, "example", false);
 *   string_uninit(&s);
 *   @endcode
 *
 * Error Handling:
 *   All functions check for null pointers and invalid arguments. If invalid, the function returns early and logs an error.
 *
 * Thread Safety:
 *   Not thread-safe. Caller must synchronize if used from multiple threads.
 *
 * See string.h for API documentation and usage details.
 */
#include <container/string/string.h>

#define STRING_GROWTH_FACTOR 2

// === Static/Internal Functions ===
#ifdef ARENA_IMPLEMENTATION
static String _string_adopt(char *const data, USize const data_size, Arena *const allocator)
#else
static String _string_adopt(char *const data, USize const data_size)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

    /* Takes ownership of a buffer this module just allocated. string_init_4 is the
     * BORROWING constructor, so a producing function must not use it for its own
     * result: the flag would say view and the buffer would never be released. */
#ifdef ARENA_IMPLEMENTATION
    String string = allocator != nullptr
        ? string_alloc_init_4(data, data_size, allocator)
        : string_init_4(data, data_size);
#else
    String string = string_init_4(data, data_size);
#endif // ARENA_IMPLEMENTATION

    string.owned = true;

    trace_log_pop();

    return string;
}

#ifdef ARENA_IMPLEMENTATION
static String _string_from_numbers_int(ISize const number, U8 const padding, Arena *allocator)
#else
static String _string_from_numbers_int(ISize const number, U8 const padding)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

    /* Ported from _str_from_numbers_int. The previous walk here searched for the
     * first power of ten above number and then emitted j = 0..i INCLUSIVE, so it produced
     * one digit too many (4096 -> "40966", 5 -> "55"), divided by (exp / 10) == 0 when
     * number was 0, had no negative path, and never wrote a terminator. It was unreachable
     * while the heap path aborted on a nullptr allocator; _string_adopt made it reachable. */
    bool const negative = number < 0;
    USize const magnitude = negative ? (USize) (-(number + 1)) + 1 : (USize) number;
    USize digits = 1;
    USize scale = 1;

    while (magnitude / scale >= 10) {
        scale *= 10;
        digits += 1;
    }

    USize const sign_size = negative ? 1 : 0;
    USize const buffer_size = sign_size + padding + digits;

#ifdef ARENA_IMPLEMENTATION
    char *const buffer = allocator_borrow(buffer_size + CHAR_END_CHARACTER, allocator);
#else
    char *const buffer = allocator_borrow(buffer_size + CHAR_END_CHARACTER);
#endif // ARENA_IMPLEMENTATION

    error_check_null(LOG_METADATA, "buffer", (void*) buffer);

    char_fill(buffer, buffer_size, '0');

    if (negative) {
        buffer[0] = '-';
    }

    USize remaining = magnitude;

    for (USize j = 0; j < digits; j += 1) {
        buffer[buffer_size - 1 - j] = (char) ('0' + remaining % 10);
        remaining /= 10;
    }

    // Unconditional on purpose: the buffer is sized with CHAR_END_CHARACTER above and
    // char_fill writes only the digit positions, so nothing else terminates it.
    buffer[buffer_size] = '\0';

#ifdef ARENA_IMPLEMENTATION
    String const string = _string_adopt(buffer, buffer_size, allocator);
#else
    String const string = _string_adopt(buffer, buffer_size);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return string;
}
#ifdef ARENA_IMPLEMENTATION
static String _string_from_numbers_uint(USize const number, U8 const padding, Arena *allocator)
#else
static String _string_from_numbers_uint(USize const number, U8 const padding)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

    /* Ported from _str_from_numbers_uint. The previous walk here searched for the
     * first power of ten above number and then emitted j = 0..i INCLUSIVE, so it produced
     * one digit too many (4096 -> "40966", 5 -> "55"), divided by (exp / 10) == 0 when
     * number was 0, had no negative path, and never wrote a terminator. It was unreachable
     * while the heap path aborted on a nullptr allocator; _string_adopt made it reachable. */
    USize const magnitude = number;
    USize digits = 1;
    USize scale = 1;

    while (magnitude / scale >= 10) {
        scale *= 10;
        digits += 1;
    }

    USize const sign_size = 0;
    USize const buffer_size = sign_size + padding + digits;

#ifdef ARENA_IMPLEMENTATION
    char *const buffer = allocator_borrow(buffer_size + CHAR_END_CHARACTER, allocator);
#else
    char *const buffer = allocator_borrow(buffer_size + CHAR_END_CHARACTER);
#endif // ARENA_IMPLEMENTATION

    error_check_null(LOG_METADATA, "buffer", (void*) buffer);

    char_fill(buffer, buffer_size, '0');

    USize remaining = magnitude;

    for (USize j = 0; j < digits; j += 1) {
        buffer[buffer_size - 1 - j] = (char) ('0' + remaining % 10);
        remaining /= 10;
    }

    // Unconditional on purpose: the buffer is sized with CHAR_END_CHARACTER above and
    // char_fill writes only the digit positions, so nothing else terminates it.
    buffer[buffer_size] = '\0';

#ifdef ARENA_IMPLEMENTATION
    String const string = _string_adopt(buffer, buffer_size, allocator);
#else
    String const string = _string_adopt(buffer, buffer_size);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return string;
}
#ifdef ARENA_IMPLEMENTATION
static String _string_init(Arena *allocator)
#else
static String _string_init(void)
#endif // ARENA_IMPLEMENTATION
{
    String string = DEFAULT_INITIALIZATION;

#ifdef ARENA_IMPLEMENTATION
    if (allocator != nullptr) {
        string.allocator = allocator;
    }
#endif // ARENA_IMPLEMENTATION

    return string;
}

#ifdef ARENA_IMPLEMENTATION
static void _string_uninit(String *const self, Arena *const allocator)
#else
static void _string_uninit(String *const self)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Keyed on the ownership flag: data != nullptr cannot tell an OWNER from a VIEW,
     * so it used to hand borrowed memory - an lws payload, a request's interior
     * buffer, a literal - straight to the allocator. The fields are cleared either
     * way so a released String never keeps a live-looking pointer. */
    if (self->owned && self->data != nullptr) {
#ifdef ARENA_IMPLEMENTATION
        allocator_release(self->data, allocator);
#else
        allocator_release(self->data);
#endif // ARENA_IMPLEMENTATION
    }

    self->capacity  = 0;
    self->data      = nullptr;
    self->size      = 0;
    self->owned     = false;

    trace_log_pop();
}

// === Arena-backed API ===
#ifdef ARENA_IMPLEMENTATION
String string_alloc_from_numbers_float_1(FSize const number, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    char buffer[128] = DEFAULT_INITIALIZATION;

    char_from_numbers_float_1(buffer, sizeof(buffer), number);

    String const string = string_alloc_init_static(buffer, char_length(buffer), allocator);

    trace_log_pop();

    return string;
}

String string_alloc_from_numbers_float_2(FSize const number, U8 const precision, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    char buffer[128] = DEFAULT_INITIALIZATION;

    char_from_numbers_float_2(buffer, sizeof(buffer), number, precision);

    String const string = string_alloc_init_static(buffer, char_length(buffer), allocator);

    trace_log_pop();

    return string;
}

String string_alloc_from_numbers_int_1(ISize const number, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    String const string = string_alloc_from_numbers_int_2(number, 0, allocator);

    trace_log_pop();

    return string;
}

String string_alloc_from_numbers_int_2(ISize const number, U8 const padding, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    String const string = _string_from_numbers_int(number, padding, allocator);

    trace_log_pop();

    return string;
}

String string_alloc_from_numbers_uint_1(USize const number, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    String const string = string_alloc_from_numbers_uint_2(number, 0, allocator);

    trace_log_pop();

    return string;
}

String string_alloc_from_numbers_uint_2(USize const number, U8 const padding, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    String const string = _string_from_numbers_uint(number, padding, allocator);

    trace_log_pop();

    return string;
}

String string_alloc_init_1(Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    String const string = _string_init(allocator);

    trace_log_pop();

    return string;
}

String string_alloc_init_2(USize const capacity, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    String string = _string_init(allocator);

    string.capacity = capacity;

    string.data = allocator_borrow(string.capacity, allocator);
    string.owned = true;

    trace_log_pop();

    return string;
}

String string_alloc_init_3(char *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    String const string = string_alloc_init_4(data, char_length(data), allocator);

    trace_log_pop();

    return string;
}

String string_alloc_init_4(char *const data, USize const data_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    /* A zero size yields a valid EMPTY String rather than aborting - mirrors
     * string_init_4. */
    String string = _string_init(allocator);

    /* A VIEW over caller memory - see the ownership note on String in string.h.
     * Producing functions inside this module use _string_adopt instead. */
    string.capacity    = data_size + CHAR_END_CHARACTER;
    string.data        = data;
    string.size        = data_size;
    string.owned       = false;

    trace_log_pop();

    return string;
}

String string_alloc_init_5(Str const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Routed through the COPYING constructor, matching string_alloc_init_6. Using the
     * adopting string_alloc_init_4 here made the String store the caller's pointer
     * without owning it: for an empty Str that pointer is a read-only "" literal that
     * string_uninit would then release, and for a non-empty one the Str and the String
     * both believe they own the same block. */
    String const string = string_alloc_init_static(data->size == 0 ? "" : data->data, data->size, allocator);

    trace_log_pop();

    return string;
}

String string_alloc_init_6(String const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    /* An empty data carries data->data == nullptr, which string_alloc_init_static
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    String const string = string_alloc_init_static(data_buffer, data->size, allocator);

    trace_log_pop();

    return string;
}

String string_alloc_init_static(char const *const data, USize const data_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    /* An empty source yields the plain empty String; string_alloc_init_2 rejects a
     * zero capacity, and String owns its buffer so there is nothing to copy. */
    if (data_size == 0) {
        String const empty = string_alloc_init_1(allocator);

        trace_log_pop();

        return empty;
    }

    String string   = string_alloc_init_2(data_size + CHAR_END_CHARACTER, allocator);
    string.size     = data_size;

    char_copy_3(string.data, string.capacity, data, data_size);

    // Unconditional on purpose: char_copy_3 writes exactly data_size bytes and never
    // terminates, and this twin takes an allocator. CFW's own arenas zero on recycle, so
    // this is belt-and-braces - but the always-zeroed guarantee is owed by memory_alloc
    // alone, and Arena is a Tp vtable a third-party implementation can plug into.
    string.data[data_size] = '\0';

    trace_log_pop();

    return string;
}

String string_alloc_from_replace_1(String const *const self, char const *const find, char const *const replace, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "find", (void*) find);
    error_check_null(LOG_METADATA, "replace", (void*) replace);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    String const string = string_alloc_from_replace_2(self, find, char_length(find), replace, char_length(replace), allocator);

    trace_log_pop();

    return string;
}

String string_alloc_from_replace_2(String const *const self, char const *const find, USize const find_size, char const *const replace, USize const replace_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "find", (void*) find);
    error_check_null(LOG_METADATA, "replace", (void*) replace);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    /* Nothing in an empty String can be replaced, and char_alloc_new_replace_2
     * rejects the nullptr one carries. An empty find pattern is not settled here:
     * it reaches the replace helper, which answers it with a verbatim copy. */
    if (self->size == 0) {
        String const empty = string_alloc_init_1(allocator);

        trace_log_pop();

        return empty;
    }

    char *const data = char_alloc_new_replace_2(self->data, self->size, find, find_size, replace, replace_size, allocator);
    String buffer = string_alloc_init_1(allocator);

    if (data != nullptr) {
        buffer = _string_adopt(data, char_length(data), allocator);
    }

    trace_log_pop();

    return buffer;
}

String string_alloc_join_1(String const *const *const parts, USize const count, char const *const separator, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "separator", (void*) separator);

    String const string = string_alloc_join_2(parts, count, separator, char_length(separator), allocator);

    trace_log_pop();

    return string;
}

String string_alloc_join_2(String const *const *const parts, USize const count, char const *const separator, USize const separator_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "parts", (void*) parts);
    error_check_null(LOG_METADATA, "separator", (void*) separator);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    /* Joining 0 parts yields the empty result; the loop below simply doesn't run. */
    String string = string_alloc_init_1(allocator);

    for (USize i = 0; i < count; ++i) {
        error_check_null(LOG_METADATA, "parts[i]", (void*) parts[i]);

        if (parts[i]->size > 0) {
            string_add_last_4(&string, parts[i]);
        }

        if (separator_size > 0 && i + 1 < count) {
            string_add_last_2(&string, separator, separator_size);
        }
    }

    trace_log_pop();

    return string;
}

String string_alloc_from_trim(String const *const self, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    /* Trimming an empty String is empty; char_alloc_from_trim_2 rejects the nullptr
     * it carries. Mirrors str_from_trim - the twins must not disagree on empty. */
    if (self->size == 0) {
        String const empty = string_alloc_init_1(allocator);

        trace_log_pop();

        return empty;
    }

    char *const data = char_alloc_from_trim_2(self->data, self->size, allocator);
    String buffer = string_alloc_init_1(allocator);

    if (data != nullptr) {
        USize const length = char_length(data);

        buffer.capacity = length + CHAR_END_CHARACTER;
        buffer.data = data;
        buffer.owned = true;
        buffer.size = length;
    }

    trace_log_pop();

    return buffer;
}

void string_alloc_trim(String *const self, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    String const buffer = string_alloc_from_trim(self, allocator);

    string_uninit(self);

    *self = buffer;

    trace_log_pop();
}

String* string_alloc_new_1(Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    String *const string = (String*) allocator_borrow(sizeof(String), allocator);

    *string = _string_init(allocator);

    trace_log_pop();

    return string;
}

String* string_alloc_new_2(USize const capacity, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    String *const string = string_alloc_new_1(allocator);

    *string = string_alloc_init_2(capacity, allocator);

    trace_log_pop();

    return string;
}

String* string_alloc_new_3(char *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    String const *const string = string_alloc_new_4(data, char_length(data), allocator);

    trace_log_pop();

    return (String*) string;
}

String* string_alloc_new_4(char *const data, USize const data_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    String *const string = string_alloc_new_1(allocator);

    /* A VIEW, matching string_alloc_init_4: data comes from the CALLER, so this is
     * not an adopt. _string_adopt is only for buffers this module allocated. */
    *string = string_alloc_init_4(data, data_size, allocator);

    trace_log_pop();

    return string;
}

String* string_alloc_new_5(Str const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_alloc_new_static
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    String const *const string = string_alloc_new_static(data_buffer, data->size, allocator);

    trace_log_pop();

    return (String*) string;
}

String* string_alloc_new_6(String const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_alloc_new_static
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    String const *const string = string_alloc_new_static(data_buffer, data->size, allocator);

    trace_log_pop();

    return (String*) string;
}

String* string_alloc_new_static(char const *const data, USize const data_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    String *const string = string_alloc_new_1(allocator);

    *string = string_alloc_init_static(data, data_size, allocator);

    trace_log_pop();

    return string;
}

#endif // ARENA_IMPLEMENTATION

// === Standard API ===
void string_add_1(String *const self, char const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    string_add_2(self, data, char_length(data), index);

    trace_log_pop();
}

void string_add_2(String *const self, char const *const data, USize const data_size, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index > self->size", index > self->size);
    error_check_out_of_bound_uint(LOG_METADATA, "data_size", data_size, "USIZE_MAX - self->size", USIZE_MAX - self->size, "self->size + data_size overflows USize", data_size > USIZE_MAX - self->size);

    /* Appending nothing is a no-op, not an error - strcat(s, "") does not fail. The
     * overflow check above is safe to run first at a zero size, so unlike _char_repeat
     * and _char_join this return sits after the whole group rather than inside it. */
    if (data_size == 0) {
        trace_log_pop();

        return;
    }

    if (self->size + data_size > self->capacity) {
        if (self->size == self->capacity) {
            if (self->size + data_size > self->capacity * STRING_GROWTH_FACTOR) {
                string_reserve(self, self->size + data_size);
            }
            else {
                if (self->capacity == 0) {
                    string_reserve(self, math_round_f(1 * STRING_GROWTH_FACTOR));
                }
                else {
                    string_reserve(self, math_round_f(self->capacity * STRING_GROWTH_FACTOR));
                }
            }
        }
        else {
            if (self->size + data_size >= self->capacity * STRING_GROWTH_FACTOR) {
                string_reserve(self, (self->size + data_size) * STRING_GROWTH_FACTOR);
            }
            else {
                string_reserve(self, self->capacity * STRING_GROWTH_FACTOR);
            }
        }
    }

    if (index < self->size) {
        if (index == 0) {
            for (USize i = self->size - 1; i >= index; --i) {
                self->data[data_size + i] = self->data[i];

                if (i == 0) {
                    break;
                }
            }
        }
        else {
            for (USize i = self->size - 1; i >= index; --i) {
                self->data[data_size + i] = self->data[i];
            }
        }
    }

    string_replace_2(self, data, data_size, index);

    self->size += data_size;

    if (self->size >= self->capacity) {
        string_reserve(self, self->size + CHAR_END_CHARACTER);
    }

    self->data[self->size] = '\0';

    trace_log_pop();
}

void string_add_3(String *const self, Str const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_add_2 still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    string_add_2(self, data_buffer, data->size, index);

    trace_log_pop();
}

void string_add_4(String *const self, String const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_add_2 still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    string_add_2(self, data_buffer, data->size, index);

    trace_log_pop();
}

void string_add_first_1(String *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    string_add_1(self, data, 0);

    trace_log_pop();
}

void string_add_first_2(String *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    string_add_2(self, data, data_size, 0);

    trace_log_pop();
}

void string_add_first_3(String *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    string_add_3(self, data, 0);

    trace_log_pop();
}

void string_add_first_4(String *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    string_add_4(self, data, 0);

    trace_log_pop();
}

void string_add_last_1(String *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    if (self->size > 0) {
        string_add_1(self, data, self->size);
    }
    else {
        string_add_first_1(self, data);
    }

    trace_log_pop();
}

void string_add_last_2(String *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    if (self->size > 0) {
        string_add_2(self, data, data_size, self->size);
    }
    else {
        string_add_first_2(self, data, data_size);
    }

    trace_log_pop();
}

void string_add_last_3(String *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    if (self->size > 0) {
        string_add_3(self, data, self->size);
    }
    else {
        string_add_first_3(self, data);
    }

    trace_log_pop();
}

void string_add_last_4(String *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    if (self->size > 0) {
        string_add_4(self, data, self->size);
    }
    else {
        string_add_first_4(self, data);
    }

    trace_log_pop();
}

char string_at(String const *const self, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index >= self->size", index >= self->size);

    char const value = (char) self->data[index];

    trace_log_pop();

    return value;
}

void string_clear(String *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (self->size > 0) {
        char_clear_2(self->data, self->size);

        self->size = 0;
    }

    trace_log_pop();
}

bool string_compare_equal_1(String const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const match = string_compare_equal_2(self, data, char_length(data));

    trace_log_pop();

    return match;
}

bool string_compare_equal_2(String const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Empty is data, not a caller bug. Settled here rather than delegated
     * because an empty String carries data == nullptr, and char_compare_equal_2
     * still (correctly) rejects a null pointer. Two empties are equal; an empty
     * and a non-empty are not. */
    if (self->size == 0 || data_size == 0) {
        bool const empty_match = self->size == data_size;

        trace_log_pop();

        return empty_match;
    }

    bool const match = char_compare_equal_2(self->data, self->size, (char*) data, data_size);

    trace_log_pop();

    return match;
}

bool string_compare_equal_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_compare_equal_2
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const match = string_compare_equal_2(self, data_buffer, data->size);

    trace_log_pop();

    return match;
}

bool string_compare_equal_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_compare_equal_2
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const match = string_compare_equal_2(self, data_buffer, data->size);

    trace_log_pop();

    return match;
}

bool string_compare_equal_comptime_1(String const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const match = string_compare_equal_comptime_2(self, data, char_length(data));

    trace_log_pop();

    return match;
}

bool string_compare_equal_comptime_2(String const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Settled here rather than delegated because an empty String carries
     * data == nullptr, which char_compare_equal_comptime_2 still (correctly)
     * rejects. Comparing sizes leaks no more than the existing code already does. */
    if (self->size == 0 || data_size == 0) {
        bool const empty_match = self->size == data_size;

        trace_log_pop();

        return empty_match;
    }

    bool const match = char_compare_equal_comptime_2(self->data, self->size, (char*) data, data_size);

    trace_log_pop();

    return match;
}

bool string_compare_equal_comptime_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which
     * string_compare_equal_comptime_2 still (correctly) rejects; substitute a
     * valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const match = string_compare_equal_comptime_2(self, data_buffer, data->size);

    trace_log_pop();

    return match;
}

bool string_compare_equal_comptime_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which
     * string_compare_equal_comptime_2 still (correctly) rejects; substitute a
     * valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const match = string_compare_equal_comptime_2(self, data_buffer, data->size);

    trace_log_pop();

    return match;
}

bool string_compare_iequal_1(String const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const match = string_compare_iequal_2(self, data, char_length(data));

    trace_log_pop();

    return match;
}

bool string_compare_iequal_2(String const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* See string_compare_equal_2: empty is data, and an empty String's data is null. */
    if (self->size == 0 || data_size == 0) {
        bool const empty_match = self->size == data_size;

        trace_log_pop();

        return empty_match;
    }

    bool const match = char_compare_iequal_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return match;
}

bool string_compare_iequal_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_compare_iequal_2
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const match = string_compare_iequal_2(self, data_buffer, data->size);

    trace_log_pop();

    return match;
}

bool string_compare_iequal_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_compare_iequal_2
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const match = string_compare_iequal_2(self, data_buffer, data->size);

    trace_log_pop();

    return match;
}

bool string_compare_iequal_comptime_1(String const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const match = string_compare_iequal_comptime_2(self, data, char_length(data));

    trace_log_pop();

    return match;
}

bool string_compare_iequal_comptime_2(String const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Settled here rather than delegated because an empty String carries
     * data == nullptr, which char_compare_iequal_comptime_2 still (correctly)
     * rejects. Comparing sizes leaks no more than the existing code already does. */
    if (self->size == 0 || data_size == 0) {
        bool const empty_match = self->size == data_size;

        trace_log_pop();

        return empty_match;
    }

    bool const match = char_compare_iequal_comptime_2(self->data, self->size, (char*) data, data_size);

    trace_log_pop();

    return match;
}

bool string_compare_iequal_comptime_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which
     * string_compare_iequal_comptime_2 still (correctly) rejects; substitute a
     * valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const match = string_compare_iequal_comptime_2(self, data_buffer, data->size);

    trace_log_pop();

    return match;
}

bool string_compare_iequal_comptime_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which
     * string_compare_iequal_comptime_2 still (correctly) rejects; substitute a
     * valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const match = string_compare_iequal_comptime_2(self, data_buffer, data->size);

    trace_log_pop();

    return match;
}

bool string_contains_1(String const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const value = string_contains_2(self, data, char_length(data));

    trace_log_pop();

    return value;
}

bool string_contains_2(String const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Settled here rather than delegated because an empty String carries
     * data == nullptr, which char_contains_2 still (correctly) rejects.
     * Only an empty needle can be found inside an empty haystack. */
    if (self->size == 0) {
        bool const empty_match = data_size == 0;

        trace_log_pop();

        return empty_match;
    }

    bool const value = char_contains_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool string_contains_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_contains_2 still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const value = string_contains_2(self, data_buffer, data->size);

    trace_log_pop();

    return value;
}

bool string_contains_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_contains_2 still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const value = string_contains_2(self, data_buffer, data->size);

    trace_log_pop();

    return value;
}

void string_copy(String *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    if (self->capacity > data->size) {
        /* An empty data carries data->data == nullptr, which char_copy_2 still
         * (correctly) rejects; substitute a valid empty source. */
        char const *const data_buffer = data->size == 0 ? "" : data->data;

        char_copy_2(self->data, data_buffer, data->size);

        self->data[data->size] = '\0';
        self->size = data->size;
    }
    else {
        string_uninit(self);

#ifdef ARENA_IMPLEMENTATION
        if (self->allocator != nullptr) {
            *self = string_alloc_init_6(data, self->allocator);
        }
        else {
            *self = string_init_6(data);
        }
#else
        *self = string_init_6(data);
#endif // ARENA_IMPLEMENTATION
    }

    trace_log_pop();
}

void string_delete(String **const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "*self", (void*) *self);

    /* Captured before the uninit so the struct goes back to whatever allocator produced
     * it: string_alloc_new_* borrows the struct itself from the arena, and memory_delete
     * would hand an interior pointer of the arena's block to free(). */
#ifdef ARENA_IMPLEMENTATION
    Arena *const allocator = (*self)->allocator;

    string_uninit(*self);

    if (allocator != nullptr) {
        allocator_release((void*) *self, allocator);

        *self = nullptr;
    }
    else {
        memory_delete((void**) self);
    }
#else
    string_uninit(*self);

    memory_delete((void**) self);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();
}

bool string_empty(String const *const self) {
    error_check_null(LOG_METADATA, "self", (void*) self);

    return self->size == 0;
}

bool string_ends_with_1(String const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const value = string_ends_with_2(self, data, char_length(data));

    trace_log_pop();

    return value;
}

bool string_ends_with_2(String const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Settled here rather than delegated because an empty String carries
     * data == nullptr, which char_ends_with_2 still (correctly) rejects.
     * The empty suffix ends every string, the empty one included. */
    if (self->size == 0) {
        bool const empty_match = data_size == 0;

        trace_log_pop();

        return empty_match;
    }

    bool const value = char_ends_with_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool string_ends_with_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_ends_with_2 still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const value = string_ends_with_2(self, data_buffer, data->size);

    trace_log_pop();

    return value;
}

bool string_ends_with_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_ends_with_2 still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const value = string_ends_with_2(self, data_buffer, data->size);

    trace_log_pop();

    return value;
}

void string_erase(String *const self, USize const from, USize const to) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "from", from, "self->size", self->size, "from >= self->size", from >= self->size);
    error_check_out_of_bound_uint(LOG_METADATA, "to", to, "self->size", self->size, "to >= self->size", to >= self->size);

    if (from < to) {
        char_erase_2(self->data, self->size, from, to);

        self->size -= to - from;
    }

    trace_log_pop();
}

void string_fill(String *const self, char const c) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (!string_empty(self)) {
        char_fill(self->data, self->size, c);
    }

    trace_log_pop();
}

USize string_find_1(String const *const self, USize const self_index, char const *const data) {
    trace_log_push(LOG_METADATA);

    USize const value = string_find_2(self, self_index, data, char_length(data));

    trace_log_pop();

    return value;
}

USize string_find_2(String const *const self, USize const self_index, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Settled here rather than delegated because an empty String carries
     * data == nullptr, which char_find_3 still (correctly) rejects. Only an
     * empty needle matches, and it does so at the one legal origin. */
    if (self->size == 0) {
        USize const empty_match = data_size == 0 && self_index == 0 ? 0 : CHAR_NPOS;

        trace_log_pop();

        return empty_match;
    }

    USize const value = char_find_3(self->data, self->size, self_index, data, data_size);

    trace_log_pop();

    return value;
}

USize string_find_3(String const *const self, USize const self_index, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_find_2 still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    USize const value = string_find_2(self, self_index, data_buffer, data->size);

    trace_log_pop();

    return value;
}

USize string_find_4(String const *const self, USize const self_index, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_find_2 still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    USize const value = string_find_2(self, self_index, data_buffer, data->size);

    trace_log_pop();

    return value;
}

USize string_find_any_1(String const *const self, char const *const set) {
    trace_log_push(LOG_METADATA);

    USize const value = string_find_any_2(self, set, char_length(set));

    trace_log_pop();

    return value;
}

USize string_find_any_2(String const *const self, char const *const set, USize const set_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "set", (void*) set);

    /* Settled here rather than delegated because an empty String carries
     * data == nullptr, which char_find_first_2 still (correctly) rejects.
     * An empty haystack offers no position for any of the set to match at. */
    if (self->size == 0) {
        trace_log_pop();

        return CHAR_NPOS;
    }

    USize const value = char_find_first_2(self->data, self->size, set, set_size);

    trace_log_pop();

    return value;
}

USize string_find_count_1(String const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    USize const value = string_find_count_2(self, data, char_length(data));

    trace_log_pop();

    return value;
}

USize string_find_count_2(String const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Settled here rather than delegated because an empty String carries
     * data == nullptr, which char_find_count_3 still (correctly) rejects.
     * Nothing occurs inside an empty haystack, an empty needle included. */
    if (self->size == 0) {
        trace_log_pop();

        return 0;
    }

    USize const value = char_find_count_3(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool string_find_exists_1(String const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const value = string_find_exists_2(self, data, char_length(data));

    trace_log_pop();

    return value;
}

bool string_find_exists_2(String const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Settled here rather than delegated because an empty String carries
     * data == nullptr, which char_find_exists_3 still (correctly) rejects. */
    if (self->size == 0) {
        bool const empty_match = data_size == 0;

        trace_log_pop();

        return empty_match;
    }

    bool const value = char_find_exists_3(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool string_find_exists_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_find_exists_2
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const value = string_find_exists_2(self, data_buffer, data->size);

    trace_log_pop();

    return value;
}

bool string_find_exists_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_find_exists_2
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const value = string_find_exists_2(self, data_buffer, data->size);

    trace_log_pop();

    return value;
}

USize string_find_reverse_1(String const *const self, USize const self_index, char const *const data) {
    trace_log_push(LOG_METADATA);

    USize const value = string_find_reverse_2(self, self_index, data, char_length(data));

    trace_log_pop();

    return value;
}

USize string_find_reverse_2(String const *const self, USize const self_index, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Settled here rather than delegated because an empty String carries
     * data == nullptr, which char_find_reverse_3 still (correctly) rejects. */
    if (self->size == 0) {
        USize const empty_match = data_size == 0 && self_index == 0 ? 0 : CHAR_NPOS;

        trace_log_pop();

        return empty_match;
    }

    USize const value = char_find_reverse_3(self->data, self->size, self_index, data, data_size);

    trace_log_pop();

    return value;
}

void string_format(String *const self, char const *const format, ...) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "self->data", (void*) self->data);
    error_check_non_value_uint(LOG_METADATA, "self->capacity", self->capacity);
    error_check_null(LOG_METADATA, "format", (void*) format);

    va_list args;

    va_start(args, format);

    ISize const size = (ISize) vsnprintf(self->data, (size_t) self->capacity, format, args);

    if (size <= 0) {
        va_end(args);

        trace_log_pop();

        return;
    }

    error_check_out_of_bound_uint(LOG_METADATA, "size", (USize) size, "self->capacity", self->capacity, "size >= self->capacity", (USize) size >= self->capacity);

    string_set_size(self, (USize) size);

    va_end(args);

    trace_log_pop();
}

String string_from_numbers_float_1(FSize const number) {
    trace_log_push(LOG_METADATA);

    char buffer[128] = DEFAULT_INITIALIZATION;

    char_from_numbers_float_1(buffer, sizeof(buffer), number);

    String const string = string_init_static(buffer, char_length(buffer));

    trace_log_pop();

    return string;
}

String string_from_numbers_float_2(FSize const number, U8 const precision) {
    trace_log_push(LOG_METADATA);

    char buffer[128] = DEFAULT_INITIALIZATION;

    char_from_numbers_float_2(buffer, sizeof(buffer), number, precision);

    String const string = string_init_static(buffer, char_length(buffer));

    trace_log_pop();

    return string;
}

String string_from_numbers_int_1(ISize const number) {
    trace_log_push(LOG_METADATA);

    String const string = string_from_numbers_int_2(number, 0);

    trace_log_pop();

    return string;
}

String string_from_numbers_int_2(ISize const number, U8 const padding) {
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    String const string = _string_from_numbers_int(number, padding, nullptr);
#else
    String const string = _string_from_numbers_int(number, padding);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return string;
}

String string_from_numbers_uint_1(USize const number) {
    trace_log_push(LOG_METADATA);

    String const string = string_from_numbers_uint_2(number, 0);

    trace_log_pop();

    return string;
}

String string_from_numbers_uint_2(USize const number, U8 const padding) {
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    String const string = _string_from_numbers_uint(number, padding, nullptr);
#else
    String const string = _string_from_numbers_uint(number, padding);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return string;
}

USize string_get_capacity(String const *const self) {
    error_check_null(LOG_METADATA, "self", (void*) self);

    return self->capacity;
}

char* string_get_data(String const *const self) {
    error_check_null(LOG_METADATA, "self", (void*) self);

    return self->data;
}

USize string_get_size(String const *const self) {
    error_check_null(LOG_METADATA, "self", (void*) self);

    return self->size;
}

String string_init_1(void) {
#ifdef ARENA_IMPLEMENTATION
    String const string = _string_init(nullptr);
#else
    String const string = _string_init();
#endif // ARENA_IMPLEMENTATION

    return string;
}

String string_init_2(USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    String string = string_init_1();

    string.capacity = capacity;

#ifdef ARENA_IMPLEMENTATION
    string.data = allocator_borrow(string.capacity, nullptr);
    string.owned = true;
#else
    string.data = allocator_borrow(string.capacity);
    string.owned = true;
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return string;
}

String string_init_3(char *const data) {
    trace_log_push(LOG_METADATA);

    String const string = string_init_4(data, char_length(data));

    trace_log_pop();

    return string;
}

String string_init_4(char *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    String string = string_init_1();

    /* A VIEW over caller memory - see the ownership note on String in string.h.
     * Producing functions inside this module use _string_adopt instead. */
    string.capacity    = data_size + CHAR_END_CHARACTER;
    string.data        = data;
    string.size        = data_size;
    string.owned       = false;

    trace_log_pop();

    return string;
}

String string_init_5(Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_init_static still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    String const string = string_init_static(data_buffer, data->size);

    trace_log_pop();

    return string;
}

String string_init_6(String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_init_static still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    String const string = string_init_static(data_buffer, data->size);

    trace_log_pop();

    return string;
}

String string_init_static(char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty source yields the plain empty String; string_init_2 rejects a
     * zero capacity, and String owns its buffer so there is nothing to copy. */
    if (data_size == 0) {
        String const empty = string_init_1();

        trace_log_pop();

        return empty;
    }

    String string   = string_init_2(data_size + CHAR_END_CHARACTER);
    string.size     = data_size;

    char_copy_3(string.data, string.capacity, data, data_size);

    // The trailing slot is fresh - char_copy_3 writes exactly data_size bytes - and this
    // buffer is always heap-backed, because string_init_2 borrows with a nullptr
    // allocator and so never takes the arena path the exclusion is written for. The
    // arena twin below keeps its write unconditional for exactly that reason.

    trace_log_pop();

    return string;
}

String string_from_replace_1(String const *const self, char const *const find, char const *const replace) {
    trace_log_push(LOG_METADATA);

    String const string = string_from_replace_2(self, find, char_length(find), replace, char_length(replace));

    trace_log_pop();

    return string;
}

String string_from_replace_2(String const *const self, char const *const find, USize const find_size, char const *const replace, USize const replace_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "find", (void*) find);
    error_check_null(LOG_METADATA, "replace", (void*) replace);

    /* Nothing in an empty String can be replaced, and char_new_replace_2 rejects
     * the nullptr one carries. An empty find pattern is not settled here: it
     * reaches the replace helper, which answers it with a verbatim copy. */
    if (self->size == 0) {
        String const empty = string_init_1();

        trace_log_pop();

        return empty;
    }

    char *const data = char_new_replace_2(self->data, self->size, find, find_size, replace, replace_size);
    String buffer = string_init_1();

    if (data != nullptr) {
#ifdef ARENA_IMPLEMENTATION
        buffer = _string_adopt(data, char_length(data), nullptr);
#else
        buffer = _string_adopt(data, char_length(data));
#endif // ARENA_IMPLEMENTATION
    }

    trace_log_pop();

    return buffer;
}

String string_from_trim(String const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Trimming an empty String is empty; char_from_trim_2 rejects the nullptr it
     * carries. Mirrors str_from_trim - the twins must not disagree on empty. */
    if (self->size == 0) {
        String const empty = string_init_1();

        trace_log_pop();

        return empty;
    }

    char *const data = char_from_trim_2(self->data, self->size);
    String buffer = string_init_1();

    if (data != nullptr) {
        USize const length = char_length(data);

        buffer.capacity = length + CHAR_END_CHARACTER;
        buffer.data = data;
        buffer.owned = true;
        buffer.size = length;
    }

    trace_log_pop();

    return buffer;
}

String string_join_1(String const *const *const parts, USize const count, char const *const separator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "separator", (void*) separator);

    String const string = string_join_2(parts, count, separator, char_length(separator));

    trace_log_pop();

    return string;
}

String string_join_2(String const *const *const parts, USize const count, char const *const separator, USize const separator_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "parts", (void*) parts);
    error_check_null(LOG_METADATA, "separator", (void*) separator);

    /* Joining 0 parts yields the empty result; the loop below simply doesn't run. */
    String string = string_init_1();

    for (USize i = 0; i < count; ++i) {
        error_check_null(LOG_METADATA, "parts[i]", (void*) parts[i]);

        if (parts[i]->size > 0) {
            string_add_last_4(&string, parts[i]);
        }

        if (separator_size > 0 && i + 1 < count) {
            string_add_last_2(&string, separator, separator_size);
        }
    }

    trace_log_pop();

    return string;
}

void string_lower(String *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (!string_empty(self)) {
        char_lower_2(self->data, self->size);
    }

    trace_log_pop();
}

void string_move_1(String *const self, char **const data) {
    trace_log_push(LOG_METADATA);

    string_move_2(self, data, char_length(*data));

    trace_log_pop();
}

void string_move_2(String *const self, char **const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "*data", (void*) *data);

    string_uninit(self);

    /* An owned buffer of size 0 is safe to store: _string_uninit keys on the ownership
     * flag, so it is released either way - unlike Str, whose empty owners are avoided
     * at the source. Callers wanting a VIEW use string_init_4, not a move. */
    self->capacity  = data_size + CHAR_END_CHARACTER;
    self->data      = *data;
    self->owned     = true;
    self->size      = data_size;

    *data = nullptr;

    trace_log_pop();
}

void string_move_3(String *const self, Str **const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "*data", (void*) *data);

    /* Captured before the move: string_move_2 always claims ownership, so a Str that
     * was only a VIEW would come out the other side marked owned and its borrowed
     * buffer - an lws payload, a literal - would be released by string_uninit. */
    bool const data_owned = (*data)->owned;
#ifdef ARENA_IMPLEMENTATION
    /* `allocator` does double duty: _string_uninit reads it to release the BUFFER, and
     * string_delete reads it to release the STRUCT. A move therefore cannot simply adopt the
     * source's - that would rewrite where the destination's own struct is believed to
     * live, and string_delete would hand an arena interior pointer to free(). Crossing
     * allocators is refused instead; within one allocator both readings agree. */
    error_check_wrong_value(LOG_METADATA, "(*data)->allocator != self->allocator", (*data)->allocator != self->allocator);
#endif // ARENA_IMPLEMENTATION

    string_move_2(self, &(*data)->data, (*data)->size);

    self->owned = data_owned;

    (*data)->size  = 0;
    (*data)->owned = false;
    *data = nullptr;

    trace_log_pop();
}

void string_move_4(String *const self, String **const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "*data", (void*) *data);

    string_uninit(self);

    /* Ownership transfers with the buffer: moving a view yields a view. */
#ifdef ARENA_IMPLEMENTATION
    /* `allocator` does double duty: _string_uninit reads it to release the BUFFER, and
     * string_delete reads it to release the STRUCT. A move therefore cannot simply adopt the
     * source's - that would rewrite where the destination's own struct is believed to
     * live, and string_delete would hand an arena interior pointer to free(). Crossing
     * allocators is refused instead; within one allocator both readings agree. */
    error_check_wrong_value(LOG_METADATA, "(*data)->allocator != self->allocator", (*data)->allocator != self->allocator);
#endif // ARENA_IMPLEMENTATION
    self->capacity  = (*data)->capacity;
    self->data      = (*data)->data;
    self->owned     = (*data)->owned;
    self->size      = (*data)->size;

    /* The SOURCE is cleared, not just the caller's pointer variable: leaving it with a
     * live data pointer and owned still set makes any retained alias a second owner of
     * the same buffer, so the next string_uninit is a double free. Mirrors str_move_3. */
    /* allocator is deliberately NOT cleared: it records where the STRUCT was borrowed
     * from, which string_delete reads to decide how to release it. Clearing data/owned
     * is what stops the source from claiming the buffer. */
    (*data)->capacity = 0;
    (*data)->data     = nullptr;
    (*data)->owned    = false;
    (*data)->size     = 0;

    *data = nullptr;

    trace_log_pop();
}

String* string_new_1(void) {
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    String *const string = (String*) allocator_borrow(sizeof(String), nullptr);
#else
    String *const string = (String*) allocator_borrow(sizeof(String));
#endif // ARENA_IMPLEMENTATION

    *string = string_init_1();

    trace_log_pop();

    return string;
}

String* string_new_2(USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    String *const string = string_new_1();

    *string = string_init_2(capacity);

    trace_log_pop();

    return string;
}

String* string_new_3(char *const data) {
    trace_log_push(LOG_METADATA);

    String const *const string = string_new_4(data, char_length(data));

    trace_log_pop();

    return (String*) string;
}

String* string_new_4(char *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    String *const string = string_new_1();

    /* A VIEW, matching string_init_4: data comes from the CALLER, so this is not an
     * adopt. _string_adopt is only for buffers this module allocated. */
    *string = string_init_4(data, data_size);

    trace_log_pop();

    return string;
}

String* string_new_5(Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_new_static still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    String const *const string = string_new_static(data_buffer, data->size);

    trace_log_pop();

    return (String*) string;
}

String* string_new_6(String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_new_static still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    String const *const string = string_new_static(data_buffer, data->size);

    trace_log_pop();

    return (String*) string;
}

String* string_new_static(char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    String *const string = string_new_1();

    *string = string_init_static(data, data_size);

    trace_log_pop();

    return string;
}

void string_print(String const *const self, char const *const data, bool const log) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    int const display_size = self->size <= (USize) I32_MAX ? (int) self->size : I32_MAX;

    if (log) {
        log_message_2(LOG_LEVEL_INFO, LOG_METADATA, "String %s:\n", data);
        log_message_2(LOG_LEVEL_INFO, LOG_METADATA, "\tcapacity: %zu\n", self->capacity);
        log_message_2(LOG_LEVEL_INFO, LOG_METADATA, "\tdata    : %.*s\n", display_size, self->data);
        log_message_2(LOG_LEVEL_INFO, LOG_METADATA, "\tsize    : %zu\n", self->size);
    }
    else {
        printf("String %s:\n", data);
        printf("\tcapacity: %zu\n", self->capacity);
        printf("\tdata    : %.*s\n", display_size, self->data);
        printf("\tsize    : %zu\n", self->size);
    }

    trace_log_pop();
}

void string_remove(String *const self, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index >= self->size", index >= self->size);

    for (USize i = index; i + 1 < self->size; ++i) {
        self->data[i] = self->data[i + 1];
    }

    self->size -= 1;

    if (self->size < self->capacity) {
        self->data[self->size] = '\0';
    }

    trace_log_pop();
}

void string_repeat(String *const self, USize const count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (string_empty(self)) {
        trace_log_pop();

        return;
    }

    /* Repeating 0 times yields the empty result: the overflow check below passes
     * trivially (0 never overflows), the copy loop below doesn't run, and the size
     * simply collapses to self->size * 0 == 0, leaving self a valid owned empty
     * String rather than aborting. */
    error_check_out_of_bound_uint(LOG_METADATA, "count", count, "(USIZE_MAX - CHAR_END_CHARACTER) / self->size", (USIZE_MAX - CHAR_END_CHARACTER) / self->size, "self->size * count + CHAR_END_CHARACTER overflows USize", count > (USIZE_MAX - CHAR_END_CHARACTER) / self->size);

    USize const unit = self->size;

    string_reserve(self, unit * count + CHAR_END_CHARACTER);

    for (USize i = 1; i < count; ++i) {
        char_copy_2(self->data + unit * i, self->data, unit);
    }

    self->size = unit * count;
    self->data[self->size] = '\0';

    trace_log_pop();
}

void string_replace_1(String *const self, char const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    string_replace_2(self, data, char_length(data), index);

    trace_log_pop();
}

void string_replace_2(String *const self, char const *const data, USize const data_size, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->capacity", self->capacity, "index >= self->capacity", index >= self->capacity);
    error_check_out_of_bound_uint(LOG_METADATA, "data_size", data_size, "self->capacity - index", self->capacity - index,
        "data_size > self->capacity - index", data_size > self->capacity - index);

    /* Repeated as real control flow because error_check_* compiles away without
     * ERROR_CHECK_ENABLED, and the loop below writes data_size bytes into the
     * destination with nothing else bounding it - a heap overflow whose length and
     * contents both come from the caller. Its sibling str_replace_2 checks this.
     *
     * The bound deliberately does NOT reserve a byte for the terminator: this function
     * does not terminate, and string_add_2 relies on being able to fill capacity
     * exactly before growing by CHAR_END_CHARACTER and writing the terminator itself.
     * A caller invoking this directly on a full buffer therefore has to re-terminate,
     * or leave self->size describing fewer bytes than it wrote. */
    if (index >= self->capacity || data_size > self->capacity - index) {
        trace_log_pop();

        return;
    }

    /* Writing 0 bytes is a no-op; the loop below simply doesn't run. */
    for (USize i = 0; i < data_size; ++i) {
        self->data[index + i] = data[i];
    }

    trace_log_pop();
}

void string_replace_3(String *const self, Str const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_replace_2 still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    string_replace_2(self, data_buffer, data->size, index);

    trace_log_pop();
}

void string_replace_4(String *const self, String const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_replace_2 still
     * (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    string_replace_2(self, data_buffer, data->size, index);

    trace_log_pop();
}

void string_reserve(String *const self, USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    if (capacity > self->capacity) {
        char *buffer = self->data;
        /* Captured BEFORE the flag is overwritten. Growing a VIEW copies the borrowed
         * bytes into a buffer this String does own, but the ORIGINAL must not be
         * released - it belongs to the caller. */
        bool const buffer_owned = self->owned;

        self->capacity = capacity;
#ifdef ARENA_IMPLEMENTATION
        self->data = allocator_borrow(self->capacity, self->allocator);
#else
        self->data = allocator_borrow(self->capacity);
#endif // ARENA_IMPLEMENTATION
        self->owned = true;

        if (self->size > 0) {
            char_copy_2(self->data, buffer, self->size);
        }

        if (buffer_owned && buffer != nullptr) {
#ifdef ARENA_IMPLEMENTATION
            allocator_release(buffer, self->allocator);
#else
            allocator_release(buffer);
#endif // ARENA_IMPLEMENTATION
        }
    }

    trace_log_pop();
}

void string_reverse(String *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (!string_empty(self)) {
        char_reverse_2(self->data, self->size);
    }

    trace_log_pop();
}

void string_set_size(String *const self, USize const size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->size = size;

    trace_log_pop();
}

void string_shrink(String *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Shrinking to nothing would ask allocator_borrow for 0 bytes, which memory_alloc
     * rejects outright. Release and reset instead - the result is the same empty
     * String, without the abort. */
    if (self->size == 0) {
        string_uninit(self);

        trace_log_pop();

        return;
    }

    if (self->size < self->capacity) {
        char *buffer = self->data;
        /* Captured before the flag is overwritten - shrinking a VIEW must copy the
         * borrowed bytes out without releasing the caller's buffer. */
        bool const buffer_owned = self->owned;

        /* The terminator slot is part of the capacity. Shrinking to exactly self->size
         * left no room for it and copied only self->size bytes, so string_get_data came
         * back unterminated and char_length ran into whatever followed the allocation. */
        self->capacity = self->size + CHAR_END_CHARACTER;
#ifdef ARENA_IMPLEMENTATION
        self->data = allocator_borrow(self->capacity, self->allocator);
#else
        self->data = allocator_borrow(self->capacity);
#endif // ARENA_IMPLEMENTATION
        self->owned = true;

        char_copy_2(self->data, buffer, self->size);

        self->data[self->size] = '\0';

        if (buffer_owned && buffer != nullptr) {
#ifdef ARENA_IMPLEMENTATION
            allocator_release(buffer, self->allocator);
#else
            allocator_release(buffer);
#endif // ARENA_IMPLEMENTATION
        }
    }

    trace_log_pop();
}

String string_slice(String const *const self, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index >= self->size", index >= self->size);

    String const string = string_init_static(self->data + index, self->size - index);

    trace_log_pop();

    return string;
}

String string_slice_range(String const *const self, USize const from, USize const to) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "from", from, "to", to, "from >= to", from >= to);
    error_check_out_of_bound_uint(LOG_METADATA, "from", from, "self->size", self->size, "from >= self->size", from >= self->size);
    error_check_out_of_bound_uint(LOG_METADATA, "to", to, "self->size", self->size, "to >= self->size", to >= self->size);

    USize const buffer_size = to - from + 1;
#ifdef ARENA_IMPLEMENTATION
    char *buffer = allocator_borrow(buffer_size + CHAR_END_CHARACTER, self->allocator);
#else
    char *buffer = allocator_borrow(buffer_size + CHAR_END_CHARACTER);
#endif // ARENA_IMPLEMENTATION

    for (USize i = 0; i < buffer_size; ++i) {
        buffer[i] = self->data[from + i];
    }

    buffer[buffer_size] = '\0';

#ifdef ARENA_IMPLEMENTATION
    String const string = _string_adopt(buffer, buffer_size, self->allocator);
#else
    String const string = _string_adopt(buffer, buffer_size);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return string;
}

String string_split_1(String const *const self, char const *const delimiter) {
    trace_log_push(LOG_METADATA);

    String const string = string_split_2(self, delimiter, char_length(delimiter));

    trace_log_pop();

    return string;
}

String string_split_2(String const *const self, char const *const delimiter, USize const delimiter_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "delimiter", (void*) delimiter);

    /* An empty delimiter marks no split point, so the whole string is the one
     * token. An empty self has nothing to split either way. Both are settled
     * here because char_find_3 rejects the nullptr an empty String carries. */
    if (self->size == 0 || delimiter_size == 0) {
        String const whole = self->size == 0 ? string_init_1() : string_init_static(self->data, self->size);

        trace_log_pop();

        return whole;
    }

    USize const index = char_find_3(self->data, self->size, 0, (char*) delimiter, delimiter_size);
    USize const split_size = index == CHAR_NPOS ? self->size : index;
    String const string = split_size > 0 ? string_init_static(self->data, split_size) : string_init_1();

    trace_log_pop();

    return string;
}

String string_split_3(String const *const self, Str const *const delimiter) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "delimiter", (void*) delimiter);

    /* An empty delimiter carries delimiter->data == nullptr, which string_split_2
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const delimiter_buffer = delimiter->size == 0 ? "" : delimiter->data;

    String const string = string_split_2(self, delimiter_buffer, delimiter->size);

    trace_log_pop();

    return string;
}

String string_split_4(String const *const self, String const *const delimiter) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "delimiter", (void*) delimiter);

    /* An empty delimiter carries delimiter->data == nullptr, which string_split_2
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const delimiter_buffer = delimiter->size == 0 ? "" : delimiter->data;

    String const string = string_split_2(self, delimiter_buffer, delimiter->size);

    trace_log_pop();

    return string;
}

bool string_split_next(String const *const self, char const *const delimiter, USize const delimiter_size, USize *const index, USize *const token_from, USize *const token_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "delimiter", (void*) delimiter);
    error_check_null(LOG_METADATA, "index", (void*) index);
    error_check_null(LOG_METADATA, "token_from", (void*) token_from);
    error_check_null(LOG_METADATA, "token_size", (void*) token_size);

    /* Settled here rather than delegated because an empty String carries
     * data == nullptr. An empty string yields exactly one empty token, so the
     * walk reports it once and then reports exhaustion. */
    if (self->size == 0) {
        bool const first = *index != CHAR_NPOS;

        if (first) {
            *token_from = 0;
            *token_size = 0;
            *index = CHAR_NPOS;
        }

        trace_log_pop();

        return first;
    }

    bool const value = char_split_next(self->data, self->size, delimiter, delimiter_size, index, token_from, token_size);

    trace_log_pop();

    return value;
}

bool string_starts_with_1(String const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const value = string_starts_with_2(self, data, char_length(data));

    trace_log_pop();

    return value;
}

bool string_starts_with_2(String const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    /* Settled here rather than delegated because an empty String carries
     * data == nullptr, which char_starts_with_2 still (correctly) rejects.
     * The empty prefix begins every string, the empty one included. */
    if (self->size == 0) {
        bool const empty_match = data_size == 0;

        trace_log_pop();

        return empty_match;
    }

    bool const value = char_starts_with_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool string_starts_with_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_starts_with_2
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const value = string_starts_with_2(self, data_buffer, data->size);

    trace_log_pop();

    return value;
}

bool string_starts_with_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    /* An empty data carries data->data == nullptr, which string_starts_with_2
     * still (correctly) rejects; substitute a valid empty source. */
    char const *const data_buffer = data->size == 0 ? "" : data->data;

    bool const value = string_starts_with_2(self, data_buffer, data->size);

    trace_log_pop();

    return value;
}

FSize string_to_numbers_float(String const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* An empty String carries data == nullptr and a size of 0, both of which
     * char_to_numbers_float_2 rejects. Parsing nothing yields nothing. */
    if (self->size == 0) {
        trace_log_pop();

        return 0.0;
    }

    FSize const value = char_to_numbers_float_2(self->data, self->size);

    trace_log_pop();

    return value;
}

ISize string_to_numbers_int(String const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* An empty String carries data == nullptr and a size of 0, both of which
     * char_to_numbers_int_2 rejects. Parsing nothing yields nothing. */
    if (self->size == 0) {
        trace_log_pop();

        return 0;
    }

    ISize const value = char_to_numbers_int_2(self->data, self->size);

    trace_log_pop();

    return value;
}

USize string_to_numbers_uint(String const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* An empty String carries data == nullptr and a size of 0, both of which
     * char_to_numbers_uint_2 rejects. Parsing nothing yields nothing. */
    if (self->size == 0) {
        trace_log_pop();

        return 0;
    }

    USize const value = char_to_numbers_uint_2(self->data, self->size);

    trace_log_pop();

    return value;
}

void string_trim(String *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

#ifdef ARENA_IMPLEMENTATION
    if (!memory_empty(self->allocator)) {
        string_alloc_trim(self, self->allocator);

        trace_log_pop();

        return;
    }
#endif // ARENA_IMPLEMENTATION

    String const buffer = string_from_trim(self);

    string_uninit(self);

    *self = buffer;

    trace_log_pop();
}

void string_uninit(String *const self) {
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    _string_uninit(self, self->allocator);
#else
    _string_uninit(self);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();
}

void string_upper(String *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (!string_empty(self)) {
        char_upper_2(self->data, self->size);
    }

    trace_log_pop();
}

String string_wrap(String const *const self, USize const width) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "width", width);

    String result = string_init_1();

    if (!string_empty(self)) {
        char *const wrapped      = char_wrap_2(self->data, self->size, width);
        USize const wrapped_size = char_length(wrapped);

        if (wrapped_size > 0) {
            string_add_last_2(&result, wrapped, wrapped_size);
        }

        char_delete(wrapped);
    }

    trace_log_pop();

    return result;
}
