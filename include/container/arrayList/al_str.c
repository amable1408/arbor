#include <container/arrayList/al_str.h>

#define _AL_STRING_GROWTH_FACTOR 2
//---------------------------------------------------------------------
#ifdef ARENA_IMPLEMENTATION
static AL_Str _al_str_init(Arena *allocator)
#else
static AL_Str _al_str_init(void)
#endif // ARENA_IMPLEMENTATION
{
    AL_Str al_str = DEFAULT_INITIALIZATION;

#ifdef ARENA_IMPLEMENTATION
    if (allocator != nullptr) {
        al_str.allocator = allocator;
    }
#endif // ARENA_IMPLEMENTATION

    return al_str;
}
//---------------------------------------------------------------------
#ifdef ARENA_IMPLEMENTATION
AL_Str al_str_alloc_init_1(Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    AL_Str al_str = _al_str_init(allocator);

    trace_log_pop();

    return al_str;
}

AL_Str al_str_alloc_init_2(USize const capacity, Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_Str al_str = al_str_alloc_init_1(allocator);

    al_str.capacity = capacity;

    al_str.data = (Str*) allocator_borrow(sizeof(Str) * al_str.capacity, allocator);

    trace_log_pop();

    return al_str;
}

AL_Str al_str_alloc_init_3(Str *const data, USize const data_size, Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_Str al_str = al_str_alloc_init_2(data_size, allocator);

    for (USize i = 0; i < al_str.capacity; ++i) {
        al_str.data[i] = data[i];

        al_str.size += 1;
    }

    trace_log_pop();

    return al_str;
}

AL_Str* al_str_alloc_new_1(Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    AL_Str *const al_str = (AL_Str*) allocator_borrow(sizeof(AL_Str), allocator);

    *al_str = al_str_alloc_init_1(allocator);

    trace_log_pop();

    return al_str;
}

AL_Str* al_str_alloc_new_2(USize const capacity, Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_Str *const al_str = al_str_alloc_new_1(allocator);

    *al_str = al_str_alloc_init_1(allocator);

    trace_log_pop();

    return al_str;
}

AL_Str* al_str_alloc_new_3(Str *const data, USize const data_size, Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_Str *const al_str = al_str_alloc_new_1(allocator);

    *al_str = al_str_alloc_init_3(data, data_size, allocator);

    trace_log_pop();

    return al_str;
}
#endif // ARENA_IMPLEMENTATION
//---------------------------------------------------------------------
void al_str_add(AL_Str *const self, Str *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index > self->size", index > self->size);

    if (self->size == self->capacity) {
        if (self->capacity == 0) {
            al_str_reserve(self, math_round_f(1 * _AL_STRING_GROWTH_FACTOR));
        }
        else {
            al_str_reserve(self, math_round_f(self->capacity * _AL_STRING_GROWTH_FACTOR));
        }
    }

    if (index == self->size - 1 || self->size == 0) {
        if (data == nullptr) {
            self->data[self->size] = str_init_1();
        }
        else {
            self->data[self->size] = *data;
        }
    }
    else {
        for (USize i = self->size; i > 0; --i) {
            if (i == index) {
                if (data == nullptr) {
                    self->data[i] = str_init_1();
                }
                else {
                    self->data[i] = *data;
                }

                break;
            }
            else {
                self->data[i] = self->data[i - 1];
            }
        }
    }

    self->size += 1;

    trace_log_pop();
}

void al_str_add_first(AL_Str *const self, Str *const data) {
    trace_log_push(LOG_METADATA);

    al_str_add(self, data, 0);

    trace_log_pop();
}

void al_str_add_last(AL_Str *const self, Str *const data) {
    trace_log_push(LOG_METADATA);

    if (self->size > 0) {
        al_str_add(self, data, self->size - 1);
    }
    else {
        al_str_add_first(self, data);
    }

    trace_log_pop();
}

Str* al_str_at(AL_Str const *const self, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->capacity", self->capacity, "index >= self->capacity", index >= self->capacity);

    trace_log_pop();

    return (Str*) &(self->data[index]);
}

Str* al_str_back(AL_Str const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return (Str*) &(self->data[self->size - 1]);
}

void al_str_clear(AL_Str *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    for (USize i = 0; i < self->size; ++i) {
        str_uninit(&self->data[i]);
#ifdef ARENA_IMPLEMENTATION
        if (self->data[i].allocator != nullptr) {
            self->data[i] = str_alloc_init_1(self->data[i].allocator);
        }
        else {
            self->data[i] = str_init_1();
        }
#else
        self->data[i] = str_init_1();
#endif // ARENA_IMPLEMENTATION
    }

    self->size = 0;

    trace_log_pop();
}

void al_str_delete(AL_Str **const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "*self", (void*) *self);

    al_str_uninit(*self);

#ifdef ARENA_IMPLEMENTATION
    allocator_release((void*) (*self), (*self)->allocator);
#else
    allocator_release((void*) (*self));
#endif // ARENA_IMPLEMENTATION

#ifdef MEMORY_NON_DANGLING_POINTER
    *self = nullptr;
#endif // MEMORY_NON_DANGLING_POINTER

    trace_log_pop();
}

bool al_str_empty(AL_Str const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    /* Keyed on size, matching al_void/al_u64/al_bool/al_f64. It used to report
     * capacity == 0, i.e. "has never allocated", so a list whose elements had all been
     * removed still claimed to be non-empty. (al_char keeps the capacity reading on
     * purpose - al_al_char calls it as a has-something-to-release guard.) */
    return self->size == 0;
}

