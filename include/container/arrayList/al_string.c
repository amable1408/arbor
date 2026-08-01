#include <container/arrayList/al_string.h>

#define _AL_STRING_GROWTH_FACTOR 2
//---------------------------------------------------------------------
#ifdef ARENA_IMPLEMENTATION
static AL_String _al_string_init(Arena *allocator)
#else
static AL_String _al_string_init(void)
#endif // ARENA_IMPLEMENTATION
{
    AL_String al_string = DEFAULT_INITIALIZATION;
    
#ifdef ARENA_IMPLEMENTATION
    if (allocator != nullptr) {
        al_string.allocator = allocator;
    }
#endif // ARENA_IMPLEMENTATION

    return al_string;
}
//---------------------------------------------------------------------
#ifdef ARENA_IMPLEMENTATION
AL_String al_string_alloc_init_1(Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    AL_String al_string = _al_string_init(allocator);

    trace_log_pop();

    return al_string;
}

AL_String al_string_alloc_init_2(USize const capacity, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_String al_string = al_string_alloc_init_1(allocator);

    al_string.capacity = capacity;

    al_string.data = (String*) allocator_borrow(sizeof(String) * al_string.capacity, allocator);

    trace_log_pop();

    return al_string;
}

AL_String al_string_alloc_init_3(String *const data, USize const data_size, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_String al_string = al_string_alloc_init_2(data_size, allocator);

    for (USize i = 0; i < al_string.capacity; ++i) {
        al_string.data[i] = data[i];

        al_string.size += 1;
    }

    trace_log_pop();

    return al_string;
}

AL_String* al_string_alloc_new_1(Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);
    
    AL_String *const al_string = (AL_String*) allocator_borrow(sizeof(AL_String), allocator);

    *al_string = al_string_alloc_init_1(allocator);

    trace_log_pop();

    return al_string;
}

AL_String* al_string_alloc_new_2(USize const capacity, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_String *const al_string = al_string_alloc_new_1(allocator);

    *al_string = al_string_alloc_init_1(allocator);

    trace_log_pop();

    return al_string;
}

AL_String* al_string_alloc_new_3(String *const data, USize const data_size, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_String *const al_string = al_string_alloc_new_1(allocator);

    *al_string = al_string_alloc_init_3(data, data_size, allocator);

    trace_log_pop();

    return al_string;
}
#endif // ARENA_IMPLEMENTATION
//---------------------------------------------------------------------
void al_string_add(AL_String *const self, String *const data, USize const index) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index > self->size", index > self->size);
    
    if (self->size == self->capacity) {
        if (self->capacity == 0) {
            al_string_reserve(self, math_round_f(1 * _AL_STRING_GROWTH_FACTOR));
        }
        else {
            al_string_reserve(self, math_round_f(self->capacity * _AL_STRING_GROWTH_FACTOR));
        }
    }
    
    if (index == self->size - 1 || self->size == 0) {
        if (data == nullptr) {
            self->data[self->size] = string_init_1();
        }
        else {
            self->data[self->size] = *data;
        }
    }
    else {
        for (USize i = self->size; i > 0; --i) {
            if (i == index) {
                if (data == nullptr) {
                    self->data[i] = string_init_1();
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

void al_string_add_first(AL_String *const self, String *const data) {
    trace_log_push(LOG_METADATA);
    
    al_string_add(self, data, 0);

    trace_log_pop();
}

void al_string_add_last(AL_String *const self, String *const data) {
    trace_log_push(LOG_METADATA);
    
    if (self->size > 0) {
        al_string_add(self, data, self->size - 1);
    }
    else {
        al_string_add_first(self, data);
    }

    trace_log_pop();
}

String* al_string_at(AL_String const *const self, USize const index) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->capacity", self->capacity, "index >= self->capacity", index >= self->capacity);

    trace_log_pop();

    return (String*) &(self->data[index]);
}

String* al_string_back(AL_String const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return (String*) &(self->data[self->size - 1]);
}

void al_string_clear(AL_String *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    for (USize i = 0; i < self->size; ++i) {
        string_clear(&self->data[i]);
    }

    self->size = 0;

    trace_log_pop();
}

void al_string_delete(AL_String **const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "*self", (void*) *self);

    al_string_clear(*self);

    (*self)->capacity = 0;

#ifdef ARENA_IMPLEMENTATION
    allocator_release((void*) (*self)->data, (*self)->allocator);
    allocator_release((void*) (*self), (*self)->allocator);
#else
    allocator_release((void*) (*self)->data);
    allocator_release((void*) (*self));
#endif // ARENA_IMPLEMENTATION
}

bool al_string_empty(AL_String const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->capacity == 0;
}

String* al_string_front(AL_String const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return (String*) &(self->data[0]);
}

USize al_string_get_capacity(AL_String const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->capacity;
}

String* al_string_get_data(AL_String const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->data;
}

USize al_string_get_size(AL_String const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->size;
}

AL_String al_string_init_1(void) {
#ifdef ARENA_IMPLEMENTATION
    return _al_string_init(nullptr);
#else
    return _al_string_init();
#endif // ARENA_IMPLEMENTATION
}

AL_String al_string_init_2(USize const capacity) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_String al_string = al_string_init_1();

    al_string.capacity = capacity;

#ifdef ARENA_IMPLEMENTATION
    al_string.data = (String*) allocator_borrow(sizeof(String) * al_string.capacity, nullptr);
#else
    al_string.data = (String*) allocator_borrow(sizeof(String) * al_string.capacity);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return al_string;
}

AL_String al_string_init_3(String *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_String al_string = al_string_init_2(data_size);

    for (USize i = 0; i < al_string.capacity; ++i) {
        al_string.data[i] = data[i];

        al_string.size += 1;
    }

    trace_log_pop();

    return al_string;
}

AL_String* al_string_new_1(void) {
    trace_log_push(LOG_METADATA);
    
#ifdef ARENA_IMPLEMENTATION
    AL_String *const al_string = (AL_String*) allocator_borrow(sizeof(AL_String), nullptr);
#else
    AL_String *const al_string = (AL_String*) allocator_borrow(sizeof(AL_String));
#endif // ARENA_IMPLEMENTATION

    *al_string = al_string_init_1();

    trace_log_pop();
    
    return al_string;
}

AL_String* al_string_new_2(USize const capacity) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_String *const al_string = al_string_new_1();

    *al_string = al_string_init_1();

    trace_log_pop();

    return al_string;
}

