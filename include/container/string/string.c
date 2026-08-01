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
static String _string_from_numbers_int(ISize const number, U8 const padding, Arena *allocator)
#else
static String _string_from_numbers_int(ISize const number, U8 const padding)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

    USize buffer_size = 0;
    char *buffer = nullptr;

    for (USize i = 0; i < ISIZE_DIGITS_MAX; ++i) {
        USize const exp = math_pow_u(10, i);

        if (number < exp) {
#ifdef ARENA_IMPLEMENTATION
            buffer = allocator_borrow(padding + i + 1 + CHAR_END_CHARACTER, allocator);
#else
            buffer = allocator_borrow(padding + i + 1 + CHAR_END_CHARACTER);
#endif // ARENA_IMPLEMENTATION
            char_fill(buffer, padding + i + 1, '0');

            for (USize j = 0; j <= i; ++j) {
                if (j == 0) {
                    buffer[padding + 0] = math_floor_u(number / (exp / 10)) + '0';
                }
                else if (j == i) {
                    buffer[padding + j] = number % 10 + '0';
                }
                else {
                    buffer[padding + j] = math_floor_u(number % math_pow_u(10, i - j) / math_pow_u(10, i - j - 1)) + '0';
                }
            }

            buffer_size = padding + i + 1;

            break;
        }
    }

#ifdef ARENA_IMPLEMENTATION
    String const string = string_alloc_init_4(buffer, buffer_size, allocator);
#else
    String const string = string_init_4(buffer, buffer_size);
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

    USize buffer_size = 0;
    char *buffer = nullptr;

    for (USize i = 0; i < USIZE_DIGITS_MAX; ++i) {
        USize const exp = math_pow_u(10, i);

        if (number < exp) {
#ifdef ARENA_IMPLEMENTATION
            buffer = allocator_borrow(padding + i + 1 + CHAR_END_CHARACTER, allocator);
#else
            buffer = allocator_borrow(padding + i + 1 + CHAR_END_CHARACTER);
#endif // ARENA_IMPLEMENTATION
            char_fill(buffer, padding + i + 1, '0');

            for (USize j = 0; j <= i; ++j) {
                if (j == 0) {
                    buffer[padding + 0] = math_floor_u(number / (exp / 10)) + '0';
                }
                else if (j == i) {
                    buffer[padding + j] = number % 10 + '0';
                }
                else {
                    buffer[padding + j] = math_floor_u(number % math_pow_u(10, i - j) / math_pow_u(10, i - j - 1)) + '0';
                }
            }

            buffer_size = padding + i + 1;

            break;
        }
    }

#ifdef ARENA_IMPLEMENTATION
    String const string = string_alloc_init_4(buffer, buffer_size, allocator);
#else
    String const string = string_init_4(buffer, buffer_size);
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

    if (self->data != nullptr) {
#ifdef ARENA_IMPLEMENTATION
        allocator_release(self->data, allocator);
#else
        allocator_release(self->data);
#endif // ARENA_IMPLEMENTATION
        self->capacity  = 0;
        self->data      = nullptr;
        self->size      = 0;
    }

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
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    String string = _string_init(allocator);

    string.capacity    = data_size + CHAR_END_CHARACTER;
    string.data        = data;
    string.size        = data_size;

    trace_log_pop();

    return string;
}

String string_alloc_init_5(Str const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    String const string = string_alloc_init_4(data->data, data->size, allocator);

    trace_log_pop();

    return string;
}

String string_alloc_init_6(String const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    String const string = string_alloc_init_static(data->data, data->size, allocator);

    trace_log_pop();

    return string;
}

String string_alloc_init_static(char const *const data, USize const data_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    String string   = string_alloc_init_2(data_size + CHAR_END_CHARACTER, allocator);
    string.size     = data_size;

    char_copy_3(string.data, string.capacity, data, data_size);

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
    error_check_non_value_uint(LOG_METADATA, "find_size", find_size);
    error_check_null(LOG_METADATA, "replace", (void*) replace);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    char *const data = char_alloc_new_replace_2(self->data, self->size, find, find_size, replace, replace_size, allocator);
    String buffer = string_alloc_init_1(allocator);

    if (data != nullptr) {
        buffer = string_alloc_init_4(data, char_length(data), allocator);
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
    error_check_non_value_uint(LOG_METADATA, "count", count);
    error_check_null(LOG_METADATA, "separator", (void*) separator);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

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

    char *const data = char_alloc_from_trim_2(self->data, self->size, allocator);
    String buffer = string_alloc_init_1(allocator);

    if (data != nullptr) {
        USize const length = char_length(data);

        buffer.capacity = length + CHAR_END_CHARACTER;
        buffer.data = data;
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

    *string = string_alloc_init_4(data, data_size, allocator);

    trace_log_pop();

    return string;
}

String* string_alloc_new_5(Str const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    String const *const string = string_alloc_new_static(data->data, data->size, allocator);

    trace_log_pop();

    return (String*) string;
}

String* string_alloc_new_6(String const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    String const *const string = string_alloc_new_static(data->data, data->size, allocator);

    trace_log_pop();

    return (String*) string;
}

String* string_alloc_new_static(char const *const data, USize const data_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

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
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index > self->size", index > self->size);
    error_check_out_of_bound_uint(LOG_METADATA, "data_size", data_size, "USIZE_MAX - self->size", USIZE_MAX - self->size, "self->size + data_size overflows USize", data_size > USIZE_MAX - self->size);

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

    string_add_2(self, data->data, data->size, index);

    trace_log_pop();
}

void string_add_4(String *const self, String const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    string_add_2(self, data->data, data->size, index);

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
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const match = char_compare_equal_2(self->data, self->size, (char*) data, data_size);

    trace_log_pop();

    return match;
}

bool string_compare_equal_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = string_compare_equal_2(self, data->data, data->size);

    trace_log_pop();

    return match;
}

bool string_compare_equal_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = string_compare_equal_2(self, data->data, data->size);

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

    bool const match = char_compare_equal_comptime_2(self->data, self->size, (char*) data, data_size);

    trace_log_pop();

    return match;
}

