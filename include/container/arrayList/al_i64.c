#include <container/arrayList/al_i64.h>

#define _AL_I64_GROWTH_FACTOR 2
//---------------------------------------------------------------------
#ifdef ARENA_IMPLEMENTATION
static AL_I64 _al_i64_init(Arena *allocator)
#else
static AL_I64 _al_i64_init(void)
#endif // ARENA_IMPLEMENTATION
{
    AL_I64 al_i64 = DEFAULT_INITIALIZATION;
    
#ifdef ARENA_IMPLEMENTATION
    if (allocator != nullptr) {
        al_i64.allocator = allocator;
    }
#endif // ARENA_IMPLEMENTATION

    return al_i64;
}
//---------------------------------------------------------------------
#ifdef ARENA_IMPLEMENTATION
AL_I64 al_i64_alloc_init_1(Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    AL_I64 al_i64 = _al_i64_init(allocator);

    trace_log_pop();

    return al_i64;
}

AL_I64 al_i64_alloc_init_2(USize const capacity, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_I64 al_i64 = al_i64_alloc_init_1(allocator);

    al_i64.capacity = capacity;

    al_i64.data = (I64*) allocator_borrow(sizeof(I64) * al_i64.capacity, allocator);

    trace_log_pop();

    return al_i64;
}

AL_I64 al_i64_alloc_init_3(I64 *const data, USize const data_size, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_I64 al_i64 = al_i64_alloc_init_2(data_size, allocator);

    for (USize i = 0; i < al_i64.capacity; ++i) {
        al_i64.data[i] = data[i];

        al_i64.size += 1;
    }

    trace_log_pop();

    return al_i64;
}

AL_I64* al_i64_alloc_new_1(Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);
    
    AL_I64 *const al_i64 = (AL_I64*) allocator_borrow(sizeof(AL_I64), allocator);

    *al_i64 = al_i64_alloc_init_1(allocator);

    trace_log_pop();
    
    return al_i64;
}

AL_I64* al_i64_alloc_new_2(USize const capacity, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_I64 *const al_i64 = al_i64_alloc_new_1(allocator);

    *al_i64 = al_i64_alloc_init_2(capacity, allocator);

    trace_log_pop();

    return al_i64;
}

AL_I64* al_i64_alloc_new_3(I64 *const data, USize const data_size, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_I64 *const al_i64 = al_i64_alloc_new_1(allocator);

    *al_i64 = al_i64_alloc_init_3(data, data_size, allocator);

    trace_log_pop();

    return al_i64;
}
#endif // ARENA_IMPLEMENTATION
//---------------------------------------------------------------------
void al_i64_add(AL_I64 *const self, I64 const data, USize const index) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index > self->size", index > self->size);

    if (self->size == self->capacity) {
        if (self->capacity == 0) {
            al_i64_reserve(self, math_round_f(1 * _AL_I64_GROWTH_FACTOR));
        }
        else {
            al_i64_reserve(self, math_round_f(self->capacity * _AL_I64_GROWTH_FACTOR));
        }
    }

    // Shift [index, size) right by one, then place; when index == size the loop is a
    // no-op and this is a plain append.
    for (USize i = self->size; i > index; i -= 1) {
        self->data[i] = self->data[i - 1];
    }

    self->data[index] = data;

    self->size += 1;

    trace_log_pop();
}

void al_i64_add_first(AL_I64 *const self, I64 const data) {
    trace_log_push(LOG_METADATA);
    
    al_i64_add(self, data, 0);

    trace_log_pop();
}

void al_i64_add_last(AL_I64 *const self, I64 const data) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    al_i64_add(self, data, self->size);

    trace_log_pop();
}

I64* al_i64_at(AL_I64 const *const self, USize const index) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->capacity", self->capacity, "index >= self->capacity", index >= self->capacity);

    trace_log_pop();

    return (I64*) &(self->data[index]);
}

I64* al_i64_back(AL_I64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return (I64*) &(self->data[self->size - 1]);
}

void al_i64_clear(AL_I64 *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    for (USize i = 0; i < self->size; ++i) {
        self->data[i] = 0.0;
    }

    self->size = 0;

    trace_log_pop();
}

void al_i64_delete(AL_I64 **const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "*self", (void*) *self);

    if ((*self)->data != nullptr) {
#ifdef ARENA_IMPLEMENTATION
        allocator_release((void*) (*self)->data, (*self)->allocator);
#else
        allocator_release((void*) (*self)->data);
#endif // ARENA_IMPLEMENTATION
    }

