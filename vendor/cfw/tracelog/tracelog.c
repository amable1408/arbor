/*
 * tracelog.c - Implementation of manual call-stack tracing for the C Libraries Framework
 *
 * Each pushed frame is formatted directly into a fixed thread-local stack of buffers.
 * Tracing is self-contained: it does not borrow or mutate the log module's buffer or
 * level. Printing writes the stack to the log module's configured stream.
 *
 * See tracelog.h for API documentation and usage examples.
 */

/*==============================================================================
 * MARK: - Includes
 *============================================================================*/
#include <tracelog/tracelog.h>

/*==============================================================================
 * MARK: - Macros and Constants
 *============================================================================*/
#define _TRACELOG_BUFFER_CAPACITY 64
#define _TRACELOG_BUFFER_SIZE     256

/*==============================================================================
 * MARK: - Type Definitions
 *============================================================================*/
typedef struct {
    char  buffer[_TRACELOG_BUFFER_CAPACITY][_TRACELOG_BUFFER_SIZE];
    USize size;
} TraceLog;

/*==============================================================================
 * MARK: - Static/Internal Variables
 *============================================================================*/
#ifdef LOG_THREAD_IMPLEMENTATION
thread_local TraceLog _trace_log = DEFAULT_INITIALIZATION;
#else
static TraceLog _trace_log = DEFAULT_INITIALIZATION;
#endif // LOG_THREAD_IMPLEMENTATION

/*==============================================================================
 * MARK: - Public API
 *============================================================================*/
void trace_log_push(char const *const file, I32 const line, char const *const function) {
#ifdef TRACELOG_ENABLED
    if (_trace_log.size >= _TRACELOG_BUFFER_CAPACITY) {
        snprintf(_trace_log.buffer[_TRACELOG_BUFFER_CAPACITY - 1], _TRACELOG_BUFFER_SIZE,
            "[" CONSOLE_COLOR_RED "TRACE TRUNCATED" CONSOLE_FORMAT_RESET "]\n");

        return;
    }

    snprintf(_trace_log.buffer[_trace_log.size], _TRACELOG_BUFFER_SIZE,
        "[" CONSOLE_COLOR_BRIGHT_BLUE "TRACE" CONSOLE_FORMAT_RESET "] "
        CONSOLE_COLOR_YELLOW       "%s" CONSOLE_FORMAT_RESET " "
        CONSOLE_COLOR_GREEN        "%s" CONSOLE_FORMAT_RESET ":"
        CONSOLE_COLOR_BRIGHT_WHITE "%d" CONSOLE_FORMAT_RESET "\n",
        function, file, line);

    _trace_log.size += 1;
#endif // TRACELOG_ENABLED
}

void trace_log_pop(void) {
#ifdef TRACELOG_ENABLED
    if (_trace_log.size == 0) {
        return;
    }

    _trace_log.size -= 1;

    memset(_trace_log.buffer[_trace_log.size], 0, _TRACELOG_BUFFER_SIZE);
#endif // TRACELOG_ENABLED
}

void trace_log_print(void) {
#ifdef TRACELOG_ENABLED
    FILE *const stream = log_get_stream();

    if (stream == nullptr) {
        return;
    }

    for (USize i = 0; i < _trace_log.size; ++i) {
        fputs(_trace_log.buffer[i], stream);
    }
#endif // TRACELOG_ENABLED
}

USize trace_log_depth(void) {
    return _trace_log.size;
}

void trace_log_clear(void) {
#ifdef TRACELOG_ENABLED
    memset(_trace_log.buffer, 0, sizeof _trace_log.buffer);

    _trace_log.size = 0;
#endif // TRACELOG_ENABLED
}
// @audited cfw style=82f3b3abfb66 memsec=82f3b3abfb66 test=82f3b3abfb66