/*
 * log.c - Implementation of centralized logging and debug tracing for the C Libraries Framework
 *
 * Features implemented:
 *   - Per-thread logging via thread_local Log _log; a shared _log_default (protected by
 *     _log_default_mutex) is copied to each thread's _log on first use
 *   - Per-message level gate: messages more verbose than the threshold return before any I/O
 *   - Metadata-rich logging (timestamp, thread ID, file, line, function)
 *   - Buffer-based logging with safe vsnprintf write clamping (no overflow, no UB on negative return)
 *   - Timestamp caching: strftime is only called when the epoch second changes
 *   - Autoflush toggle: fflush after every write (default true); disable for high-throughput paths
 *   - Thread-safe localtime via localtime_s (Windows) / localtime_r (POSIX)
 *
 * Thread Safety:
 *   - Each thread's _log is thread_local; per-thread log ops need no synchronization.
 *   - _log_default is protected by _log_default_mutex. log_init MUST be called from the main
 *     thread before spawning workers — this is the module contract, not a run-time enforcement.
 *
 * See log.h for API documentation and usage examples.
 */

#include <log/log.h>

// === Type Definitions ===
typedef struct {
    bool     autoflush;
    char     *buffer;
    USize    buffer_capacity;
    USize    buffer_size;
    USize    debug_step_counter;
    bool     initialized;
    LogLevel level;
    FILE     *stream;
    bool     timestamp_enabled;
} Log;

// === Macros and Constants (alphabetized) ===
#define _LOG_OUT_STREAM(s) ((s) == nullptr ? stdout : (s))

// === Static/Internal Variables ===
#ifdef LOG_THREAD_IMPLEMENTATION
thread_local    Log         _log                            = DEFAULT_INITIALIZATION;
thread_local    time_t      _log_cached_time                = 0;
thread_local    char        _log_cached_time_buffer[32]     = DEFAULT_INITIALIZATION;
static          Log         _log_default                    = DEFAULT_INITIALIZATION;
static          ThreadMutex _log_default_mutex              = DEFAULT_INITIALIZATION;
static          bool        _log_default_mutex_initialized  = false;  // plain bool — log_init is single-threaded
static _Atomic  bool        _log_default_ready              = false;       // cross-thread signal
#else
static Log      _log                        = DEFAULT_INITIALIZATION;
static time_t   _log_cached_time            = 0;
static char     _log_cached_time_buffer[32] = DEFAULT_INITIALIZATION;
#endif // LOG_THREAD_IMPLEMENTATION

// === Static/Internal Functions ===
static void _log_buffer_vadd(char const *const fmt, va_list args) {
    if (_log.buffer == nullptr || _log.buffer_size >= _log.buffer_capacity) {
        return;
    }

    USize   const remaining = _log.buffer_capacity - _log.buffer_size;
    I32     const written   = (I32) vsnprintf(_log.buffer + _log.buffer_size, remaining, fmt, args);

    if (written > 0) {
        USize const safe = (USize) written;
        _log.buffer_size += safe < remaining ? safe : remaining - 1;
    }
}

static void _log_buffer_add(char const *const fmt, ...) {
    va_list args = DEFAULT_INITIALIZATION;

    va_start(args, fmt);
    _log_buffer_vadd(fmt, args);
    va_end(args);
}

static void _log_write(char const *const fmt, ...) {
    va_list args = DEFAULT_INITIALIZATION;

    va_start(args, fmt);

    va_list stream_args = DEFAULT_INITIALIZATION;

    va_copy(stream_args, args);
    vfprintf(_LOG_OUT_STREAM(_log.stream), fmt, stream_args);
    va_end(stream_args);

    _log_buffer_vadd(fmt, args);
    va_end(args);
}

static void _log_header(LogLevel const level);
static void _log_metadata(char const *file, I32 const line, char const *function);