#ifdef ARENA_IMPLEMENTATION
    allocator_release((void*) (*self), (*self)->allocator);
#else
    allocator_release((void*) (*self));
#endif // ARENA_IMPLEMENTATION

    // Clear the caller's handle; never write through *self, which was just released.
#ifdef MEMORY_NON_DANGLING_POINTER
    *self = nullptr;
#endif // MEMORY_NON_DANGLING_POINTER

    trace_log_pop();
}

bool al_i64_empty(AL_I64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->size == 0;
}

I64* al_i64_front(AL_I64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return (I64*) &(self->data[0]);
}

USize al_i64_get_capacity(AL_I64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->capacity;
}

I64* al_i64_get_data(AL_I64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->data;
}

USize al_i64_get_size(AL_I64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->size;
}

AL_I64 al_i64_init_1(void) {
#ifdef ARENA_IMPLEMENTATION
    return _al_i64_init(nullptr);
#else
    return _al_i64_init();
#endif // ARENA_IMPLEMENTATION
}

AL_I64 al_i64_init_2(USize const capacity) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_I64 al_i64 = al_i64_init_1();

    al_i64.capacity = capacity;
#ifdef ARENA_IMPLEMENTATION
    al_i64.data = (I64*) allocator_borrow(sizeof(I64) * al_i64.capacity, nullptr);
#else
    al_i64.data = (I64*) allocator_borrow(sizeof(I64) * al_i64.capacity);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return al_i64;
}

AL_I64 al_i64_init_3(I64 *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_I64 al_i64 = al_i64_init_2(data_size);

    for (USize i = 0; i < al_i64.capacity; ++i) {
        al_i64.data[i] = data[i];

        al_i64.size += 1;
    }

    trace_log_pop();

    return al_i64;
}

AL_I64* al_i64_new_1(void) {
    trace_log_push(LOG_METADATA);
    
#ifdef ARENA_IMPLEMENTATION
    AL_I64 *const al_i64 = (AL_I64*) allocator_borrow(sizeof(AL_I64), nullptr);
#else
    AL_I64 *const al_i64 = (AL_I64*) allocator_borrow(sizeof(AL_I64));
#endif // ARENA_IMPLEMENTATION

    *al_i64 = al_i64_init_1();

    trace_log_pop();
    
    return al_i64;
}

AL_I64* al_i64_new_2(USize const capacity) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_I64 *const al_i64 = al_i64_new_1();

    *al_i64 = al_i64_init_2(capacity);

    trace_log_pop();

    return al_i64;
}

AL_I64* al_i64_new_3(I64 *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_I64 *const al_i64 = al_i64_new_1();

    *al_i64 = al_i64_init_3(data, data_size);

    trace_log_pop();

    return al_i64;
}

void al_i64_uninit(AL_I64 *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    
    al_i64_clear(self);
    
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

void al_i64_remove(AL_I64 *const self, USize const index) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index >= self->size", index >= self->size);

    if (index < self->size - 1) {
        for (USize i = index; i < self->size - 1; ++i) {
            self->data[i] = self->data[i + 1];
        }
    }
    
    self->data[self->size - 1] = 0.0f;

    self->size -= 1;

    trace_log_pop();
}

void al_i64_remove_first(AL_I64 *const self) {
    trace_log_push(LOG_METADATA);
    
    al_i64_remove(self, 0);

    trace_log_pop();
}

void al_i64_remove_last(AL_I64 *const self) {
    trace_log_push(LOG_METADATA);
    
    al_i64_remove(self, self->size - 1);

    trace_log_pop();
}

void al_i64_reserve(AL_I64 *const self, USize const capacity) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    if (capacity > self->capacity) {
        I64 *const buffer = self->data;

        self->capacity = capacity;

#ifdef ARENA_IMPLEMENTATION
        self->data = (I64*) allocator_borrow(sizeof(I64) * self->capacity, self->allocator);
#else
        self->data = (I64*) allocator_borrow(sizeof(I64) * self->capacity);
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

void al_i64_shrink(AL_I64 *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    if (self->size < self->capacity) {
        I64 *const buffer = self->data;

        self->capacity = self->size;

#ifdef ARENA_IMPLEMENTATION
        self->data = (I64*) allocator_borrow(sizeof(I64) * self->capacity, self->allocator);
#else
        self->data = (I64*) allocator_borrow(sizeof(I64) * self->capacity);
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
// @audited cfw style=3cdae94c770d memsec=3cdae94c770d test=3cdae94c770d