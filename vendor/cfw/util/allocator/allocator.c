/*
 * allocator.c - Implementation of canonical allocator interface for the C Libraries Framework
 *
 * See allocator.h for API documentation, usage, and error handling notes.
 */

#include <util/allocator/allocator.h>

/*==============================================================================
 * MARK: - API
 *============================================================================*/

#ifdef ARENA_IMPLEMENTATION
void* allocator_borrow(USize const byte_count, Arena *const allocator)
#else
void* allocator_borrow(USize const byte_count)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    if (allocator == nullptr) {
        void *const buffer = (void*) memory_alloc(byte_count);

        trace_log_pop();

        return buffer;
    } else {
        if (allocator->allocate == nullptr) {
            trace_log_pop();

            return nullptr;
        }

        void *const buffer = (void*) allocator->allocate(allocator->handler, byte_count);

        trace_log_pop();

        return buffer;
    }
#else
    void *const buffer = (void*) memory_alloc(byte_count);

    trace_log_pop();

    return buffer;
#endif // ARENA_IMPLEMENTATION
}

#ifdef ARENA_IMPLEMENTATION
void allocator_release(void *const buffer, Arena *const allocator)
#else
void allocator_release(void *const buffer)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    if (allocator == nullptr) {
        memory_free(buffer);
    } else {
        if (allocator->deallocate != nullptr) {
            allocator->deallocate(allocator->handler, buffer);
        }
    }
#else
    memory_free(buffer);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();
}