#ifdef LOG_THREAD_IMPLEMENTATION
static void _log_sync_thread_default(void) {
    if (_log.initialized || !atomic_load(&_log_default_ready)) {
        return;
    }

    thread_mutex_lock(&_log_default_mutex);

    _log.autoflush         = _log_default.autoflush;
    _log.initialized       = true;
    _log.level             = _log_default.level;
    _log.stream            = _log_default.stream;
    _log.timestamp_enabled = _log_default.timestamp_enabled;
    
    thread_mutex_unlock(&_log_default_mutex);
}
#else
static void _log_sync_thread_default(void) {
}
#endif // LOG_THREAD_IMPLEMENTATION

static void _log_require_initialized(void) {
    _log_sync_thread_default();

    if (!_log.initialized) {
        _log.autoflush         = true;
        _log.level             = LOG_LEVEL_ERROR;
        _log.stream            = stderr;
        _log.timestamp_enabled = true;

        _log_header(LOG_LEVEL_ERROR);
        _log_metadata(LOG_METADATA);
        fprintf(stderr, "[WRONG_VALUE] > log_initialized > %d\n", _log.initialized);

        exit(EXIT_FAILURE);
    }
}

static void _log_header(LogLevel const level) {
#ifdef LOG_THREAD_IMPLEMENTATION
    ThreadId const thread_id = thread_get_id_1();
#endif // LOG_THREAD_IMPLEMENTATION

    char const *time_str = "";

    if (_log.timestamp_enabled) {
        time_t const time_now = time(nullptr);

        if (time_now != _log_cached_time) {
            _log_cached_time = time_now;

            struct tm time_info = DEFAULT_INITIALIZATION;
#ifdef OS_WINDOWS
            localtime_s(&time_info, &time_now);
#else
            localtime_r(&time_now, &time_info);
#endif
            strftime(_log_cached_time_buffer, sizeof(_log_cached_time_buffer),
                "%Y-%m-%d %H:%M:%S ", &time_info);
        }

        time_str = _log_cached_time_buffer;
    }

    char const *level_str = "[     ]";
    char const *color     = CONSOLE_FORMAT_RESET;

    switch (level) {
        case LOG_LEVEL_ERROR: { level_str = "[ERROR]"; color = CONSOLE_COLOR_RED;    break; }
        case LOG_LEVEL_WARN:  { level_str = "[WARN] "; color = CONSOLE_COLOR_YELLOW; break; }
        case LOG_LEVEL_INFO:  { level_str = "[INFO] "; color = CONSOLE_COLOR_GREEN;  break; }
        case LOG_LEVEL_DEBUG: { level_str = "[DEBUG]"; color = CONSOLE_COLOR_CYAN;   break; }
    }

    if (_log.stream != nullptr) {
#ifdef LOG_THREAD_IMPLEMENTATION
        fprintf(_LOG_OUT_STREAM(_log.stream),
            "[" CONSOLE_COLOR_MAGENTA "%.5ld" CONSOLE_FORMAT_RESET "] ",
            (long) thread_id);
#endif // LOG_THREAD_IMPLEMENTATION
        fprintf(_LOG_OUT_STREAM(_log.stream),
            CONSOLE_COLOR_BRIGHT_WHITE "%s" CONSOLE_FORMAT_RESET, time_str);
        fprintf(_LOG_OUT_STREAM(_log.stream), "%s%s %s", color, level_str, CONSOLE_FORMAT_RESET);
    }

    if (_log.buffer != nullptr) {
#ifdef LOG_THREAD_IMPLEMENTATION
        _log_buffer_add(
            "[" CONSOLE_COLOR_MAGENTA "%.5ld" CONSOLE_FORMAT_RESET "] ",
            (long) thread_id);
#endif // LOG_THREAD_IMPLEMENTATION
        _log_buffer_add(CONSOLE_COLOR_BRIGHT_WHITE "%s" CONSOLE_FORMAT_RESET, time_str);
        _log_buffer_add("%s%s %s", color, level_str, CONSOLE_FORMAT_RESET);
    }
}

