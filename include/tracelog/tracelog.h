/*
 * tracelog.h - Manual call-stack tracing for the C Libraries Framework
 *
 * Features:
 *   - Simple, portable function call tracing for debugging and error reporting
 *   - Self-contained: frames are formatted directly into a fixed thread-local stack;
 *     tracing does not borrow or mutate the log module's buffer or level
 *   - Push, pop, print, query depth, and clear the current call stack
 *   - Printing honours the log module's configured output stream
 *
 * Usage Examples:
 *   @code
 *   trace_log_push(LOG_METADATA);
 *   // ... function body ...
 *   trace_log_print();
 *   trace_log_pop();
 *   @endcode
 *
 * Error Handling:
 *   - All entry points are no-ops unless TRACELOG_ENABLED is defined at build time.
 *   - trace_log_pop ignores an empty stack instead of underflowing.
 *   - Pushes beyond the fixed depth are dropped and the last frame is replaced with a
 *     "TRACE TRUNCATED" marker so truncation is visible.
 *
 * Thread Safety:
 *   - Under LOG_THREAD_IMPLEMENTATION each thread owns its trace stack via thread_local
 *     storage, so per-thread tracing needs no synchronization.
 *   - Without LOG_THREAD_IMPLEMENTATION the stack is a single static instance; tracing is
 *     then single-thread-only.
 *
 * Memory Management:
 *   - The trace stack is a fixed-size buffer. Nothing is allocated or freed.
 *
 * Performance Characteristics:
 *   - Push, pop, depth are O(1); print and clear are O(depth). Zero overhead when
 *     TRACELOG_ENABLED is undefined.
 *
 * Dependencies:
 *   - <stdio.h>, <log/log.h>
 *
 * See tracelog.c for implementation details.
 */

#ifndef TRACELOG_H
#define TRACELOG_H

/*==============================================================================
 * MARK: - Includes
 *============================================================================*/

#include <log/log.h>

/*==============================================================================
 * MARK: - Public API
 *============================================================================*/
/**
 * @brief Push a function entry onto the trace log stack.
 * @param file     Source file (__FILE__).
 * @param line     Source line (__LINE__).
 * @param function Source function (__func__).
 */
void trace_log_push(char const *const file, I32 const line, char const *const function);

/**
 * @brief Remove the most recent entry from the trace log stack.
 *
 * No effect when the stack is empty.
 */
void trace_log_pop(void);

/**
 * @brief Print the current trace log stack to the log module's configured stream.
 */
void trace_log_print(void);

/**
 * @brief Get the current number of entries on the trace log stack.
 * @return The stack depth (0 when empty or when TRACELOG_ENABLED is undefined).
 */
USize trace_log_depth(void);

/**
 * @brief Remove every entry from the trace log stack.
 */
void trace_log_clear(void);

#endif // TRACELOG_H
// @audited cfw style=5671a4150bed memsec=5671a4150bed test=5671a4150bed