Str* al_str_front(AL_Str const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return (Str*) &(self->data[0]);
}

USize al_str_get_capacity(AL_Str const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->capacity;
}

Str* al_str_get_data(AL_Str const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->data;
}

USize al_str_get_size(AL_Str const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->size;
}

AL_Str al_str_init_1(void) {
#ifdef ARENA_IMPLEMENTATION
    return _al_str_init(nullptr);
#else
    return _al_str_init();
#endif // ARENA_IMPLEMENTATION
}

AL_Str al_str_init_2(USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_Str al_str = al_str_init_1();

    al_str.capacity = capacity;

#ifdef ARENA_IMPLEMENTATION
    al_str.data = (Str*) allocator_borrow(sizeof(Str) * al_str.capacity, nullptr);
#else
    al_str.data = (Str*) allocator_borrow(sizeof(Str) * al_str.capacity);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return al_str;
}

AL_Str al_str_init_3(Str *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_Str al_str = al_str_init_2(data_size);

    for (USize i = 0; i < al_str.capacity; ++i) {
        al_str.data[i] = data[i];

        al_str.size += 1;
    }

    trace_log_pop();

    return al_str;
}

AL_Str* al_str_new_1(void) {
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    AL_Str *const al_str = (AL_Str*) allocator_borrow(sizeof(AL_Str), nullptr);
#else
    AL_Str *const al_str = (AL_Str*) allocator_borrow(sizeof(AL_Str));
#endif // ARENA_IMPLEMENTATION

    *al_str = al_str_init_1();

    trace_log_pop();

    return al_str;
}

AL_Str* al_str_new_2(USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_Str *const al_str = al_str_new_1();

    *al_str = al_str_init_1();

    trace_log_pop();

    return al_str;
}

AL_Str* al_str_new_3(Str *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_Str *const al_str = al_str_new_1();

    *al_str = al_str_init_3(data, data_size);

    trace_log_pop();

    return al_str;
}

void al_str_uninit(AL_Str *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    for (USize i = 0; i < self->size; ++i) {
        str_uninit(&self->data[i]);
    }

    if (memory_empty(self->data)) {
        self->capacity = 0;
        self->size = 0;

        trace_log_pop();

        return;
    }

#ifdef ARENA_IMPLEMENTATION
    allocator_release((void*) self->data, self->allocator);
#else
    allocator_release((void*) self->data);
#endif // ARENA_IMPLEMENTATION

#ifdef MEMORY_NON_DANGLING_POINTER
    self->data = nullptr;
#endif // MEMORY_NON_DANGLING_POINTER

    self->capacity = 0;
    self->size = 0;

    trace_log_pop();
}

void al_str_remove(AL_Str *const self, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index >= self->size", index >= self->size);

    /* Released BEFORE the shift. Shifting first overwrites the removed element (leaking
     * its buffer) and leaves data[size - 1] a duplicate of the element now at
     * size - 2, so uninit-ing the tail freed a buffer a live element still points at -
     * a dangling reference and, once that element is released too, a double free. */
    str_uninit(&self->data[index]);

    if (index < self->size - 1) {
        for (USize i = index; i < self->size - 1; i += 1) {
            self->data[i] = self->data[i + 1];
        }
    }

    self->data[self->size - 1] = str_init_1();

    self->size -= 1;

    trace_log_pop();
}

void al_str_remove_first(AL_Str *const self) {
    trace_log_push(LOG_METADATA);

    al_str_remove(self, 0);

    trace_log_pop();
}

void al_str_remove_last(AL_Str *const self) {
    trace_log_push(LOG_METADATA);

    al_str_remove(self, self->size - 1);

    trace_log_pop();
}

void al_str_reserve(AL_Str *const self, USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    if (capacity > self->capacity) {
        Str *const buffer = self->data;

        self->capacity = capacity;

#ifdef ARENA_IMPLEMENTATION
        self->data = (Str*) allocator_borrow(sizeof(Str) * self->capacity, self->allocator);
#else
        self->data = (Str*) allocator_borrow(sizeof(Str) * self->capacity);
#endif // ARENA_IMPLEMENTATION

        for (USize i = 0; i < self->size; ++i) {
            self->data[i] = buffer[i];
        }

        if (buffer != nullptr) {
#ifdef ARENA_IMPLEMENTATION
            allocator_release((void*) buffer, self->allocator);
#else
            allocator_release((void*) buffer);
#endif // ARENA_IMPLEMENTATION
        }
    }

    trace_log_pop();
}

void al_str_shrink(AL_Str *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (self->size < self->capacity) {
        Str *const buffer = self->data;

        self->capacity = self->size;

#ifdef ARENA_IMPLEMENTATION
        self->data = (Str*) allocator_borrow(sizeof(Str) * self->capacity, self->allocator);
#else
        self->data = (Str*) allocator_borrow(sizeof(Str) * self->capacity);
#endif // ARENA_IMPLEMENTATION

        for (USize i = 0; i < self->capacity; ++i) {
            self->data[i] = buffer[i];
        }

#ifdef ARENA_IMPLEMENTATION
        allocator_release((void*) buffer, self->allocator);
#else
        allocator_release((void*) buffer);
#endif // ARENA_IMPLEMENTATION
    }

    trace_log_pop();
}
