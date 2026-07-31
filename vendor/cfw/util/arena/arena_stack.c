/*
 * arena_stack.c - Implementation of stack arena allocator for the C Libraries Framework
 *
 * See arena_stack.h for API documentation, usage, and error handling notes.
 */

#include <util/arena/arena_stack.h>

/*
 * Memory Layout for Stack Arena Allocator
 *
 * The stack arena manages a contiguous buffer for LIFO (last-in, first-out) allocations.
 * Each allocation pushes the data pointer forward by the requested size, then stores a header
 * (USize) immediately after the allocation, recording the size of the block. The pointer is then
 * advanced past the header. Deallocation (free) pops the most recent allocation by reading the
 * header, moving the pointer back, and zeroing the memory.
 *
 * Layout (after several allocations):
 *
 * +-------------------+-------------------+-------------------+----- ... -----+
 * | Block 1 (data)    | Header 1 (USize)  | Block 2 (data)    | Header 2 ...  |
 * +-------------------+-------------------+-------------------+----- ... -----+
 * ^                   ^                   ^
 * |                   |                   |
 * start of buffer     ...                 current pointer (self->data)
 *
 * For each allocation:
 *   - Allocate N bytes: pointer += N
 *   - Write header (USize): pointer += sizeof(USize), store N
 *   - Return pointer to start of block
 *
 * For free:
 *   - pointer -= sizeof(USize), read N
 *   - pointer -= N
 *   - Zero memory for N + sizeof(USize)
 */

/*==============================================================================
 * MARK: - Types
 *============================================================================*/

struct ArenaStack {
    USize   capacity;
    void    *data;
    USize   size;
    void    *_unused_0;
    void    *_unused_1;
};

/*==============================================================================
 * MARK: - API
 *============================================================================*/

void* arena_stack_alloc(ArenaStack *const self, USize const byte_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "byte_count", byte_count);

    if (self->size + sizeof(USize) > self->capacity
        || byte_count > self->capacity - self->size - sizeof(USize)) {
        trace_log_pop();

        return nullptr;
    }

    self->size += byte_count + sizeof(USize);

    self->data = (void*) ((U8*) self->data + byte_count);
    USize *const header_size = (USize*) self->data;
    *header_size = byte_count;
    self->data = (void*) ((U8*) self->data + sizeof(USize));

    trace_log_pop();

    return (void*) ((U8*) self->data - byte_count - sizeof(USize));
}

bool arena_stack_empty(ArenaStack const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    
    trace_log_pop();
    
    return self->size == 0;
}

void arena_stack_free(ArenaStack *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "self->size", self->size);

    if (self->size < sizeof(USize)) {
        trace_log_pop();

        return;
    }

    USize const data_size = *(USize const*) ((U8*) self->data - sizeof(USize));

    if (data_size > self->size - sizeof(USize)) {
        trace_log_pop();

        return;
    }

    USize const block_total = data_size + sizeof(USize);

    self->size -= block_total;
    self->data = (void*) ((U8*) self->data - block_total);

    memory_set(self->data, block_total, 0);

    trace_log_pop();
}

void arena_stack_delete(ArenaStack **const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "*self", (void*) *self);

    memory_delete((void**) self);

    trace_log_pop();
}

ArenaStack* arena_stack_new(USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "capacity", capacity);

    if (capacity > USIZE_MAX - sizeof(ArenaStack)) {
        trace_log_pop();

        return nullptr;
    }

    ArenaStack *const stack = (ArenaStack*) memory_alloc(sizeof(ArenaStack) + capacity);

    if (memory_empty(stack)) {
        trace_log_pop();

        return nullptr;
    }

    stack->capacity = capacity;
    stack->data = (void *)((U8 *)stack + sizeof(ArenaStack));
    stack->size = 0;
    stack->_unused_0 = nullptr;
    stack->_unused_1 = nullptr;

    trace_log_pop();

    return stack;
}
// @audited cfw test=c4e05c058637