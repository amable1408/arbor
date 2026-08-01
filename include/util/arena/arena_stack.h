/*
 * arena_stack.h - Stack arena allocator for the C Libraries Framework
 *
 * Features:
 *   - Fast LIFO allocation and deallocation from a preallocated buffer
 *   - API-compatible with arena interface (see arena.h)
 *
 * Usage Examples:
 *   @code
 *   ArenaStack *stack = arena_stack_new(1024);
 *   void *block = arena_stack_alloc(stack, 128);
 *   bool empty = arena_stack_empty(stack);
 *   arena_stack_free(stack);
 *   arena_stack_delete(&stack);
 *   @endcode
 *
 * Error Handling:
 *   All functions check for null pointers and invalid arguments. If invalid, the
 *   function returns early and logs an error.
 *
 * Thread Safety:
 *   Not thread-safe. Caller must synchronize if used from multiple threads.
 *
 * Memory Management:
 *   arena_stack_new() owns one allocation; arena_stack_free() pops the most recent
 *   block; arena_stack_delete() releases the whole arena at once.
 *
 * Performance Characteristics:
 *   Allocation and free are O(1).
 *
 * Dependencies:
 *   - <util/memory/memory.h> for allocation and the framework types.
 *
 * See arena_stack.c for implementation details.
 */

#ifndef ARENA_STACK_H
#define ARENA_STACK_H

/*==============================================================================
 * MARK: - Includes
 *============================================================================*/

#include <util/memory/memory.h>

/*==============================================================================
 * MARK: - Constants
 *============================================================================*/

#define ARENA_STACK_HEADER_SIZE (sizeof(USize))

/*==============================================================================
 * MARK: - Types
 *============================================================================*/

/**
 * @brief Opaque struct for stack arena allocator.
 */
typedef struct ArenaStack ArenaStack;

/*==============================================================================
 * MARK: - API
 *============================================================================*/

/**
 * @brief Allocate a block from the stack.
 * @param self Pointer to the stack.
 * @param byte_count Number of bytes to allocate.
 * @return Pointer to allocated memory, or nullptr on failure.
 */
void* arena_stack_alloc(ArenaStack *const self, USize const byte_count);

/**
 * @brief Delete the stack and free all memory.
 * @param self Address of stack pointer. Set to nullptr after deletion.
 */
void arena_stack_delete(ArenaStack **const self);

/**
 * @brief Check if the stack is empty (no allocations made).
 * @param self Pointer to the stack.
 * @return true if empty, false otherwise.
 */
bool arena_stack_empty(ArenaStack const *const self);

/**
 * @brief Free the most recently allocated block from the stack.
 * @param self Pointer to the stack.
 */
void arena_stack_free(ArenaStack *const self);

/**
 * @brief Create a new stack with the given capacity.
 * @param capacity Total number of bytes to preallocate.
 * @return Pointer to new stack, or nullptr on failure.
 */
ArenaStack* arena_stack_new(USize const capacity);

#endif // ARENA_STACK_H