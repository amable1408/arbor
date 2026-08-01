// str.c - Implementation of the Str container for the C Libraries Framework
// See str.h for API documentation.

// === Includes ===
#include <container/str/str.h>

// === Static/Internal Functions ===
// All static/internal functions are prefixed with _ and use snake_case.

#ifdef ARENA_IMPLEMENTATION
static Str _str_from_numbers_int(ISize const number, U8 const padding, Arena *const allocator)
#else
static Str _str_from_numbers_int(ISize const number, U8 const padding)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

    USize buffer_size = 0;
    char *buffer = nullptr;

    for (USize i = 0; i < ISIZE_DIGITS_MAX; ++i) {
        USize const exp = math_pow_u(10, i);

        if (number < exp) {
#ifdef ARENA_IMPLEMENTATION
            buffer = allocator_borrow(padding + i + 1, allocator);
#else
            buffer = allocator_borrow(padding + i + 1);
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
    Str const str = str_alloc_init_3(buffer, buffer_size, allocator);
#else
    Str const str = str_init_3(buffer, buffer_size);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return str;
}

#ifdef ARENA_IMPLEMENTATION
static Str _str_from_numbers_uint(USize const number, U8 const padding, Arena *const allocator)
#else
static Str _str_from_numbers_uint(USize const number, U8 const padding)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

    USize buffer_size = 0;
    char *buffer = nullptr;

    for (USize i = 0; i < USIZE_DIGITS_MAX; ++i) {
        USize const exp = math_pow_u(10, i);

        if (number < exp) {
#ifdef ARENA_IMPLEMENTATION
            buffer = allocator_borrow(padding + i + 1, allocator);
#else
            buffer = allocator_borrow(padding + i + 1);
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
    Str const str = str_alloc_init_3(buffer, buffer_size, allocator);
#else
    Str const str = str_init_3(buffer, buffer_size);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return str;
}

#ifdef ARENA_IMPLEMENTATION
static Str _str_init(Arena *const allocator)
#else
static Str _str_init(void)
#endif // ARENA_IMPLEMENTATION
{
    Str str = DEFAULT_INITIALIZATION;

#ifdef ARENA_IMPLEMENTATION
    if (allocator != nullptr) {
        str.allocator = allocator;
    }
#endif // ARENA_IMPLEMENTATION

    return str;
}

#ifdef ARENA_IMPLEMENTATION
static Str* _str_new(Arena *const allocator)
#else
static Str* _str_new(void)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    Str *const str = allocator_borrow(sizeof(Str), allocator);

    *str = _str_init(allocator);
#else
    Str *const str = allocator_borrow(sizeof(Str));

    *str = _str_init();
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return str;
}

#ifdef ARENA_IMPLEMENTATION
static void _str_uninit(Str *const self, Arena *const allocator)
#else
static void _str_uninit(Str *const self)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (self->size > 0) {
#ifdef ARENA_IMPLEMENTATION
        allocator_release(self->data, allocator);
#else
        allocator_release(self->data);
#endif // ARENA_IMPLEMENTATION
        self->data = nullptr;
        self->size = 0;
    }

    trace_log_pop();
}
// === Arena-backed API ===
#ifdef ARENA_IMPLEMENTATION
Str str_alloc_from_numbers_float_1(FSize const number, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    char buffer[128] = DEFAULT_INITIALIZATION;

    char_from_numbers_float_1(buffer, sizeof(buffer), number);

    Str const str = str_alloc_init_static(buffer, char_length(buffer), allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_from_numbers_float_2(FSize const number, U8 const precision, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    char buffer[128] = DEFAULT_INITIALIZATION;

    char_from_numbers_float_2(buffer, sizeof(buffer), number, precision);

    Str const str = str_alloc_init_static(buffer, char_length(buffer), allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_from_numbers_int_1(ISize const number, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str const str = str_alloc_from_numbers_int_2(number, 0, allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_from_numbers_int_2(ISize const number, U8 const padding, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str const str = _str_from_numbers_int(number, padding, allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_from_numbers_uint_1(USize const number, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str const str = str_alloc_from_numbers_uint_2(number, 0, allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_from_numbers_uint_2(USize const number, U8 const padding, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str const str = _str_from_numbers_uint(number, padding, allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_init_1(Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str const str = _str_init(allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_init_2(char const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str const str = str_alloc_init_3(data, char_length(data), allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_init_3(char const *const data, USize const data_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str str = str_alloc_init_1(allocator);

    str.data = (char*) data;
    str.size = data_size;

    trace_log_pop();

    return str;
}

Str str_alloc_init_4(Str const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str const str = str_alloc_init_static(data->data, data->size, allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_init_static(char const *const data, USize const data_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    char *const char_new = allocator_borrow(data_size + CHAR_END_CHARACTER, allocator);

    char_copy_3(char_new, data_size + CHAR_END_CHARACTER, data, data_size);

    Str const str = str_alloc_init_3(char_new, data_size, allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_from_replace_1(Str const *const self, char const *const find, char const *const replace, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "find", (void*) find);
    error_check_null(LOG_METADATA, "replace", (void*) replace);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str const str = str_alloc_from_replace_2(self, find, char_length(find), replace, char_length(replace), allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_from_replace_2(Str const *const self, char const *const find, USize const find_size, char const *const replace, USize const replace_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "find", (void*) find);
    error_check_non_value_uint(LOG_METADATA, "find_size", find_size);
    error_check_null(LOG_METADATA, "replace", (void*) replace);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    char *const data = char_alloc_new_replace_2(self->data, self->size, find, find_size, replace, replace_size, allocator);
    Str buffer = str_alloc_init_1(allocator);

    if (data != nullptr) {
        buffer.data = data;
        buffer.size = char_length(data);
    }

    trace_log_pop();

    return buffer;
}

Str str_alloc_join_1(Str const *const *const parts, USize const count, char const *const separator, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "separator", (void*) separator);

    Str const str = str_alloc_join_2(parts, count, separator, char_length(separator), allocator);

    trace_log_pop();

    return str;
}

Str str_alloc_join_2(Str const *const *const parts, USize const count, char const *const separator, USize const separator_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "parts", (void*) parts);
    error_check_non_value_uint(LOG_METADATA, "count", count);
    error_check_null(LOG_METADATA, "separator", (void*) separator);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str str = str_alloc_init_1(allocator);

    for (USize i = 0; i < count; ++i) {
        error_check_null(LOG_METADATA, "parts[i]", (void*) parts[i]);

        if (parts[i]->size > 0) {
            str_add_last_3(&str, parts[i]);
        }

        if (separator_size > 0 && i + 1 < count) {
            str_add_last_2(&str, separator, separator_size);
        }
    }

    trace_log_pop();

    return str;
}

Str str_alloc_from_trim(Str const *const self, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    char *const data = char_alloc_from_trim_2(self->data, self->size, allocator);
    Str buffer = str_alloc_init_1(allocator);

    if (data != nullptr) {
        buffer.data = data;
        buffer.size = char_length(data);
    }

    trace_log_pop();

    return buffer;
}

void str_alloc_trim(Str *const self, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str const buffer = str_alloc_from_trim(self, allocator);

    str_uninit(self);

    *self = buffer;

    trace_log_pop();
}

Str* str_alloc_new_1(Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str const *const str = _str_new(allocator);

    trace_log_pop();

    return (Str*) str;
}

Str* str_alloc_new_2(char const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str const *const str = str_alloc_new_3(data, char_length(data), allocator);

    trace_log_pop();

    return (Str*) str;
}

Str* str_alloc_new_3(char const *const data, USize const data_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str *const str = str_alloc_new_1(allocator);

    *str = str_alloc_init_3(data, data_size, allocator);

    trace_log_pop();

    return str;
}

Str* str_alloc_new_4(Str const *const data, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str *const str = str_alloc_new_1(allocator);

    *str = str_alloc_init_4(data, allocator);

    trace_log_pop();

    return str;
}

Str* str_alloc_new_static(char const *const data, USize const data_size, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Str *const str = str_alloc_new_1(allocator);

    *str = str_alloc_init_static(data, data_size, allocator);

    trace_log_pop();

    return str;
}
#endif // ARENA_IMPLEMENTATION
// === Standard API ===
void str_add_1(Str *const self, char const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    str_add_2(self, data, char_length(data), index);

    trace_log_pop();
}

void str_add_2(Str *const self, char const *const data, USize const data_size, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index > self->size", index > self->size);

    char const *buffer = self->data;
    USize buffer_index = 0;

#ifdef ARENA_IMPLEMENTATION
    self->data = allocator_borrow(self->size + data_size + CHAR_END_CHARACTER, self->allocator);
#else
    self->data = allocator_borrow(self->size + data_size + CHAR_END_CHARACTER);
#endif // ARENA_IMPLEMENTATION

    for (; buffer_index < index; ++buffer_index) {
        self->data[buffer_index] = buffer[buffer_index];
    }

    for (USize i = 0; i < data_size; ++i, ++buffer_index) {
        self->data[buffer_index] = data[i];
    }

    if (index < self->size) {
        for (USize i = index; i < self->size; ++i, ++buffer_index) {
            self->data[buffer_index] = buffer[i];
        }
    }

    self->size += data_size;
    self->data[self->size] = '\0';

    if (buffer != nullptr) {
#ifdef ARENA_IMPLEMENTATION
        allocator_release((char*) buffer, self->allocator);
#else
        allocator_release((char*) buffer);
#endif // ARENA_IMPLEMENTATION
    }

    trace_log_pop();
}

void str_add_3(Str *const self, Str const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    str_add_2(self, data->data, data->size, index);

    trace_log_pop();
}

void str_add_first_1(Str *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    str_add_1(self, data, 0);

    trace_log_pop();
}

void str_add_first_2(Str *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    str_add_2(self, data, data_size, 0);

    trace_log_pop();
}

void str_add_first_3(Str *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    str_add_3(self, data, 0);

    trace_log_pop();
}

void str_add_last_1(Str *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    if (self->size > 0) {
        str_add_1(self, data, self->size);
    }
    else {
        str_add_first_1(self, data);
    }

    trace_log_pop();
}

void str_add_last_2(Str *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    if (self->size > 0) {
        str_add_2(self, data, data_size, self->size);
    }
    else {
        str_add_first_2(self, data, data_size);
    }

    trace_log_pop();
}

void str_add_last_3(Str *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    if (self->size > 0) {
        str_add_3(self, data, self->size);
    }
    else {
        str_add_first_3(self, data);
    }

    trace_log_pop();
}

char str_at(Str const *const self, USize const index) {
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index >= self->size", index >= self->size);

    return (char) self->data[index];
}

bool str_compare_equal_1(Str const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const match = str_compare_equal_2(self, data, char_length(data));

    trace_log_pop();

    return match;
}

bool str_compare_equal_2(Str const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const match = char_compare_equal_2(self->data, self->size, (char*) data, data_size);

    trace_log_pop();

    return match;
}

bool str_compare_equal_3(Str const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = str_compare_equal_2(self, data->data, data->size);

    trace_log_pop();

    return match;
}

bool str_compare_equal_comptime_1(Str const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const match = str_compare_equal_comptime_2(self, data, char_length(data));

    trace_log_pop();

    return match;
}

bool str_compare_equal_comptime_2(Str const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = char_compare_equal_comptime_2(self->data, self->size, (char*) data, data_size);

    trace_log_pop();

    return match;
}

bool str_compare_equal_comptime_3(Str const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = str_compare_equal_comptime_2(self, data->data, data->size);

    trace_log_pop();

    return match;
}

bool str_compare_iequal_1(Str const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const match = str_compare_iequal_2(self, data, char_length(data));

    trace_log_pop();

    return match;
}

bool str_compare_iequal_2(Str const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const match = char_compare_iequal_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return match;
}

bool str_compare_iequal_3(Str const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = str_compare_iequal_2(self, data->data, data->size);

    trace_log_pop();

    return match;
}

bool str_compare_iequal_comptime_1(Str const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const match = str_compare_iequal_comptime_2(self, data, char_length(data));

    trace_log_pop();

    return match;
}

bool str_compare_iequal_comptime_2(Str const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = char_compare_iequal_comptime_2(self->data, self->size, (char*) data, data_size);

    trace_log_pop();

    return match;
}

bool str_compare_iequal_comptime_3(Str const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const match = str_compare_iequal_comptime_2(self, data->data, data->size);

    trace_log_pop();

    return match;
}

bool str_contains_1(Str const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const value = str_contains_2(self, data, char_length(data));

    trace_log_pop();

    return value;
}

bool str_contains_2(Str const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const value = char_contains_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool str_contains_3(Str const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = str_contains_2(self, data->data, data->size);

    trace_log_pop();

    return value;
}

void str_copy_1(Str *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    str_copy_2(self, data, char_length(data));

    trace_log_pop();
}

void str_copy_2(Str *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    if (self->size == data_size) {
        char_copy_2(self->data, data, data_size);
    }
    else {
        if (self->data != nullptr) {
#ifdef ARENA_IMPLEMENTATION
            allocator_release(self->data, self->allocator);
#else
            allocator_release(self->data);
#endif // ARENA_IMPLEMENTATION
        }

#ifdef ARENA_IMPLEMENTATION
        if (self->allocator != nullptr) {
            *self = str_alloc_init_static(data, data_size, self->allocator);
        }
        else {
            *self = str_init_static(data, data_size);
        }
#else
        *self = str_init_static(data, data_size);
#endif // ARENA_IMPLEMENTATION
    }

    trace_log_pop();
}

void str_copy_3(Str *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    str_copy_2(self, data->data, data->size);

    trace_log_pop();
}

void str_delete(Str **const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "*self", (void*) *self);

    str_uninit(*self);

    memory_delete((void**) self);

    trace_log_pop();
}

bool str_empty(Str const *const self) {
    error_check_null(LOG_METADATA, "self", (void*) self);

    return self->size == 0;
}

bool str_ends_with_1(Str const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const value = str_ends_with_2(self, data, char_length(data));

    trace_log_pop();

    return value;
}

bool str_ends_with_2(Str const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const value = char_ends_with_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool str_ends_with_3(Str const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = str_ends_with_2(self, data->data, data->size);

    trace_log_pop();

    return value;
}

void str_erase(Str *const self, USize const from, USize const to) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "from", from, "self->size", self->size, "from >= self->size", from >= self->size);
    error_check_out_of_bound_uint(LOG_METADATA, "to", to, "self->size", self->size, "to > self->size", to > self->size);

    if (from < to) {
        char_erase_2(self->data, self->size, from, to - 1);

        self->size -= to - from;
    }

    trace_log_pop();
}

void str_fill(Str *const self, char const c) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (!str_empty(self)) {
        char_fill(self->data, self->size, c);
    }

    trace_log_pop();
}

USize str_find_1(Str const *const self, USize const self_index, char const *const data) {
    trace_log_push(LOG_METADATA);

    USize const value = str_find_2(self, self_index, data, char_length(data));

    trace_log_pop();

    return value;
}

USize str_find_2(Str const *const self, USize const self_index, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize const value = char_find_3(self->data, self->size, self_index, data, data_size);

    trace_log_pop();

    return value;
}

USize str_find_3(Str const *const self, USize const self_index, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    USize const value = str_find_2(self, self_index, data->data, data->size);

    trace_log_pop();

    return value;
}

USize str_find_any_1(Str const *const self, char const *const set) {
    trace_log_push(LOG_METADATA);

    USize const value = str_find_any_2(self, set, char_length(set));

    trace_log_pop();

    return value;
}

USize str_find_any_2(Str const *const self, char const *const set, USize const set_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "set", (void*) set);
    error_check_non_value_uint(LOG_METADATA, "set_size", set_size);

    USize const value = char_find_first_2(self->data, self->size, set, set_size);

    trace_log_pop();

    return value;
}

USize str_find_count_1(Str const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    USize const value = str_find_count_2(self, data, char_length(data));

    trace_log_pop();

    return value;
}

USize str_find_count_2(Str const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize const value = char_find_count_3(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool str_find_exists_1(Str const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const value = str_find_exists_2(self, data, char_length(data));

    trace_log_pop();

    return value;
}

bool str_find_exists_2(Str const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const value = char_find_exists_3(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool str_find_exists_3(Str const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = str_find_exists_2(self, data->data, data->size);

    trace_log_pop();

    return value;
}

USize str_find_reverse_1(Str const *const self, USize const self_index, char const *const data) {
    trace_log_push(LOG_METADATA);

    USize const value = str_find_reverse_2(self, self_index, data, char_length(data));

    trace_log_pop();

    return value;
}

USize str_find_reverse_2(Str const *const self, USize const self_index, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize const value = char_find_reverse_3(self->data, self->size, self_index, data, data_size);

    trace_log_pop();

    return value;
}

Str str_format(char const *const format, ...) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "format", (void*) format);

    va_list args;
    va_start(args, format);

    va_list args_copy;
    va_copy(args_copy, args);

    int const needed = vsnprintf(nullptr, 0, format, args_copy);

    va_end(args_copy);

    Str str = str_init_1();

    if (needed > 0) {
        USize const size = (USize) needed;
        char *const buffer = memory_alloc(size + CHAR_END_CHARACTER);

        if (buffer != nullptr) {
            vsnprintf(buffer, size + CHAR_END_CHARACTER, format, args);

            str.data = buffer;
            str.size = size;
        }
    }

    va_end(args);

    trace_log_pop();

    return str;
}

Str str_from_numbers_float_1(FSize const number) {
    trace_log_push(LOG_METADATA);

    char buffer[128] = DEFAULT_INITIALIZATION;

    char_from_numbers_float_1(buffer, sizeof(buffer), number);

    Str const str = str_init_static(buffer, char_length(buffer));

    trace_log_pop();

    return str;
}

Str str_from_numbers_float_2(FSize const number, U8 const precision) {
    trace_log_push(LOG_METADATA);

    char buffer[128] = DEFAULT_INITIALIZATION;

    char_from_numbers_float_2(buffer, sizeof(buffer), number, precision);

    Str const str = str_init_static(buffer, char_length(buffer));

    trace_log_pop();

    return str;
}

Str str_from_numbers_int_1(ISize const number) {
    trace_log_push(LOG_METADATA);

    Str const str = str_from_numbers_int_2(number, 0);

    trace_log_pop();

    return str;
}

Str str_from_numbers_int_2(ISize const number, U8 const padding) {
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    Str const str = str_alloc_from_numbers_int_2(number, padding, nullptr);
#else
    Str const str = _str_from_numbers_int(number, padding);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return str;
}

Str str_from_numbers_uint_1(USize const number) {
    trace_log_push(LOG_METADATA);

    Str const str = str_from_numbers_uint_2(number, 0);

    trace_log_pop();

    return str;
}

Str str_from_numbers_uint_2(USize const number, U8 const padding) {
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    Str const str = str_alloc_from_numbers_uint_2(number, padding, nullptr);
#else
    Str const str = _str_from_numbers_uint(number, padding);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return str;
}

char* str_get_data(Str const *const self) {
    error_check_null(LOG_METADATA, "self", (void*) self);

    return self->data;
}

USize str_get_size(Str const *const self) {
    error_check_null(LOG_METADATA, "self", (void*) self);

    return self->size;
}

Str str_init_1(void) {
#ifdef ARENA_IMPLEMENTATION
    Str const str = _str_init(nullptr);
#else
    Str const str = _str_init();
#endif // ARENA_IMPLEMENTATION

    return str;
}

Str str_init_2(char *const data) {
    error_check_null(LOG_METADATA, "data", (void*) data);

    Str const str = str_init_3(data, char_length(data));

    return str;
}

Str str_init_3(char *const data, USize const data_size) {
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    Str str = str_init_1();

    str.data = data;
    str.size = data_size;

    return str;
}

Str str_init_4(Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    Str const str = str_init_static(data->data, data->size);

    trace_log_pop();

    return str;
}

Str str_init_static(char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    char *const char_new = memory_alloc(data_size + CHAR_END_CHARACTER);

    char_copy_3(char_new, data_size + CHAR_END_CHARACTER, data, data_size);

    Str str = str_init_3(char_new, data_size);

    trace_log_pop();

    return str;
}

Str str_from_replace_1(Str const *const self, char const *const find, char const *const replace) {
    trace_log_push(LOG_METADATA);

    Str const str = str_from_replace_2(self, find, char_length(find), replace, char_length(replace));

    trace_log_pop();

    return str;
}

Str str_from_replace_2(Str const *const self, char const *const find, USize const find_size, char const *const replace, USize const replace_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "find", (void*) find);
    error_check_non_value_uint(LOG_METADATA, "find_size", find_size);
    error_check_null(LOG_METADATA, "replace", (void*) replace);

    char *const data = char_new_replace_2(self->data, self->size, find, find_size, replace, replace_size);
    Str buffer = str_init_1();

    if (data != nullptr) {
        buffer.data = data;
        buffer.size = char_length(data);
    }

    trace_log_pop();

    return buffer;
}

Str str_from_trim(Str const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    char *const data = char_from_trim_2(self->data, self->size);
    Str buffer = str_init_1();

    if (data != nullptr) {
        buffer.data = data;
        buffer.size = char_length(data);
    }

    trace_log_pop();

    return buffer;
}

Str str_join_1(Str const *const *const parts, USize const count, char const *const separator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "separator", (void*) separator);

    Str const str = str_join_2(parts, count, separator, char_length(separator));

    trace_log_pop();

    return str;
}

Str str_join_2(Str const *const *const parts, USize const count, char const *const separator, USize const separator_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "parts", (void*) parts);
    error_check_non_value_uint(LOG_METADATA, "count", count);
    error_check_null(LOG_METADATA, "separator", (void*) separator);

    Str str = str_init_1();

    for (USize i = 0; i < count; ++i) {
        error_check_null(LOG_METADATA, "parts[i]", (void*) parts[i]);

        if (parts[i]->size > 0) {
            str_add_last_3(&str, parts[i]);
        }

        if (separator_size > 0 && i + 1 < count) {
            str_add_last_2(&str, separator, separator_size);
        }
    }

    trace_log_pop();

    return str;
}

void str_lower(Str *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (!str_empty(self)) {
        char_lower_2(self->data, self->size);
    }

    trace_log_pop();
}

void str_move_1(Str *const self, char **const data) {
    trace_log_push(LOG_METADATA);

    str_move_2(self, data, char_length(*data));

    trace_log_pop();
}

void str_move_2(Str *const self, char **const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "*data", (void*) *data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    str_uninit(self);

    self->data = *data;
    self->size = data_size;

    *data = nullptr;

    trace_log_pop();
}

void str_move_3(Str *const self, Str **const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_null(LOG_METADATA, "*data", (void*) *data);

    str_uninit(self);

    self->data = (*data)->data;
    self->size = (*data)->size;

    (*data)->data = nullptr;
    (*data)->size = 0;

    *data = nullptr;

    trace_log_pop();
}

Str* str_new_1(void) {
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    Str const *const str = _str_new(nullptr);
#else
    Str const *const str = _str_new();
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return (Str*) str;
}

Str* str_new_2(char *const data) {
    trace_log_push(LOG_METADATA);

    Str const *const str = str_new_3(data, char_length(data));

    trace_log_pop();

    return (Str*) str;
}

Str* str_new_3(char *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    Str *const str = str_new_1();

    *str = str_init_3(data, data_size);

    trace_log_pop();

    return str;
}

Str* str_new_4(Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    Str *const str = str_new_1();

    *str = str_init_4(data);

    trace_log_pop();

    return str;
}

Str* str_new_static(char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    Str *const str = str_new_1();

    *str = str_init_static(data, data_size);

    trace_log_pop();

    return str;
}

void str_print(Str const *const self, char const *const data, bool const log) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    int const display_size = self->size <= (USize) I32_MAX ? (int) self->size : I32_MAX;

    if (log) {
        log_message_2(LOG_LEVEL_INFO, LOG_METADATA, "Str %s:\n", data);
        log_message_2(LOG_LEVEL_INFO, LOG_METADATA, "\tdata: %.*s\n", display_size, self->data);
        log_message_2(LOG_LEVEL_INFO, LOG_METADATA, "\tsize : %zu\n", self->size);
    }
    else {
        printf("Str %s:\n", data);
        printf("\tdata: %.*s\n", display_size, self->data);
        printf("\tsize: %zu\n", self->size);
    }

    trace_log_pop();
}

void str_remove(Str *const self, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index >= self->size", index >= self->size);

    char_remove_2(&self->data, self->size, index);

    self->size -= 1;

    trace_log_pop();
}

void str_repeat(Str *const self, USize const count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "count", count);

    if (str_empty(self)) {
        trace_log_pop();

        return;
    }

    error_check_out_of_bound_uint(LOG_METADATA, "count", count, "USIZE_MAX / self->size", USIZE_MAX / self->size, "self->size * count overflows USize", count > USIZE_MAX / self->size);

    USize const new_size = self->size * count;

#ifdef ARENA_IMPLEMENTATION
    if (!memory_empty(self->allocator)) {
        char *const arena_buffer = char_alloc_repeat_2(self->data, self->size, count, self->allocator);

        str_uninit(self);

        self->data = arena_buffer;
        self->size = new_size;

        trace_log_pop();

        return;
    }
#endif // ARENA_IMPLEMENTATION

    char *const buffer = char_repeat_2(self->data, self->size, count);

    str_uninit(self);

    self->data = buffer;
    self->size = new_size;

    trace_log_pop();
}

void str_replace_1(Str *const self, char const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    str_replace_2(self, data, char_length(data), index);

    trace_log_pop();
}

void str_replace_2(Str *const self, char const *const data, USize const data_size, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index >= self->size", index >= self->size);
    error_check_out_of_bound_uint(LOG_METADATA, "data_size", data_size, "self->size - index", self->size - index, "data_size >= self->size - index", data_size >= self->size - index);

    for (USize i = 0; i < data_size; ++i) {
        self->data[index + i] = data[i];
    }

    trace_log_pop();
}

void str_replace_3(Str *const self, Str const *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    str_replace_2(self, data->data, data->size, index);

    trace_log_pop();
}

void str_reverse(Str *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (!str_empty(self)) {
        char_reverse_2(self->data, self->size);
    }

    trace_log_pop();
}

void str_set_size(Str *const self, USize const size) {
    error_check_null(LOG_METADATA, "self", (void*) self);

    self->size = size;
}

Str str_slice(Str const *const self, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index >= self->size", index >= self->size);

    Str const str = str_init_static((char*) self->data + index, self->size - index);

    trace_log_pop();

    return str;
}

Str str_slice_range(Str const *const self, USize const from, USize const to) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "from", from, "to", to, "from >= to", from >= to);
    error_check_out_of_bound_uint(LOG_METADATA, "from", from, "self->size", self->size, "from >= self->size", from >= self->size);
    error_check_out_of_bound_uint(LOG_METADATA, "to", to, "self->size", self->size, "to >= self->size", to >= self->size);

    USize const buffer_size = to - from + 1;
#ifdef ARENA_IMPLEMENTATION
    char *const buffer = allocator_borrow(buffer_size + CHAR_END_CHARACTER, self->allocator);
#else
    char *const buffer = allocator_borrow(buffer_size + CHAR_END_CHARACTER);
#endif // ARENA_IMPLEMENTATION

    for (USize i = 0; i < buffer_size; ++i) {
        buffer[i] = self->data[from + i];
    }

    buffer[buffer_size] = '\0';

    Str const str = str_init_3(buffer, buffer_size);

    trace_log_pop();

    return str;
}

Str str_split_1(Str const *const self, char const *const delimiter) {
    trace_log_push(LOG_METADATA);

    Str const str = str_split_2(self, delimiter, char_length(delimiter));

    trace_log_pop();

    return str;
}

Str str_split_2(Str const *const self, char const *const delimiter, USize const delimiter_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "delimiter", (void*) delimiter);
    error_check_non_value_uint(LOG_METADATA, "delimiter_size", delimiter_size);

    USize const index = char_find_3(self->data, self->size, 0, (char*) delimiter, delimiter_size);
    USize const split_size = index == CHAR_NPOS ? self->size : index;
    Str const str = split_size > 0 ? str_init_static(self->data, split_size) : str_init_1();

    trace_log_pop();

    return str;
}

Str str_split_3(Str const *const self, Str const *const delimiter) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "delimiter", (void*) delimiter);

    Str const str = str_split_2(self, delimiter->data, delimiter->size);

    trace_log_pop();

    return str;
}

bool str_split_next(Str const *const self, char const *const delimiter, USize const delimiter_size, USize *const index, USize *const token_from, USize *const token_size) {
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

bool str_starts_with_1(Str const *const self, char const *const data) {
    trace_log_push(LOG_METADATA);

    bool const value = str_starts_with_2(self, data, char_length(data));

    trace_log_pop();

    return value;
}

bool str_starts_with_2(Str const *const self, char const *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    bool const value = char_starts_with_2(self->data, self->size, data, data_size);

    trace_log_pop();

    return value;
}

bool str_starts_with_3(Str const *const self, Str const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);

    bool const value = str_starts_with_2(self, data->data, data->size);

    trace_log_pop();

    return value;
}

FSize str_to_numbers_float(Str const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    FSize const value = char_to_numbers_float_2(self->data, self->size);

    trace_log_pop();

    return value;
}

ISize str_to_numbers_int(Str const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    ISize const value = char_to_numbers_int_2(self->data, self->size);

    trace_log_pop();

    return value;
}

USize str_to_numbers_uint(Str const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize const value = char_to_numbers_uint_2(self->data, self->size);

    trace_log_pop();

    return value;
}

void str_trim(Str *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

#ifdef ARENA_IMPLEMENTATION
    if (!memory_empty(self->allocator)) {
        str_alloc_trim(self, self->allocator);

        trace_log_pop();

        return;
    }
#endif // ARENA_IMPLEMENTATION

    Str const buffer = str_from_trim(self);

    str_uninit(self);

    *self = buffer;

    trace_log_pop();
}

void str_uninit(Str *const self) {
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    _str_uninit(self, self->allocator);
#else
    _str_uninit(self);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();
}

void str_upper(Str *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (!str_empty(self)) {
        char_upper_2(self->data, self->size);
    }

    trace_log_pop();
}
// @audited cfw style=4a1f92c2c349 memsec=4a1f92c2c349 test=4a1f92c2c349