static void _log_metadata(char const *file, I32 const line, char const *function) {
    if (_log.stream != nullptr) {
        fprintf(_LOG_OUT_STREAM(_log.stream),
                CONSOLE_COLOR_GREEN         "%s"    CONSOLE_FORMAT_RESET
                CONSOLE_COLOR_BRIGHT_WHITE  ":%.5d" CONSOLE_FORMAT_RESET " "
                                            "<"                          " "
                CONSOLE_COLOR_YELLOW        "%s"    CONSOLE_FORMAT_RESET " "
                                            "<"                          " ",
                file, line, function);
    }

    if (_log.buffer != nullptr) {
        _log_buffer_add(
                CONSOLE_COLOR_GREEN         "%s"    CONSOLE_FORMAT_RESET
                CONSOLE_COLOR_BRIGHT_WHITE  ":%.5d" CONSOLE_FORMAT_RESET " "
                                            "<"                          " "
                CONSOLE_COLOR_YELLOW        "%s"    CONSOLE_FORMAT_RESET " "
                                            "<"                          " ",
                file, line, function);
    }
}

// === Public API ===
void log_buffer_clear(void) {
    _log_require_initialized();

    if (_log.buffer != nullptr) {
        memset(_log.buffer, 0, _log.buffer_size);
        _log.buffer_size = 0;
    }
}

void log_debug_step(char const *file, I32 const line, char const *function) {
    _log_require_initialized();

    if (_log.level >= LOG_LEVEL_DEBUG) {
        _log_header(LOG_LEVEL_DEBUG);
        _log_metadata(file, line, function);

        _log_write("[STEP] > " CONSOLE_COLOR_BLUE "%llu\n" CONSOLE_FORMAT_RESET,
            _log.debug_step_counter);

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }

        _log.debug_step_counter += 1;
    }
}

void log_debug_variable_array_char(char const *file, I32 const line, char const *function, char const *variable, char const *const value, USize const size, bool const verbose) {
    _log_require_initialized();

    if (_log.level >= LOG_LEVEL_DEBUG) {
        _log_header(LOG_LEVEL_DEBUG);
        _log_metadata(file, line, function);

        _log_write(
            "[" CONSOLE_COLOR_BRIGHT_WHITE "%s"     CONSOLE_FORMAT_RESET "] > "
                CONSOLE_COLOR_MAGENTA      "%llu\n" CONSOLE_FORMAT_RESET "{\n\t",
            variable, size);

        for (USize i = 0; i < size; ++i) {
            if (verbose) {
                _log_write("[%3llu] = %3d -> ", i, value[i]);
            }

            switch (value[i]) {
                case '\0': { _log_write("\\0");          break; }
                case '\n': { _log_write("\\n");          break; }
                case '\t': { _log_write("\\t");          break; }
                case '\r': { _log_write("\\r");          break; }
                default:   { _log_write("%c", value[i]); break; }
            }

            if (i + 1 < size) {
                _log_write(",\n\t");
            }
        }

        _log_write("\n}\n");

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }
}

void log_debug_variable_array_str(char const *file, I32 const line, char const *function, char const *variable, char const *const *const value, USize const size, bool const verbose) {
    _log_require_initialized();

    if (_log.level >= LOG_LEVEL_DEBUG) {
        _log_header(LOG_LEVEL_DEBUG);
        _log_metadata(file, line, function);

        _log_write(
            "[" CONSOLE_COLOR_BRIGHT_WHITE "%s"     CONSOLE_FORMAT_RESET "] "
                CONSOLE_COLOR_MAGENTA      "%llu\n" CONSOLE_FORMAT_RESET "{\n\t",
            variable, size);

        for (USize i = 0; i < size; ++i) {
            if (verbose) {
                _log_write("[%3llu] = ", i);
            }

            _log_write("%s", value[i] != nullptr ? value[i] : "(null)");

            if (i + 1 < size) {
                _log_write(",\n\t");
            }
        }

        _log_write("\n}\n");

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }
}

void log_debug_variable_array_uint(char const *file, I32 const line, char const *function, char const *variable, USize const *const value, USize const size, USize const element_line, bool const verbose) {
    _log_require_initialized();

    if (_log.level >= LOG_LEVEL_DEBUG) {
        USize const effective_line = element_line > 0 ? element_line : size;

        _log_header(LOG_LEVEL_DEBUG);
        _log_metadata(file, line, function);

        _log_write(
            "[" CONSOLE_COLOR_BRIGHT_WHITE "%s"     CONSOLE_FORMAT_RESET "] "
                CONSOLE_COLOR_MAGENTA      "%llu\n" CONSOLE_FORMAT_RESET "{\n\t",
            variable, size);

        for (USize i = 0; i < size; ++i) {
            if (verbose) {
                _log_write("[%3llu] = ", i);
            }

            _log_write("%3llu", value[i]);

            if (i + 1 < size) {
                _log_write(", ");
            }

            if ((i + 1) % effective_line == 0) {
                _log_write("\n\t");
            }
        }

        _log_write("\r}\n");

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }
}

