// fuzz_from_file.c - fuzz harness for arbor's --from-file → render pipeline.
//
// arbor's --from-file input makes it a pure bytes → output function: it parses an
// arbitrary newline-separated path list into a tree, then renders it. That is the ideal
// fuzz surface — this harness feeds fuzzer-controlled bytes as the list and renders EVERY
// format, so ASan / UBSan / LSan can surface parser, escaper, and arithmetic defects.
//
// Two entry points share one body:
//   - LLVMFuzzerTestOneInput : libFuzzer (clang -fsanitize=fuzzer,address,undefined)
//   - main(argc, argv)       : standalone, replays each argv file once — drives AFL++
//                              (afl-clang-fast) or a plain gcc+ASan loop when clang's
//                              libFuzzer is unavailable. Built with -DARBOR_FUZZ_STANDALONE.
//
// Build/run recipes live in run_fuzz.sh (WSL).

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __linux__
#include <sys/mman.h>
#include <unistd.h>
#endif

#include <log/log.h>

#include "../../src/arbor.h"

/*==============================================================================
 * MARK: - Harness
 *============================================================================*/

static void _fuzz_init(void) {
    static bool started = false;

    if (started) {
        return;
    }

    LogConfig const log_config = { .level = LOG_LEVEL_ERROR, .stream = stderr, .timestamp_enabled = false, .autoflush = false };

    log_init(log_config);

    started = true;
}

// A stable path the harness rewrites for each input. On Linux it is a memfd exposed via
// /proc/self/fd/N, so fuzzing never touches disk (the temp-file-on-drvfs path was the
// throughput killer); elsewhere it is a /tmp file. Created once, reused for every input.
static char const* _fuzz_input_path(void) {
    static char path[64] = DEFAULT_INITIALIZATION;

    if (path[0] != '\0') {
        return path;
    }

#ifdef __linux__
    int const fd = memfd_create("arbor_fuzz", 0);

    if (fd >= 0) {
        snprintf(path, sizeof(path), "/proc/self/fd/%d", fd);

        return path;
    }
#endif

    snprintf(path, sizeof(path), "arbor_fuzz_list.tmp");

    return path;
}

// Render one fuzzer input (a path list) through every format with all detail flags on, so
// each renderer and the shared walk/free see the same adversarial tree.
static void _fuzz_run(U8 const *const data, USize const size) {
    static FILE *sink = nullptr;

    char const *const path = _fuzz_input_path();
    FILE *const list       = fopen(path, "wb"); // "wb" truncates the memfd/temp before rewrite

    if (list == nullptr) {
        return;
    }

    fwrite(data, 1, size, list);
    fclose(list);

    if (sink == nullptr) {
        sink = fopen("/dev/null", "wb");

        if (sink == nullptr) {
            return;
        }
    }

    ArborFormat const formats[] = {
        ARBOR_FORMAT_TREE, ARBOR_FORMAT_MARKDOWN, ARBOR_FORMAT_JSON, ARBOR_FORMAT_YAML,
        ARBOR_FORMAT_MERMAID, ARBOR_FORMAT_HTML, ARBOR_FORMAT_CSV, ARBOR_FORMAT_PATHS
    };

    for (USize i = 0; i < sizeof(formats) / sizeof(formats[0]); i += 1) {
        ArborOptions options = DEFAULT_INITIALIZATION;

        options.root        = "fuzz";
        options.from_file   = path;
        options.format      = formats[i];
        options.color       = ARBOR_COLOR_NEVER;
        options.show_size   = true;
        options.show_mtime  = true;
        options.show_counts = true;
        options.classify    = true;
        options.du          = true;
        options.summary     = true;
        options.out         = sink;

        arbor_run(&options);
    }
}

#ifdef ARBOR_FUZZ_STANDALONE

static U8* _fuzz_read_file(char const *const path, USize *const out_size) {
    FILE *const handle = fopen(path, "rb");

    if (handle == nullptr) {
        return nullptr;
    }

    fseek(handle, 0, SEEK_END);

    I64 const length = (I64) ftell(handle);

    fseek(handle, 0, SEEK_SET);

    if (length < 0) {
        fclose(handle);

        return nullptr;
    }

    U8 *const buffer = (U8*) memory_alloc((USize) length + 1);

    error_check_null(LOG_METADATA, "buffer", (void*) buffer);

    USize const read = fread(buffer, 1, (USize) length, handle);

    fclose(handle);

    *out_size = read;

    return buffer;
}

int main(int argc, char **argv) {
    _fuzz_init();

    for (int i = 1; i < argc; i += 1) {
        USize size    = 0;
        U8 *const data = _fuzz_read_file(argv[i], &size);

        if (data == nullptr) {
            continue;
        }

        _fuzz_run(data, size);
        memory_free(data);
    }

    return 0;
}

#else

int LLVMFuzzerInitialize(int *argc, char ***argv) {
    (void) argc;
    (void) argv;

    _fuzz_init();

    return 0;
}

int LLVMFuzzerTestOneInput(uint8_t const *const data, size_t const size) {
    _fuzz_run((U8 const*) data, (USize) size);

    return 0;
}

#endif
