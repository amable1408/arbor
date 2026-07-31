#include <test/test.h>
#include <error/error.h>
#include <string.h>
#include <time.h>

/*==============================================================================
 * MARK: - Helpers
 *============================================================================*/
static USize _test_now(void) {
    return (USize) clock();
}

static FSize _test_elapsed_ms(USize const started_at) {
    USize const elapsed = _test_now() - started_at;

    return ((FSize) elapsed * 1000.0) / (FSize) CLOCKS_PER_SEC;
}

static FSize _test_elapsed_s(USize const started_at) {
    return _test_elapsed_ms(started_at) / 1000.0;
}

static char const *_test_label(char const *const name) {
    return name == nullptr ? "(unnamed)" : name;
}

static FILE *_test_stream(void) {
    FILE *const stream = log_get_stream();

    return stream == nullptr ? stdout : stream;
}

static USize _test_api_effective_failure_count(Test const *const self) {
    USize const covered_count = self->api_pass_count + self->api_failure_count;

    if (self->api_total_count <= covered_count) {
        return self->api_failure_count;
    }

    return self->api_failure_count + self->api_total_count - covered_count;
}

static void _test_print_count_line(char const *const label, USize const passed_count,
    USize const failure_count, USize const total_count) {
    fprintf(_test_stream(), "%-12s %llu passed, %llu failed, %llu total\n",
        label,
        (unsigned long long) passed_count,
        (unsigned long long) failure_count,
        (unsigned long long) total_count);
}

static void _test_print_detail(char const *const detail) {
    if (detail == nullptr) { return; }

    fprintf(_test_stream(), "        %s\n", detail);
}

static void _test_print_result(U8 const depth, bool const passed, char const *const name,
    FSize const elapsed_ms) {
    for (U8 i = 0; i < depth; i += 1) {
        fprintf(_test_stream(), "  ");
    }

    fprintf(_test_stream(), "%s %s (%.0f ms)\n",
        passed ? "+" : "x",
        _test_label(name),
        elapsed_ms);
}

static bool _test_record(Test *const self, char const *const name, bool const passed,
    char const *const detail) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->assertion_count += 1;

    if (passed) {
        self->assertion_pass_count += 1;
    } else {
        self->assertion_failure_count       += 1;
        self->current_suite_failure_count   += 1;
        self->current_case_failure_count    += 1;
        self->current_section_failure_count += 1;
    }

    if (self->verbose || !passed) {
        _test_print_result(3, passed, name, 0.0);

        if (!passed) {
            _test_print_detail(detail);
        }
    }

    trace_log_pop();

    return passed;
}

/*==============================================================================
 * MARK: - Public API
 *============================================================================*/
void test_api_begin(Test *const self, char const *const name, USize const total_count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->api_count         = 0;
    self->api_failure_count = 0;
    self->api_pass_count    = 0;
    self->api_total_count   = total_count;

    if (self->verbose) {
        fprintf(_test_stream(), "  api: %s (%llu functions)\n",
            _test_label(name),
            (unsigned long long) total_count);
    }

    trace_log_pop();
}

void test_api_end(Test *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (self->verbose) {
        USize const api_failure_count = _test_api_effective_failure_count(self);

        fprintf(_test_stream(), "  api %s: %llu passed, %llu failed, %llu total\n",
            api_failure_count == 0 ? "passed" : "failed",
            (unsigned long long) self->api_pass_count,
            (unsigned long long) api_failure_count,
            (unsigned long long) self->api_total_count);
    }

    trace_log_pop();
}

bool test_api_fail(Test *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->api_count         += 1;
    self->api_failure_count += 1;

    _test_print_result(2, false, name, 0.0);

    trace_log_pop();

    return false;
}

bool test_api_pass(Test *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->api_count      += 1;
    self->api_pass_count += 1;

    if (self->verbose) {
        _test_print_result(2, true, name, 0.0);
    }

    trace_log_pop();

    return true;
}

void test_case_begin(Test *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->case_count                 += 1;
    self->case_name                  = name;
    self->case_started_at            = _test_now();
    self->current_case_failure_count = 0;

    trace_log_pop();
}

void test_case_end(Test *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    bool const passed = self->current_case_failure_count == 0;

    if (passed) {
        self->case_pass_count += 1;
    } else {
        self->case_failure_count += 1;
    }

    _test_print_result(2, passed, self->case_name, _test_elapsed_ms(self->case_started_at));

    self->case_name = nullptr;

    trace_log_pop();
}

bool test_expect_bool(Test *const self, char const *const name, bool const expected,
    bool const actual) {
    bool const  passed      = expected == actual;
    char        detail[64]  = DEFAULT_INITIALIZATION;

    if (!passed) {
        snprintf(detail, sizeof(detail),
            "expected=%s actual=%s",
            expected ? "true" : "false",
            actual ? "true" : "false");
    }

    return _test_record(self, name, passed, passed ? nullptr : detail);
}

bool test_expect_data_contains(Test *const self, char const *const name, char const *const data,
    char const *const search) {
    bool const passed = data != nullptr && search != nullptr && strstr(data, search) != nullptr;

    return _test_record(self, name, passed, passed ? nullptr : "substring not found");
}

