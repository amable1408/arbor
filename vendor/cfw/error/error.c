/*
 * error.c - Implementation of centralized error checking utilities for the C Libraries Framework
 *
 * Each check is a no-op unless ERROR_CHECK_ENABLED is defined. On failure it prints the
 * current trace stack, logs the cause at LOG_LEVEL_ERROR through the log module, and aborts
 * the process with abort(). The shared _error_fail helper is the single place that decides
 * how a failure is reported and terminated.
 *
 * See error.h for API documentation and usage examples.
 */

/*==============================================================================
 * MARK: - Includes
 *============================================================================*/
#include <error/error.h>

/*==============================================================================
 * MARK: - Static/Internal Functions
 *============================================================================*/
#ifdef ERROR_CHECK_ENABLED
static void _error_fail(char const *const file, I32 const line, char const *const function, char const *const fmt, ...) {
    trace_log_print();

    char buffer[512] = DEFAULT_INITIALIZATION;

    va_list args = DEFAULT_INITIALIZATION;
    
    va_start(args, fmt);
    vsnprintf(buffer, sizeof buffer, fmt, args);
    va_end(args);

    log_message_2(LOG_LEVEL_ERROR, file, line, function, "%s", buffer);

    abort();
}
#endif // ERROR_CHECK_ENABLED

/*==============================================================================
 * MARK: - Public API
 *============================================================================*/
void error_fail_bad_format(char const *const file, I32 const line, char const *const function, char const *const variable, char const *const value) {
#ifdef ERROR_CHECK_ENABLED
    _error_fail(file, line, function, "BAD_FORMAT: %s:%s\n", variable, value);
#endif // ERROR_CHECK_ENABLED
}

void error_check_message(char const *const file, I32 const line, char const *const function, bool const cond, char const *const value) {
#ifdef ERROR_CHECK_ENABLED
    if (cond) {
        _error_fail(file, line, function, "%s\n", value);
    }
#endif // ERROR_CHECK_ENABLED
}

void error_check_null(char const *const file, I32 const line, char const *const function, char const *const variable, void const *const value) {
#ifdef ERROR_CHECK_ENABLED
    if (value == nullptr) {
        _error_fail(file, line, function, "[nullptr_POINTER] > %s > %p\n", variable, (void*) value);
    }
#endif // ERROR_CHECK_ENABLED
}

void error_check_non_value_float(char const *const file, I32 const line, char const *const function, char const *const variable, FSize const value) {
#ifdef ERROR_CHECK_ENABLED
    if (value == 0.0) {
        _error_fail(file, line, function, "[NON_VALUE] > %s > %.1f\n", variable, value);
    }
#endif // ERROR_CHECK_ENABLED
}

void error_check_non_value_int(char const *const file, I32 const line, char const *const function, char const *const variable, ISize const value) {
#ifdef ERROR_CHECK_ENABLED
    if (value == 0) {
        _error_fail(file, line, function, "[NON_VALUE] > %s > %lld\n", variable, value);
    }
#endif // ERROR_CHECK_ENABLED
}

void error_check_non_value_uint(char const *const file, I32 const line, char const *const function, char const *const variable, USize const value) {
#ifdef ERROR_CHECK_ENABLED
    if (value == 0) {
        _error_fail(file, line, function, "[NON_VALUE] > %s > %llu\n", variable, value);
    }
#endif // ERROR_CHECK_ENABLED
}

void error_check_out_of_bound_int(char const *const file, I32 const line, char const *const function, char const *const var_name_0, ISize const var_value_0, char const *const var_name_1, ISize const var_value_1, char const *const cond, bool const value) {
#ifdef ERROR_CHECK_ENABLED
    if (value) {
        _error_fail(file, line, function, "[OUT_OF_BOUND_INT] > [%s == %lld] && [%s == %lld] > [%s == true]\n", var_name_0, var_value_0, var_name_1, var_value_1, cond);
    }
#endif // ERROR_CHECK_ENABLED
}

void error_check_out_of_bound_uint(char const *const file, I32 const line, char const *const function, char const *const var_name_0, USize const var_value_0, char const *const var_name_1, USize const var_value_1, char const *const cond, bool const value) {
#ifdef ERROR_CHECK_ENABLED
    if (value) {
        _error_fail(file, line, function, "[OUT_OF_BOUND_UINT] > [%s == %llu] && [%s == %llu] > [%s == true]\n", var_name_0, var_value_0, var_name_1, var_value_1, cond);
    }
#endif // ERROR_CHECK_ENABLED
}

void error_check_wrong_value(char const *const file, I32 const line, char const *const function, char const *const variable, bool const value) {
#ifdef ERROR_CHECK_ENABLED
    if (value) {
        _error_fail(file, line, function, "[WRONG_VALUE] > %s\n", variable);
    }
#endif // ERROR_CHECK_ENABLED
}
// @audited cfw style=30604dd8e066 memsec=30604dd8e066 test=30604dd8e066