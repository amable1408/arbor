#include <container/arrayList/al_u64.h>

#define _AL_U64_GROWTH_FACTOR 2
//---------------------------------------------------------------------
#ifdef ARENA_IMPLEMENTATION
static AL_U64 _al_u64_init(Arena *allocator)
#else
static AL_U64 _al_u64_init(void)
#endif // ARENA_IMPLEMENTATION
{
    AL_U64 al_u64 = DEFAULT_INITIALIZATION;
    
#ifdef ARENA_IMPLEMENTATION
    if (allocator != nullptr) {
        al_u64.allocator = allocator;
    }
#endif // ARENA_IMPLEMENTATION

    return al_u64;
}
//---------------------------------------------------------------------
#ifdef ARENA_IMPLEMENTATION
AL_U64 al_u64_alloc_init_1(Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    AL_U64 al_u64 = _al_u64_init(allocator);

    trace_log_pop();

    return al_u64;
}

AL_U64 al_u64_alloc_init_2(USize const capacity, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_U64 al_u64 = al_u64_alloc_init_1(allocator);

    al_u64.capacity = capacity;

    al_u64.data = (U64*) allocator_borrow(sizeof(U64) * al_u64.capacity, allocator);

    trace_log_pop();

    return al_u64;
}

AL_U64 al_u64_alloc_init_3(U64 *const data, USize const data_size, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_U64 al_u64 = al_u64_alloc_init_2(data_size, allocator);

    for (USize i = 0; i < al_u64.capacity; ++i) {
        al_u64.data[i] = data[i];

        al_u64.size += 1;
    }

    trace_log_pop();

    return al_u64;
}

AL_U64* al_u64_alloc_new_1(Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);
    
    AL_U64 *const al_u64 = (AL_U64*) allocator_borrow(sizeof(AL_U64), allocator);

    *al_u64 = al_u64_alloc_init_1(allocator);

    trace_log_pop();
    
    return al_u64;
}

AL_U64* al_u64_alloc_new_2(USize const capacity, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_U64 *const al_u64 = al_u64_alloc_new_1(allocator);

    *al_u64 = al_u64_alloc_init_2(capacity, allocator);

    trace_log_pop();

    return al_u64;
}

AL_U64* al_u64_alloc_new_3(U64 *const data, USize const data_size, Arena *allocator) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_U64 *const al_u64 = al_u64_alloc_new_1(allocator);

    *al_u64 = al_u64_alloc_init_3(data, data_size, allocator);

    trace_log_pop();

    return al_u64;
}
#endif // ARENA_IMPLEMENTATION
//---------------------------------------------------------------------
void al_u64_add(AL_U64 *const self, U64 const data, USize const index) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index > self->size", index > self->size);

    if (self->size == self->capacity) {
        if (self->capacity == 0) {
            al_u64_reserve(self, math_round_f(1 * _AL_U64_GROWTH_FACTOR));
        }
        else {
            al_u64_reserve(self, math_round_f(self->capacity * _AL_U64_GROWTH_FACTOR));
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

void al_u64_add_first(AL_U64 *const self, U64 const data) {
    trace_log_push(LOG_METADATA);
    
    al_u64_add(self, data, 0);

    trace_log_pop();
}

void al_u64_add_last(AL_U64 *const self, U64 const data) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    al_u64_add(self, data, self->size);

    trace_log_pop();
}

U64* al_u64_at(AL_U64 const *const self, USize const index) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->capacity", self->capacity, "index >= self->capacity", index >= self->capacity);

    trace_log_pop();

    return (U64*) &(self->data[index]);
}

U64* al_u64_back(AL_U64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return (U64*) &(self->data[self->size - 1]);
}

void al_u64_clear(AL_U64 *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    for (USize i = 0; i < self->size; ++i) {
        self->data[i] = 0.0;
    }

    self->size = 0;

    trace_log_pop();
}