void log_debug_variable_char(char const *file, I32 const line, char const *function, char const *variable, char const value) {
    _log_require_initialized();

    if (_log.level >= LOG_LEVEL_DEBUG) {
        _log_header(LOG_LEVEL_DEBUG);
        _log_metadata(file, line, function);

        _log_write(
                CONSOLE_COLOR_BRIGHT_RED   "["    CONSOLE_FORMAT_RESET
                CONSOLE_COLOR_BRIGHT_WHITE "%s"   CONSOLE_FORMAT_RESET
                CONSOLE_COLOR_BRIGHT_RED   "]"    CONSOLE_FORMAT_RESET
                                           " -> "
                CONSOLE_COLOR_MAGENTA      "%c"   CONSOLE_FORMAT_RESET
                                           " : "
                CONSOLE_COLOR_MAGENTA      "%d\n" CONSOLE_FORMAT_RESET,
            variable, value, value);

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }
}

void log_debug_variable_float(char const *file, I32 const line, char const *function, char const *variable, FSize const value) {
    _log_require_initialized();

    if (_log.level >= LOG_LEVEL_DEBUG) {
        _log_header(LOG_LEVEL_DEBUG);
        _log_metadata(file, line, function);

        _log_write(
            CONSOLE_COLOR_BRIGHT_RED   "["    CONSOLE_FORMAT_RESET
            CONSOLE_COLOR_BRIGHT_WHITE "%s"   CONSOLE_FORMAT_RESET
            CONSOLE_COLOR_BRIGHT_RED   "]"    CONSOLE_FORMAT_RESET
                                       " -> "
            CONSOLE_COLOR_MAGENTA      "%f\n" CONSOLE_FORMAT_RESET,
            variable, value);

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }
}

void log_debug_variable_int(char const *file, I32 const line, char const *function, char const *variable, I64 const value) {
    _log_require_initialized();

    if (_log.level >= LOG_LEVEL_DEBUG) {
        _log_header(LOG_LEVEL_DEBUG);
        _log_metadata(file, line, function);

        _log_write(
            CONSOLE_COLOR_BRIGHT_RED   "["      CONSOLE_FORMAT_RESET
            CONSOLE_COLOR_BRIGHT_WHITE "%s"     CONSOLE_FORMAT_RESET
            CONSOLE_COLOR_BRIGHT_RED   "]"      CONSOLE_FORMAT_RESET
                                       " -> "
            CONSOLE_COLOR_MAGENTA      "%lld\n" CONSOLE_FORMAT_RESET,
            variable, value);

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }
}

void log_debug_variable_ptr(char const *file, I32 const line, char const *function, char const *variable, void const *const value) {
    _log_require_initialized();

    if (_log.level >= LOG_LEVEL_DEBUG) {
        _log_header(LOG_LEVEL_DEBUG);
        _log_metadata(file, line, function);

        _log_write(
                CONSOLE_COLOR_BRIGHT_RED   "["    CONSOLE_FORMAT_RESET
                CONSOLE_COLOR_BRIGHT_WHITE "%s"   CONSOLE_FORMAT_RESET
                CONSOLE_COLOR_BRIGHT_RED   "]"    CONSOLE_FORMAT_RESET
                                           " -> "
                CONSOLE_COLOR_MAGENTA      "%p\n" CONSOLE_FORMAT_RESET,
            variable, (void*) value);

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }
}

