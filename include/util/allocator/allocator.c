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

    /* A null buffer is IGNORED, as with free(NULL). memory_free itself still aborts on null -
     * that abort is a deliberate bug-catcher for code that frees a pointer it should be holding
     * - but this is the GENERIC seam, and a legitimately empty owner arrives here routinely: a
     * container that was created and never grown has data == nullptr, and all ~25 al_*_uninit
     * pass it straight through. Without this guard, tearing down a service that never saw a
     * single entry killed the process on shutdown. */
    if (memory_empty(buffer)) {
        trace_log_pop();

        return;
    }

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

#ifdef ARENA_IMPLEMENTATION
void* allocator_try_borrow(USize const byte_count, Arena *const allocator)
#else
void* allocator_try_borrow(USize const byte_count)
#endif // ARENA_IMPLEMENTATION
{
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    if (allocator == nullptr) {
        void *const buffer = (void*) memory_try_alloc(byte_count);

        trace_log_pop();

        return buffer;
    }

    if (allocator->try_allocate == nullptr) {
        trace_log_pop();

        return nullptr;
    }

    void *const buffer = (void*) allocator->try_allocate(allocator->handler, byte_count);

    trace_log_pop();

    return buffer;
#else
    void *const buffer = (void*) memory_try_alloc(byte_count);

    trace_log_pop();

    return buffer;
#endif // ARENA_IMPLEMENTATION
}