void al_u64_delete(AL_U64 **const self) {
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

bool al_u64_empty(AL_U64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->size == 0;
}

U64* al_u64_front(AL_U64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return (U64*) &(self->data[0]);
}

USize al_u64_get_capacity(AL_U64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->capacity;
}

U64* al_u64_get_data(AL_U64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->data;
}

USize al_u64_get_size(AL_U64 const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->size;
}

AL_U64 al_u64_init_1(void) {
#ifdef ARENA_IMPLEMENTATION
    return _al_u64_init(nullptr);
#else
    return _al_u64_init();
#endif // ARENA_IMPLEMENTATION
}

AL_U64 al_u64_init_2(USize const capacity) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_U64 al_u64 = al_u64_init_1();

    al_u64.capacity = capacity;
#ifdef ARENA_IMPLEMENTATION
    al_u64.data = (U64*) allocator_borrow(sizeof(U64) * al_u64.capacity, nullptr);
#else
    al_u64.data = (U64*) allocator_borrow(sizeof(U64) * al_u64.capacity);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return al_u64;
}

AL_U64 al_u64_init_3(U64 *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_U64 al_u64 = al_u64_init_2(data_size);

    for (USize i = 0; i < al_u64.capacity; ++i) {
        al_u64.data[i] = data[i];

        al_u64.size += 1;
    }

    trace_log_pop();

    return al_u64;
}

AL_U64* al_u64_new_1(void) {
    trace_log_push(LOG_METADATA);
    
#ifdef ARENA_IMPLEMENTATION
    AL_U64 *const al_u64 = (AL_U64*) allocator_borrow(sizeof(AL_U64), nullptr);
#else
    AL_U64 *const al_u64 = (AL_U64*) allocator_borrow(sizeof(AL_U64));
#endif // ARENA_IMPLEMENTATION

    *al_u64 = al_u64_init_1();

    trace_log_pop();
    
    return al_u64;
}

AL_U64* al_u64_new_2(USize const capacity) {
    trace_log_push(LOG_METADATA);
    
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_U64 *const al_u64 = al_u64_new_1();

    *al_u64 = al_u64_init_2(capacity);

    trace_log_pop();

    return al_u64;
}

AL_U64* al_u64_new_3(U64 *const data, USize const data_size) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_U64 *const al_u64 = al_u64_new_1();

    *al_u64 = al_u64_init_3(data, data_size);

    trace_log_pop();

    return al_u64;
}

void al_u64_uninit(AL_U64 *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    
    al_u64_clear(self);
    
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

void al_u64_remove(AL_U64 *const self, USize const index) {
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

void al_u64_remove_first(AL_U64 *const self) {
    trace_log_push(LOG_METADATA);
    
    al_u64_remove(self, 0);

    trace_log_pop();
}

void al_u64_remove_last(AL_U64 *const self) {
    trace_log_push(LOG_METADATA);
    
    al_u64_remove(self, self->size - 1);

    trace_log_pop();
}

void al_u64_reserve(AL_U64 *const self, USize const capacity) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    if (capacity > self->capacity) {
        U64 *const buffer = self->data;

        self->capacity = capacity;

#ifdef ARENA_IMPLEMENTATION
        self->data = (U64*) allocator_borrow(sizeof(U64) * self->capacity, self->allocator);
#else
        self->data = (U64*) allocator_borrow(sizeof(U64) * self->capacity);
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

void al_u64_shrink(AL_U64 *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);

    if (self->size < self->capacity) {
        U64 *const buffer = self->data;

        self->capacity = self->size;

#ifdef ARENA_IMPLEMENTATION
        self->data = (U64*) allocator_borrow(sizeof(U64) * self->capacity, self->allocator);
#else
        self->data = (U64*) allocator_borrow(sizeof(U64) * self->capacity);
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
// @audited cfw style=67532545fb3e memsec=67532545fb3e test=67532545fb3e