void log_debug_variable_str_1(char const *file, I32 const line, char const *function, char const *variable, char const *const value) {
    _log_require_initialized();

    if (_log.level >= LOG_LEVEL_DEBUG) {
        _log_header(LOG_LEVEL_DEBUG);
        _log_metadata(file, line, function);

        _log_write(
            CONSOLE_COLOR_BRIGHT_RED   "["    CONSOLE_FORMAT_RESET
            CONSOLE_COLOR_BRIGHT_WHITE "%s"   CONSOLE_FORMAT_RESET
            CONSOLE_COLOR_BRIGHT_RED   "]"    CONSOLE_FORMAT_RESET
                                       " -> "
            CONSOLE_COLOR_MAGENTA      "%s\n" CONSOLE_FORMAT_RESET,
            variable, value != nullptr ? value : "(null)");

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }
}

void log_debug_variable_str_2(char const *file, I32 const line, char const *function, char const *variable, char const *const value, USize const value_size) {
    _log_require_initialized();

    if (_log.level >= LOG_LEVEL_DEBUG) {
        _log_header(LOG_LEVEL_DEBUG);
        _log_metadata(file, line, function);

        USize const clamped_size = value_size <= (USize) INT_MAX ? value_size : (USize) INT_MAX;

        _log_write(
            CONSOLE_COLOR_BRIGHT_RED   "["       CONSOLE_FORMAT_RESET
            CONSOLE_COLOR_BRIGHT_WHITE "%s"      CONSOLE_FORMAT_RESET
            CONSOLE_COLOR_BRIGHT_RED   "]"       CONSOLE_FORMAT_RESET
                                       " -> "
            CONSOLE_COLOR_MAGENTA      "%.*s\n"  CONSOLE_FORMAT_RESET,
            variable, (int) clamped_size, value != nullptr ? value : "");

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }
}

void log_debug_variable_uint(char const *file, I32 const line, char const *function, char const *variable, USize const value) {
    _log_require_initialized();

    if (_log.level >= LOG_LEVEL_DEBUG) {
        _log_header(LOG_LEVEL_DEBUG);
        _log_metadata(file, line, function);

        _log_write(
            CONSOLE_COLOR_BRIGHT_RED   "["      CONSOLE_FORMAT_RESET
            CONSOLE_COLOR_BRIGHT_WHITE "%s"     CONSOLE_FORMAT_RESET
            CONSOLE_COLOR_BRIGHT_RED   "]"      CONSOLE_FORMAT_RESET
                                       " -> "
            CONSOLE_COLOR_MAGENTA      "%llu\n" CONSOLE_FORMAT_RESET,
            variable, value);

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }
}

bool log_get_autoflush(void) {
    _log_require_initialized();

    return _log.autoflush;
}

char* log_get_buffer(void) {
    _log_require_initialized();

    return _log.buffer;
}

USize log_get_buffer_size(void) {
    _log_require_initialized();

    return _log.buffer_size;
}

LogLevel log_get_level(void) {
    _log_require_initialized();

    return _log.level;
}

FILE* log_get_stream(void) {
    _log_require_initialized();

    return _log.stream;
}

void log_init(LogConfig const config) {
    _log.initialized = true;
    log_set_autoflush(config.autoflush);
    log_set_buffer(nullptr, 0);
    log_set_level(config.level);
    log_set_stream(config.stream);
    log_set_timestamp_enabled(config.timestamp_enabled);

#ifdef LOG_THREAD_IMPLEMENTATION
    if (!_log_default_mutex_initialized) {
        thread_mutex_init(&_log_default_mutex);
        _log_default_mutex_initialized = true;
    }

    thread_mutex_lock(&_log_default_mutex);
    _log_default.autoflush         = _log.autoflush;
    _log_default.initialized       = true;
    _log_default.level             = _log.level;
    _log_default.stream            = _log.stream;
    _log_default.timestamp_enabled = _log.timestamp_enabled;
    thread_mutex_unlock(&_log_default_mutex);

    atomic_store(&_log_default_ready, true);
#endif // LOG_THREAD_IMPLEMENTATION
}

bool log_is_timestamp_enabled(void) {
    _log_require_initialized();

    return _log.timestamp_enabled;
}

