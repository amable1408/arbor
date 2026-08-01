#include <container/arrayList/al_void.h>

#define _AL_VOID_GROWTH_FACTOR 2

/*==============================================================================
 * MARK: - Internal
 *============================================================================*/

#ifdef ARENA_IMPLEMENTATION
static AL_Void _al_void_init(Arena *allocator)
#else
static AL_Void _al_void_init(void)
#endif // ARENA_IMPLEMENTATION
{
    AL_Void al_void = DEFAULT_INITIALIZATION;

#ifdef ARENA_IMPLEMENTATION
    if (allocator != nullptr) {
        al_void.allocator = allocator;
    }
#endif // ARENA_IMPLEMENTATION

    return al_void;
}

/*==============================================================================
 * MARK: - Arena Constructors
 *============================================================================*/

#ifdef ARENA_IMPLEMENTATION
AL_Void al_void_alloc_init_1(Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    AL_Void al_void = _al_void_init(allocator);

    trace_log_pop();

    return al_void;
}

AL_Void al_void_alloc_init_2(USize const capacity, Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_Void al_void = al_void_alloc_init_1(allocator);

    al_void.capacity = capacity;
    al_void.data     = (void**) allocator_borrow(sizeof(void*) * al_void.capacity, allocator);

    trace_log_pop();

    return al_void;
}

AL_Void al_void_alloc_init_3(void **const data, USize const data_size, Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_Void al_void = al_void_alloc_init_2(data_size, allocator);

    for (USize i = 0; i < al_void.capacity; i += 1) {
        al_void.data[i] = data[i];

        al_void.size += 1;
    }

    trace_log_pop();

    return al_void;
}

AL_Void* al_void_alloc_new_1(Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    AL_Void *const al_void = (AL_Void*) allocator_borrow(sizeof(AL_Void), allocator);

    *al_void = al_void_alloc_init_1(allocator);

    trace_log_pop();

    return al_void;
}

AL_Void* al_void_alloc_new_2(USize const capacity, Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_Void *const al_void = al_void_alloc_new_1(allocator);

    *al_void = al_void_alloc_init_2(capacity, allocator);

    trace_log_pop();

    return al_void;
}

AL_Void* al_void_alloc_new_3(void **const data, USize const data_size, Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_Void *const al_void = al_void_alloc_new_1(allocator);

    *al_void = al_void_alloc_init_3(data, data_size, allocator);

    trace_log_pop();

    return al_void;
}
#endif // ARENA_IMPLEMENTATION

/*==============================================================================
 * MARK: - Element Access
 *============================================================================*/