AL_String* al_string_new_3(String *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_String *const al_string = al_string_new_1();

    *al_string = al_string_init_3(data, data_size);

    trace_log_pop();

    return al_string;
}

void al_string_remove(AL_String *const self, USize const index) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index >= self->size", index >= self->size);

    if (index < self->size - 1) {
        for (USize i = index; i < self->size - 1; ++i) {
            self->data[i] = self->data[i + 1];
        }
    }

    string_clear(&self->data[self->size - 1]);

    self->data[self->size - 1] = string_init_1();

    self->size -= 1;

    trace_log_pop();
}

void al_string_remove_first(AL_String *const self) {
    trace_log_push(LOG_METADATA);
    
    al_string_remove(self, 0);

    trace_log_pop();
}

void al_string_remove_last(AL_String *const self) {
    trace_log_push(LOG_METADATA);
    
    al_string_remove(self, self->size - 1);

    trace_log_pop();
}

void al_string_reserve(AL_String *const self, USize const capacity) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    if (capacity > self->capacity) {
        String *const buffer = self->data;

        self->capacity = capacity;

#ifdef ARENA_IMPLEMENTATION
        self->data = (String*) allocator_borrow(sizeof(String) * self->capacity, nullptr);
#else
        self->data = (String*) allocator_borrow(sizeof(String) * self->capacity);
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

void al_string_shrink(AL_String *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    if (self->size < self->capacity) {
        String *const buffer = self->data;

        self->capacity = self->size;

#ifdef ARENA_IMPLEMENTATION
        self->data = (String*) allocator_borrow(sizeof(String) * self->capacity, nullptr);
#else
        self->data = (String*) allocator_borrow(sizeof(String) * self->capacity);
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

void al_string_uninit(AL_String *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    al_string_clear(self);

#ifdef ARENA_IMPLEMENTATION
    allocator_release((void*) self->data, self->allocator);
#else
    allocator_release((void*) self->data);
#endif // ARENA_IMPLEMENTATION

#ifdef MEMORY_NON_DANGLING_POINTER
    self->data = nullptr;
#endif // MEMORY_NON_DANGLING_POINTER

    self->capacity = 0;

    trace_log_pop();
}
// @audited cfw memsec=1dd311626cd7