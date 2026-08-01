/*
 * arena_linear.c - Linear arena allocator implementation
 *
 * See arena_linear.h for public API documentation.
 */

#include <util/arena/arena_linear.h>

/*==============================================================================
 * MARK: - Memory Layout
 *============================================================================*/

/*
 * ArenaLinear uses one contiguous allocation:
 *
 *   +----------------------+----------------------------------------------+
 *   | ArenaLinear metadata | user allocation buffer                       |
 *   +----------------------+----------------------------------------------+
 *                          ^
 *                          self->data
 *
 * The metadata stores:
 *   - capacity: total usable bytes in the buffer.
 *   - data:     pointer to the first usable byte after metadata.
 *   - size:     current bump offset, also the number of bytes already used.
 *
 * Each allocation returns:
 *
 *   (U8*) self->data + old_size
 *
 * Then it advances:
 *
 *   self->size = old_size + byte_count
 *
 * That means allocation is O(1), ordered, and has no per-block metadata. Individual
 * frees are impossible because the arena does not remember block boundaries. Clear
 * zeroes the full buffer and resets size to 0, making the entire arena reusable.
 */

/*==============================================================================
 * MARK: - Types
 *============================================================================*/

struct ArenaLinear {
    /* Total usable byte count in the data buffer. */
    USize capacity;

    /* First byte available for user allocations. */
    void *data;

    /* Current bump offset from data, also used byte count. */
    USize size;

    /* Reserved allocator-interface slots. */
    void *_unused_0;
    void *_unused_1;
};

/*==============================================================================
 * MARK: - API
 *============================================================================*/

void* arena_linear_alloc(ArenaLinear *const self, USize const byte_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "byte_count", byte_count);

    error_check_out_of_bound_uint(LOG_METADATA,
        "byte_count",
        byte_count,
        "self->capacity - self->size",
        self->capacity - self->size,
        "byte_count > self->capacity - self->size",
        byte_count > self->capacity - self->size
    );

    if (byte_count > self->capacity - self->size) {
        trace_log_pop();

        return nullptr;
    }

    USize const old_size    = self->size;
    self->size              = self->size + byte_count;

    trace_log_pop();

    return (U8*) self->data + old_size;
}

void arena_linear_clear(ArenaLinear *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    memory_set(self->data, self->capacity, 0);

    self->size = 0;

    trace_log_pop();
}

void arena_linear_delete(ArenaLinear **const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "*self", (void*) *self);

#ifdef MEMORY_NON_GARBAGE_DATA
    arena_linear_clear(*self);
#endif // MEMORY_NON_GARBAGE_DATA

    memory_delete((void**) &(*self));

    trace_log_pop();
}

bool arena_linear_empty(ArenaLinear const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    bool const empty = self->size == 0;

    trace_log_pop();

    return empty;
}

void arena_linear_free(ArenaLinear *const self, void *const buffer) {
    (void) self;

    (void) buffer;
}

ArenaLinear* arena_linear_new(USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    if (capacity > USIZE_MAX - sizeof(ArenaLinear)) {
        trace_log_pop();

        return nullptr;
    }

    ArenaLinear *const arena = (ArenaLinear*) memory_alloc(sizeof(ArenaLinear) + capacity);

    if (memory_empty(arena)) {
        trace_log_pop();

        return nullptr;
    }

    arena->capacity    = capacity;
    arena->data        = (void*) ((U8*) arena + sizeof(ArenaLinear));
    arena->size        = 0;
    arena->_unused_0   = nullptr;
    arena->_unused_1   = nullptr;

    trace_log_pop();

    return arena;
}
// @audited cfw test=1324d3be4782