bool string_compare_equal_comptime_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = string_compare_equal_comptime_2(self, data->data, data->size);

    trace_log_pop();

    return match;
}

bool string_compare_equal_comptime_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = string_compare_equal_comptime_2(self, data->data, data->size);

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
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const match = char_compare_iequal_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return match;
}

bool string_compare_iequal_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = string_compare_iequal_2(self, data->data, data->size);

    trace_log_pop();

    return match;
}

bool string_compare_iequal_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = string_compare_iequal_2(self, data->data, data->size);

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

    bool const match = char_compare_iequal_comptime_2(self->data, self->size, (char*) data, data_size);

    trace_log_pop();

    return match;
}

bool string_compare_iequal_comptime_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = string_compare_iequal_comptime_2(self, data->data, data->size);

    trace_log_pop();

    return match;
}

bool string_compare_iequal_comptime_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = string_compare_iequal_comptime_2(self, data->data, data->size);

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
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const value = char_contains_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool string_contains_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = string_contains_2(self, data->data, data->size);

    trace_log_pop();

    return value;
}

bool string_contains_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = string_contains_2(self, data->data, data->size);

    trace_log_pop();

    return value;
}

void string_copy(String *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    if (self->capacity > data->size) {
        char_copy_2(self->data, data->data, data->size);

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

    string_uninit(*self);

    memory_delete((void**) self);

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
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const value = char_ends_with_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool string_ends_with_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = string_ends_with_2(self, data->data, data->size);

    trace_log_pop();

    return value;
}

bool string_ends_with_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = string_ends_with_2(self, data->data, data->size);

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

    USize const value = char_find_3(self->data, self->size, self_index, data, data_size);

    trace_log_pop();

    return value;
}

USize string_find_3(String const *const self, USize const self_index, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    USize const value = string_find_2(self, self_index, data->data, data->size);

    trace_log_pop();

    return value;
}

USize string_find_4(String const *const self, USize const self_index, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    USize const value = string_find_2(self, self_index, data->data, data->size);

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
    error_check_non_value_uint(LOG_METADATA, "set_size", set_size);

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
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const value = char_find_exists_3(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool string_find_exists_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = string_find_exists_2(self, data->data, data->size);

    trace_log_pop();

    return value;
}

bool string_find_exists_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = string_find_exists_2(self, data->data, data->size);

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
#else
    string.data = allocator_borrow(string.capacity);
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

    string.capacity    = data_size + CHAR_END_CHARACTER;
    string.data        = data;
    string.size        = data_size;

    trace_log_pop();

    return string;
}

String string_init_5(Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    String const string = string_init_static(data->data, data->size);

    trace_log_pop();

    return string;
}

String string_init_6(String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    String const string = string_init_static(data->data, data->size);

    trace_log_pop();

    return string;
}

String string_init_static(char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    String string   = string_init_2(data_size + CHAR_END_CHARACTER);
    string.size     = data_size;

    char_copy_3(string.data, string.capacity, data, data_size);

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
    error_check_non_value_uint(LOG_METADATA, "find_size", find_size);
    error_check_null(LOG_METADATA, "replace", (void*) replace);

    char *const data = char_new_replace_2(self->data, self->size, find, find_size, replace, replace_size);
    String buffer = string_init_1();

    if (data != nullptr) {
        buffer = string_init_4(data, char_length(data));
    }

    trace_log_pop();

    return buffer;
}

