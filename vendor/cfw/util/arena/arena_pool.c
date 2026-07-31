/*
 * arena_pool.c - Implementation of pool arena allocator for the C Libraries Framework
 *
 * See arena_pool.h for API documentation, usage, and error handling notes.
 */

/*
 * Memory Layout for Pool Arena Allocator
 *
 * The pool arena manages a buffer divided into fixed-size blocks, tracked by a free list.
 * Each allocation returns a pointer to a free block, either from the free list or the next
 * available block. Freed blocks are marked in the free list and reused for future allocations.
 *
 * Layout:
 *
 * +----------+----------+----------+----- ... -----+
 * | Block 0  | Block 1  | Block 2  | ...           |
 * +----------+----------+----------+----- ... -----+
 * ^          ^          ^
 * |          |          |
 * data      data+1*size data+2*size ...
 *
 * Free list (U8 array) tracks which blocks are available (1 = free, 0 = used).
 *
 * For each allocation:
 *   - If a free block exists, return its pointer and mark as used.
 *   - Otherwise, return next available block and increment self->size.
 *
 * For free:
 *   - Mark the block as free in the free list and zero its memory.
 *
 * No per-allocation metadata is stored in the data blocks themselves.
 */

/*==============================================================================
 * MARK: - Includes
 *============================================================================*/

#include <util/arena/arena_pool.h>
#include <util/tuple/t_bool_usize.h>

/*==============================================================================
 * MARK: - Types
 *============================================================================*/

struct ArenaPool {
    USize capacity;
    void *data;
    USize size;
    U8 *free_list;
    USize block_size;
};

/*==============================================================================
 * MARK: - API
 *============================================================================*/

void* arena_pool_alloc(ArenaPool *const self, USize const block_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_non_value_uint(LOG_METADATA, "block_count", block_count);
    error_check_out_of_bound_uint(LOG_METADATA, "self->size + block_count", self->size + block_count, "self->capacity", self->capacity, "self->size + block_count > self->capacity", self->size + block_count > self->capacity);

    if (block_count > self->capacity - self->size) {
        trace_log_pop();

        return nullptr;
    }

    T_Bool_USize freelist_empty = t_bool_usize_init_2(true);

    if (block_count == 1) {
        for (USize i = 0; i < self->capacity; ++i) {
            if (self->free_list[i] == 1) {
                freelist_empty = t_bool_usize_init_4(false, i);

                break;
            }
        }
        
        if (!freelist_empty._0) {
            self->free_list[freelist_empty._1] = 0;
    
            trace_log_pop();

            return (U8*) self->data + self->block_size * freelist_empty._1;
        } else {
            U8 *const block = (U8*) self->data + self->block_size * self->size;

            self->size += 1;

            trace_log_pop();

            return block;
        }
    } else {
        bool block_free = false;

        for (USize i = 0; i < self->capacity; ++i) {
            if (self->free_list[i] == 1) {
                block_free = true;

                for (USize j = 1; j < block_count; ++j) {
                    if (i + j >= self->capacity || self->free_list[i + j] == 0) {
                        block_free = false;

                        break;
                    }
                }

                if (block_free) {
                    freelist_empty = t_bool_usize_init_4(false, i);

                    break;
                }
            }
        }

        if (!freelist_empty._0) {
            for (USize i = 0; i < block_count; ++i) {
                self->free_list[freelist_empty._1 + i] = 0;
            }
            
            trace_log_pop();

            return (U8*) self->data + self->block_size * freelist_empty._1;
        } else {
            U8 *const block = (U8*) self->data + self->block_size * self->size;

            self->size += block_count;

            trace_log_pop();

            return block;
        }
    }

    trace_log_pop();

    return nullptr;
}

bool arena_pool_empty(ArenaPool const *const self) {
    trace_log_push(LOG_METADATA);
    
    error_check_null(LOG_METADATA, "self", (void*) self);
    
    trace_log_pop();

    return self->size == 0;
}

void arena_pool_free(ArenaPool *const self, void *const buffer) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "buffer", (void*) buffer);
    error_check_non_value_uint(LOG_METADATA, "self->size", self->size);

    U8 *const data = (U8*) self->data;
    U8 *const block = (U8*) buffer;

    if (block < data
        || block >= data + self->block_size * self->capacity
        || (USize) (block - data) % self->block_size != 0) {
        trace_log_pop();

        return;
    }

    USize const offset = (USize) (block - data) / self->block_size;

    if (offset >= self->size || self->free_list[offset] == 1) {
        trace_log_pop();

        return;
    }

    memory_set(buffer, self->block_size, 0);

    self->free_list[offset] = 1;

    while (self->size > 0 && self->free_list[self->size - 1] == 1) {
        self->free_list[self->size - 1] = 0;

        self->size -= 1;
    }

    trace_log_pop();
}

void arena_pool_delete(ArenaPool **const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "*self", (void*) *self);

    memory_delete((void**) &(*self));

    trace_log_pop();
}

ArenaPool* arena_pool_new(USize const block_size, USize const block_count) {
    trace_log_push(LOG_METADATA);

    error_check_non_value_uint(LOG_METADATA, "block_size", block_size);
    error_check_non_value_uint(LOG_METADATA, "block_count", block_count);

    if (block_size == 0 || block_count == 0
        || block_size > USIZE_MAX - sizeof(U8)
        || block_count > (USIZE_MAX - sizeof(ArenaPool)) / (block_size + sizeof(U8))) {
        trace_log_pop();

        return nullptr;
    }

    ArenaPool *const arena_pool = (ArenaPool*) memory_alloc((block_size * block_count) + (sizeof(ArenaPool) + sizeof(U8) * block_count));

    if (memory_empty(arena_pool)) {
        trace_log_pop();

        return nullptr;
    }

    arena_pool->block_size  = block_size;
    arena_pool->capacity    = block_count;
    arena_pool->free_list   = (U8*) arena_pool + sizeof(ArenaPool);
    arena_pool->data        = (void*) (arena_pool->free_list + sizeof(U8) * block_count);
    arena_pool->size        = 0;

    trace_log_pop();

    return arena_pool;
}
// @audited cfw test=060d5381bfc4