void log_message_1(LogLevel const level, char const *fmt, ...) {
    _log_require_initialized();

    if (level > _log.level) {
        return;
    }

    _log_header(level);

    va_list args = DEFAULT_INITIALIZATION;
    va_start(args, fmt);

    if (_log.stream != nullptr) {
        va_list stream_args = DEFAULT_INITIALIZATION;
        va_copy(stream_args, args);
        vfprintf(_LOG_OUT_STREAM(_log.stream), fmt, stream_args);
        va_end(stream_args);

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }

    _log_buffer_vadd(fmt, args);

    va_end(args);
}

void log_message_2(LogLevel const level, char const *file, I32 const line, char const *function, char const *fmt, ...) {
    _log_require_initialized();

    if (level > _log.level) {
        return;
    }

    _log_header(level);
    _log_metadata(file, line, function);

    va_list args = DEFAULT_INITIALIZATION;
    va_start(args, fmt);

    if (_log.stream != nullptr) {
        va_list stream_args = DEFAULT_INITIALIZATION;
        va_copy(stream_args, args);
        vfprintf(_LOG_OUT_STREAM(_log.stream), fmt, stream_args);
        va_end(stream_args);

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }

    _log_buffer_vadd(fmt, args);

    va_end(args);
}

void log_print(LogLevel const level, char const *file, I32 const line, char const *function, char const *fmt, ...) {
    _log_require_initialized();

    if (level > _log.level) {
        return;
    }

    _log_header(level);
    _log_metadata(file, line, function);

    va_list args = DEFAULT_INITIALIZATION;
    va_start(args, fmt);

    if (_log.stream != nullptr) {
        va_list stream_args = DEFAULT_INITIALIZATION;
        va_copy(stream_args, args);
        vfprintf(_LOG_OUT_STREAM(_log.stream), fmt, stream_args);
        fputc('\n', _LOG_OUT_STREAM(_log.stream));
        va_end(stream_args);

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }

    _log_buffer_vadd(fmt, args);
    _log_buffer_add("\n");

    va_end(args);
}

void log_print_time(void) {
    _log_require_initialized();

    time_t const time_now = time(nullptr);
    struct tm time_info = DEFAULT_INITIALIZATION;
#ifdef OS_WINDOWS
    localtime_s(&time_info, &time_now);
#else
    localtime_r(&time_now, &time_info);
#endif

    char buffer[32] = DEFAULT_INITIALIZATION;

    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S ", &time_info);

    if (_log.stream != nullptr) {
        fprintf(_LOG_OUT_STREAM(_log.stream),
            CONSOLE_COLOR_BRIGHT_WHITE "%s" CONSOLE_FORMAT_RESET, buffer);

        if (_log.autoflush) {
            fflush(_LOG_OUT_STREAM(_log.stream));
        }
    }

    if (_log.buffer != nullptr) {
        _log_buffer_add(CONSOLE_COLOR_BRIGHT_WHITE "%s" CONSOLE_FORMAT_RESET, buffer);
    }
}

void log_set_autoflush(bool const autoflush) {
    _log_require_initialized();

    _log.autoflush = autoflush;
}

void log_set_buffer(char *const buffer, USize const buffer_size) {
    _log_require_initialized();

    _log.buffer          = buffer;
    _log.buffer_capacity = buffer_size;
    _log.buffer_size     = 0;
}

void log_set_level(LogLevel const level) {
    _log_require_initialized();

    _log.level = level;
}

void log_set_stream(FILE *const stream) {
    _log_require_initialized();

    _log.stream = stream;
}

void log_set_timestamp_enabled(bool const enabled) {
    _log_require_initialized();

    _log.timestamp_enabled = enabled;
}

void log_uninit(void) {
    if (_log.stream != nullptr) {
        fflush(_LOG_OUT_STREAM(_log.stream));
    }

#ifdef LOG_THREAD_IMPLEMENTATION
    if (_log_default_mutex_initialized) {
        atomic_store(&_log_default_ready, false);
        thread_mutex_uninit(&_log_default_mutex);
        _log_default_mutex_initialized = false;
        memset(&_log_default, 0, sizeof _log_default);
    }
#endif // LOG_THREAD_IMPLEMENTATION

    memset(&_log, 0, sizeof _log);
}
// @audited cfw style=06ae41d347a9 test=06ae41d347a9