void al_void_add(AL_Void *const self, void *const data, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index > self->size", index > self->size);

    if (self->size == self->capacity) {
        USize const grown = (self->capacity == 0) ? _AL_VOID_GROWTH_FACTOR : self->capacity * _AL_VOID_GROWTH_FACTOR;

        al_void_reserve(self, grown);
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

void al_void_add_first(AL_Void *const self, void *const data) {
    trace_log_push(LOG_METADATA);

    al_void_add(self, data, 0);

    trace_log_pop();
}

void al_void_add_last(AL_Void *const self, void *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    al_void_add(self, data, self->size);

    trace_log_pop();
}

void** al_void_at(AL_Void const *const self, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->capacity", self->capacity, "index >= self->capacity", index >= self->capacity);

    trace_log_pop();

    return (void**) &(self->data[index]);
}

void** al_void_back(AL_Void const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return (void**) &(self->data[self->size - 1]);
}

void al_void_clear(AL_Void *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    for (USize i = 0; i < self->size; i += 1) {
        self->data[i] = nullptr;
    }

    self->size = 0;

    trace_log_pop();
}

void al_void_delete(AL_Void **const self) {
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

bool al_void_empty(AL_Void const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->size == 0;
}

void** al_void_front(AL_Void const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return (void**) &(self->data[0]);
}

USize al_void_get_capacity(AL_Void const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->capacity;
}

void** al_void_get_data(AL_Void const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->data;
}

USize al_void_get_size(AL_Void const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    trace_log_pop();

    return self->size;
}

/*==============================================================================
 * MARK: - Heap Constructors
 *============================================================================*/

AL_Void al_void_init_1(void) {
#ifdef ARENA_IMPLEMENTATION
    return _al_void_init(nullptr);
#else
    return _al_void_init();
#endif // ARENA_IMPLEMENTATION
}

AL_Void al_void_init_2(USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_Void al_void = al_void_init_1();

    al_void.capacity = capacity;
#ifdef ARENA_IMPLEMENTATION
    al_void.data = (void**) allocator_borrow(sizeof(void*) * al_void.capacity, nullptr);
#else
    al_void.data = (void**) allocator_borrow(sizeof(void*) * al_void.capacity);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return al_void;
}

AL_Void al_void_init_3(void **const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_Void al_void = al_void_init_2(data_size);

    for (USize i = 0; i < al_void.capacity; i += 1) {
        al_void.data[i] = data[i];

        al_void.size += 1;
    }

    trace_log_pop();

    return al_void;
}

AL_Void* al_void_new_1(void) {
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    AL_Void *const al_void = (AL_Void*) allocator_borrow(sizeof(AL_Void), nullptr);
#else
    AL_Void *const al_void = (AL_Void*) allocator_borrow(sizeof(AL_Void));
#endif // ARENA_IMPLEMENTATION

    *al_void = al_void_init_1();

    trace_log_pop();

    return al_void;
}

AL_Void* al_void_new_2(USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    AL_Void *const al_void = al_void_new_1();

    *al_void = al_void_init_2(capacity);

    trace_log_pop();

    return al_void;
}

AL_Void* al_void_new_3(void **const data, USize const data_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "data", (void*) data);
    error_check_non_value_uint(LOG_METADATA, "data_size", data_size);

    AL_Void *const al_void = al_void_new_1();

    *al_void = al_void_init_3(data, data_size);

    trace_log_pop();

    return al_void;
}

/*==============================================================================
 * MARK: - Removal and Capacity
 *============================================================================*/

void al_void_remove(AL_Void *const self, USize const index) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_out_of_bound_uint(LOG_METADATA, "index", index, "self->size", self->size, "index >= self->size", index >= self->size);

    if (index < self->size - 1) {
        for (USize i = index; i < self->size - 1; i += 1) {
            self->data[i] = self->data[i + 1];
        }
    }

    self->data[self->size - 1] = nullptr;

    self->size -= 1;

    trace_log_pop();
}

void al_void_remove_first(AL_Void *const self) {
    trace_log_push(LOG_METADATA);

    al_void_remove(self, 0);

    trace_log_pop();
}

void al_void_remove_last(AL_Void *const self) {
    trace_log_push(LOG_METADATA);

    al_void_remove(self, self->size - 1);

    trace_log_pop();
}

void al_void_reserve(AL_Void *const self, USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    if (capacity > self->capacity) {
        void **const buffer = self->data;

        self->capacity = capacity;

#ifdef ARENA_IMPLEMENTATION
        self->data = (void**) allocator_borrow(sizeof(void*) * self->capacity, self->allocator);
#else
        self->data = (void**) allocator_borrow(sizeof(void*) * self->capacity);
#endif // ARENA_IMPLEMENTATION

        for (USize i = 0; i < self->size; i += 1) {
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

void al_void_shrink(AL_Void *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (self->size < self->capacity) {
        void **const buffer = self->data;

        self->capacity = self->size;

#ifdef ARENA_IMPLEMENTATION
        self->data = (void**) allocator_borrow(sizeof(void*) * self->capacity, self->allocator);
#else
        self->data = (void**) allocator_borrow(sizeof(void*) * self->capacity);
#endif // ARENA_IMPLEMENTATION

        for (USize i = 0; i < self->capacity; i += 1) {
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

void al_void_uninit(AL_Void *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    al_void_clear(self);

    if (self->data != nullptr) {
#ifdef ARENA_IMPLEMENTATION
        allocator_release((void*) self->data, self->allocator);
#else
        allocator_release((void*) self->data);
#endif // ARENA_IMPLEMENTATION
    }

#ifdef MEMORY_NON_DANGLING_POINTER
    self->data = nullptr;
#endif // MEMORY_NON_DANGLING_POINTER

    self->capacity = 0;

    trace_log_pop();
}
// @audited cfw style=eeb391245477 memsec=eeb391245477 test=eeb391245477