bool test_expect_f(Test *const self, char const *const name, FSize const expected,
    FSize const actual, FSize const tolerance) {
    FSize   const   diff        = expected > actual ? expected - actual : actual - expected;
    bool    const   passed      = diff <= tolerance;
    char            detail[128] = DEFAULT_INITIALIZATION;

    if (!passed) {
        snprintf(detail, sizeof(detail),
            "expected=%f actual=%f tolerance=%f",
            (FSize) expected,
            (FSize) actual,
            (FSize) tolerance);
    }

    return _test_record(self, name, passed, passed ? nullptr : detail);
}

bool test_expect_false(Test *const self, char const *const name, bool const actual) {
    return test_expect_bool(self, name, false, actual);
}

bool test_expect_i(Test *const self, char const *const name, ISize const expected,
    ISize const actual) {
    bool const  passed      = expected == actual;
    char        detail[96]  = DEFAULT_INITIALIZATION;

    if (!passed) {
        snprintf(detail, sizeof(detail),
            "expected=%lli actual=%lli",
            (long long) expected,
            (long long) actual);
    }

    return _test_record(self, name, passed, passed ? nullptr : detail);
}

bool test_expect_not_null(Test *const self, char const *const name, void const *const actual) {
    return _test_record(self, name, actual != nullptr, actual == nullptr ? "expected non-null" : nullptr);
}

bool test_expect_null(Test *const self, char const *const name, void const *const actual) {
    return _test_record(self, name, actual == nullptr, actual == nullptr ? nullptr : "expected null");
}

bool test_expect_string(Test *const self, char const *const name, char const *const expected,
    char const *const actual) {
    bool const  passed       = expected != nullptr && actual != nullptr && strcmp(expected, actual) == 0;
    char        detail[256]  = DEFAULT_INITIALIZATION;

    if (!passed) {
        snprintf(detail, sizeof(detail),
            "expected=%s actual=%s",
            _test_label(expected),
            _test_label(actual));
    }

    return _test_record(self, name, passed, passed ? nullptr : detail);
}

bool test_expect_true(Test *const self, char const *const name, bool const actual) {
    return test_expect_bool(self, name, true, actual);
}

bool test_expect_u(Test *const self, char const *const name, USize const expected,
    USize const actual) {
    bool const  passed      = expected == actual;
    char        detail[96]  = DEFAULT_INITIALIZATION;

    if (!passed) {
        snprintf(detail, sizeof(detail),
            "expected=%llu actual=%llu",
            (unsigned long long) expected,
            (unsigned long long) actual);
    }

    return _test_record(self, name, passed, passed ? nullptr : detail);
}

Test test_init(char const *const name) {
    Test self = DEFAULT_INITIALIZATION;

    self.name       = name;
    self.started_at = _test_now();

    return self;
}

void test_section_begin(Test *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->current_section_failure_count = 0;
    self->section_count                 += 1;
    self->section_name                  = name;
    self->section_started_at            = _test_now();

    trace_log_pop();
}

void test_section_end(Test *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    bool const passed = self->current_section_failure_count == 0;

    if (passed) {
        self->section_pass_count += 1;
    } else {
        self->section_failure_count += 1;
    }

    _test_print_result(3, passed, self->section_name, _test_elapsed_ms(self->section_started_at));

    self->section_name = nullptr;

    trace_log_pop();
}

void test_suite_begin(Test *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->current_suite_failure_count = 0;
    self->suite_count                 += 1;
    self->suite_name                  = name;
    self->suite_started_at            = _test_now();

    fprintf(_test_stream(), "  %s\n", _test_label(name));

    trace_log_pop();
}

void test_suite_end(Test *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    bool const passed = self->current_suite_failure_count == 0;

    if (passed) {
        self->suite_pass_count += 1;
    } else {
        self->suite_failure_count += 1;
    }

    self->suite_name = nullptr;

    trace_log_pop();
}

I32 test_uninit(Test *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize   const   api_failure_count   = _test_api_effective_failure_count(self);
    USize   const   total_failure_count = self->assertion_failure_count + api_failure_count;
    I32     const   result              = total_failure_count == 0 ? 0 : 1;

    fprintf(_test_stream(), "\n%s  %s\n\n",
        total_failure_count == 0 ? "PASS" : "FAIL",
        _test_label(self->name));

    _test_print_count_line("Test Suites:",
        self->suite_pass_count,
        self->suite_failure_count,
        self->suite_count);

    _test_print_count_line("Tests:",
        self->case_pass_count,
        self->case_failure_count,
        self->case_count);

    if (self->section_count > 0) {
        _test_print_count_line("Sections:",
            self->section_pass_count,
            self->section_failure_count,
            self->section_count);
    }

    _test_print_count_line("Assertions:",
        self->assertion_pass_count,
        self->assertion_failure_count,
        self->assertion_count);

    if (self->api_total_count > 0) {
        _test_print_count_line("API:",
            self->api_pass_count,
            api_failure_count,
            self->api_total_count);
    }

    fprintf(_test_stream(), "Time:        %.3f s\n", _test_elapsed_s(self->started_at));

    *self = (Test) DEFAULT_INITIALIZATION;

    trace_log_pop();

    return result;
}

void test_verbose_set(Test *const self, bool const value) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->verbose = value;

    trace_log_pop();
}