String string_from_trim(String const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    char *const data = char_from_trim_2(self->data, self->size);
    String buffer = string_init_1();

    if (data != nullptr) {
        USize const length = char_length(data);

        buffer.capacity = length + CHAR_END_CHARACTER;
        buffer.data = data;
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
    error_check_non_value_uint(LOG_METADATA, "count", count);
    error_check_null(LOG_METADATA, "separator", (void*) separator);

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
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    string_uninit(self);

    self->capacity  = data_size + CHAR_END_CHARACTER;
    self->data      = *data;
    self->size      = data_size;

    *data = nullptr;

    trace_log_pop();
}

void string_move_3(String *const self, Str **const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    string_move_2(self, &(*data)->data, (*data)->size);

    (*data)->size = 0;
    *data = nullptr;

    trace_log_pop();
}

void string_move_4(String *const self, String **const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    string_uninit(self);

    self->capacity  = (*data)->capacity;
    self->data      = (*data)->data;
    self->size      = (*data)->size;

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

    *string = string_init_4(data, data_size);

    trace_log_pop();

    return string;
}

String* string_new_5(Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    String const *const string = string_new_static(data->data, data->size);

    trace_log_pop();

    return (String*) string;
}

String* string_new_6(String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    String const *const string = string_new_static(data->data, data->size);

    trace_log_pop();

    return (String*) string;
}

String* string_new_static(char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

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
    error_check_non_value_uint(LOG_METADATA, "count", count);

    if (string_empty(self)) {
        trace_log_pop();

        return;
    }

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
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->capacity", self->capacity, "index > self->capacity", index > self->capacity);

    for (USize i = 0; i < data_size; ++i) {
        self->data[index + i] = data[i];
    }

    trace_log_pop();
}

void string_replace_3(String *const self, String const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    string_replace_2(self, data->data, data->size, index);

    trace_log_pop();
}

void string_replace_4(String *const self, String const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    string_replace_2(self, data->data, data->size, index);

    trace_log_pop();
}

void string_reserve(String *const self, USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    if (capacity > self->capacity) {
        char *buffer = self->data;

        self->capacity = capacity;
#ifdef ARENA_IMPLEMENTATION
        self->data = allocator_borrow(self->capacity, self->allocator);
#else
        self->data = allocator_borrow(self->capacity);
#endif // ARENA_IMPLEMENTATION

        if (self->size > 0) {
            char_copy_2(self->data, buffer, self->size);
        }

        if (buffer != nullptr) {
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

    if (self->size < self->capacity) {
        char *buffer = self->data;

        self->capacity = self->size;
#ifdef ARENA_IMPLEMENTATION
        self->data = allocator_borrow(self->capacity, self->allocator);
#else
        self->data = allocator_borrow(self->capacity);
#endif // ARENA_IMPLEMENTATION

        char_copy_2(self->data, buffer, self->size);

#ifdef ARENA_IMPLEMENTATION
        allocator_release(buffer, self->allocator);
#else
        allocator_release(buffer);
#endif // ARENA_IMPLEMENTATION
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
    String const string = self->allocator != nullptr ? string_alloc_init_4(buffer, buffer_size, self->allocator) : string_init_4(buffer, buffer_size);
#else
    String const string = string_init_4(buffer, buffer_size);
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
    error_check_non_value_uint(LOG_METADATA, "delimiter_size", delimiter_size);

    USize const index = char_find_3(self->data, self->size, 0, (char*) delimiter, delimiter_size);
    USize const split_size = index == CHAR_NPOS ? self->size : index;
    String const string = split_size > 0 ? string_init_static(self->data, split_size) : string_init_1();

    trace_log_pop();

    return string;
}

String string_split_3(String const *const self, Str const *const delimiter) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "delimiter", (void*) delimiter);

    String const string = string_split_2(self, delimiter->data, delimiter->size);

    trace_log_pop();

    return string;
}

String string_split_4(String const *const self, String const *const delimiter) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "delimiter", (void*) delimiter);

    String const string = string_split_2(self, delimiter->data, delimiter->size);

    trace_log_pop();

    return string;
}

bool string_split_next(String const *const self, char const *const delimiter, USize const delimiter_size, USize *const index, USize *const token_from, USize *const token_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "delimiter", (void*) delimiter);
    error_check_non_value_uint(LOG_METADATA, "delimiter_size", delimiter_size);
    error_check_null(LOG_METADATA, "index", (void*) index);
    error_check_null(LOG_METADATA, "token_from", (void*) token_from);
    error_check_null(LOG_METADATA, "token_size", (void*) token_size);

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
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const value = char_starts_with_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool string_starts_with_3(String const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = string_starts_with_2(self, data->data, data->size);

    trace_log_pop();

    return value;
}

bool string_starts_with_4(String const *const self, String const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = string_starts_with_2(self, data->data, data->size);

    trace_log_pop();

    return value;
}

FSize string_to_numbers_float(String const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    FSize const value = char_to_numbers_float_2(self->data, self->size);

    trace_log_pop();

    return value;
}

ISize string_to_numbers_int(String const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    ISize const value = char_to_numbers_int_2(self->data, self->size);

    trace_log_pop();

    return value;
}

USize string_to_numbers_uint(String const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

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

String string_wrap_1(String const *const self, USize const width) {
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
// @audited cfw style=2a38719a2a68 memsec=2a38719a2a68 test=2a38719a2a68