/*
 * arena.c - Implementation of canonical arena interface for the C Libraries Framework
 *
 * See arena.h for API documentation, usage, and error handling notes.
 */

#include <util/arena/arena.h>

/*==============================================================================
 * MARK: - API
 *============================================================================*/

void arena_uninit(Arena *const self, ArenaType const arena_type) {
#ifdef ARENA_IMPLEMENTATION
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    switch (arena_type) {
        case ARENA_TYPE_LINEAR: {
            arena_linear_delete((ArenaLinear**) &self->handler);
            break;
        }
        case ARENA_TYPE_POOL: {
            arena_pool_delete((ArenaPool**) &self->handler);
            break;
        }
        case ARENA_TYPE_STACK: {
            arena_stack_delete((ArenaStack**) &self->handler);
            break;
        }
    }

#ifdef MEMORY_NON_DANGLING_POINTER
    self->allocate = nullptr;
    self->deallocate = nullptr;
    self->handler = nullptr;
#endif // MEMORY_NON_DANGLING_POINTER

    trace_log_pop();
#endif // ARENA_IMPLEMENTATION
}

Arena arena_init_1(USize const byte_count, ArenaType const arena_type) {
#ifdef ARENA_IMPLEMENTATION
    trace_log_push(LOG_METADATA);

    Arena arena = arena_init_2(sizeof(Byte), byte_count, arena_type);

    trace_log_pop();

    return arena;
#endif // ARENA_IMPLEMENTATION
}

Arena arena_init_2(USize const byte_size, USize const byte_count, ArenaType const arena_type) {
#ifdef ARENA_IMPLEMENTATION
    trace_log_push(LOG_METADATA);

    error_check_wrong_value(LOG_METADATA,
        "arena_type != ARENA_TYPE_LINEAR && arena_type != ARENA_TYPE_POOL && arena_type != ARENA_TYPE_STACK",
        arena_type != ARENA_TYPE_LINEAR && arena_type != ARENA_TYPE_POOL && arena_type != ARENA_TYPE_STACK);

    Arena arena = DEFAULT_INITIALIZATION;

    switch (arena_type) {
        case ARENA_TYPE_LINEAR: {
            arena.allocate = (FpArenaAlloc) arena_linear_alloc;
            arena.deallocate = (FpArenaFree) arena_linear_free;
            arena.handler = (TpArena*) arena_linear_new(byte_size * byte_count);
            break;
        }
        case ARENA_TYPE_POOL: {
            arena.allocate = (FpArenaAlloc) arena_pool_alloc;
            arena.deallocate = (FpArenaFree) arena_pool_free;
            arena.handler = (TpArena*) arena_pool_new(byte_size, byte_count);
            break;
        }
        case ARENA_TYPE_STACK: {
            arena.allocate = (FpArenaAlloc) arena_stack_alloc;
            arena.deallocate = (FpArenaFree) arena_stack_free;
            arena.handler = (TpArena*) arena_stack_new(byte_size * byte_count);
            break;
        }
    }

    trace_log_pop();

    return arena;
#endif // ARENA_IMPLEMENTATION
}
// @audited cfw style=453ac55da249