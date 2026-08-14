#include <argparse/argparse.h>

/*==============================================================================
 * MARK: - Private
 *============================================================================*/

#define _ARGPARSE_HELP_COLUMN_MAX 28
#define _ARGPARSE_HELP_SIZE 256
#define _ARGPARSE_INVOCATION_SIZE 160
#define _ARGPARSE_METAVAR_SIZE 64

enum {
    _ARG_KIND_OPTION,
    _ARG_KIND_FLAG,
    _ARG_KIND_COUNT,
    _ARG_KIND_APPEND,
    _ARG_KIND_POSITIONAL
};

#ifdef ARENA_IMPLEMENTATION
static void* _argparse_borrow(ArgParser *const self, USize const size) {
    return allocator_borrow(size, self->allocator);
}
#else
static void* _argparse_borrow(ArgParser *const self, USize const size) {
    (void) self;

    return allocator_borrow(size);
}
#endif // ARENA_IMPLEMENTATION

#ifdef ARENA_IMPLEMENTATION
static void _argparse_release(ArgParser *const self, void *const buffer) {
    if (!memory_empty(self->allocator)) {
        return;
    }

    allocator_release(buffer, nullptr);
}
#else
static void _argparse_release(ArgParser *const self, void *const buffer) {
    (void) self;

    allocator_release(buffer);
}
#endif // ARENA_IMPLEMENTATION

static char* _argparse_skip_dashes(char const *const value) {
    char const *result = value;

    while (*result == '-') {
        result += 1;
    }

    return (char*) result;
}

static bool _argparse_looks_like_negative_number(char const *const token) {
    if (token[0] != '-') {
        return false;
    }

    if (char_is_number(token[1])) {
        return true;
    }

    return token[1] == '.' && char_is_number(token[2]);
}

static bool _argparse_is_option_token(char const *const token) {
    return token[0] == '-' && token[1] != '\0' && !_argparse_looks_like_negative_number(token);
}

static char* _argparse_derive_dest(char const *const name_short, char const *const name_long, char const *const name_pos) {
    if (!memory_empty(name_pos)) {
        return (char*) name_pos;
    }

    if (!memory_empty(name_long)) {
        return _argparse_skip_dashes(name_long);
    }

    return _argparse_skip_dashes(name_short);
}

static char* _argparse_display_name(Arg const *const arg) {
    if (!memory_empty(arg->name_long)) {
        return (char*) arg->name_long;
    }

    if (!memory_empty(arg->name_short)) {
        return (char*) arg->name_short;
    }

    return (char*) arg->dest;
}

static void _argparse_metavar(Arg const *const arg, char *const buffer, USize const size) {
    if (!memory_empty(arg->metavar)) {
        char_copy_truncate(buffer, size, arg->metavar);

        return;
    }

    if (!memory_empty(arg->choices)) {
        char_copy_truncate(buffer, size, "{");

        for (char const *const *choice = arg->choices; !memory_empty(*choice); choice += 1) {
            USize const length = char_length(buffer);

            char_format(buffer + length, size - length, "%s%s", (choice == arg->choices) ? "" : ",", *choice);
        }

        USize const length = char_length(buffer);

        char_format(buffer + length, size - length, "}");

        return;
    }

    char_copy_truncate(buffer, size, arg->dest);
    char_upper_1(buffer);
}

static void _argparse_compose_help(Arg const *const arg, char *const buffer, USize const size) {
    buffer[0] = '\0';

    if (!memory_empty(arg->help)) {
        char_copy_truncate(buffer, size, arg->help);
    }

    if (arg->has_default) {
        USize const length = char_length(buffer);

        switch (arg->type) {
            case ARG_STRING: {
                char_format(buffer + length, size - length, " (default: %s)", memory_empty(arg->value.as_raw) ? "" : arg->value.as_raw);

                break;
            }
            case ARG_NUMBER_I: {
                char_format(buffer + length, size - length, " (default: %lld)", (long long) arg->value.as_i);

                break;
            }
            case ARG_NUMBER_U: {
                char_format(buffer + length, size - length, " (default: %llu)", (unsigned long long) arg->value.as_u);

                break;
            }
            case ARG_NUMBER_F: {
                char_format(buffer + length, size - length, " (default: %g)", (double) arg->value.as_f);

                break;
            }
            case ARG_BOOL: {
                char_format(buffer + length, size - length, " (default: %s)", arg->value.as_bool ? "true" : "false");

                break;
            }
        }
    }

    if (!memory_empty(arg->env)) {
        USize const length = char_length(buffer);

        char_format(buffer + length, size - length, " (env: %s)", arg->env);
    }
}

static void _argparse_format_invocation(Arg const *const arg, char *const buffer, USize const size) {
    if (arg->kind == _ARG_KIND_POSITIONAL) {
        char_copy_truncate(buffer, size, arg->dest);

        return;
    }

    bool const has_value = arg->kind == _ARG_KIND_OPTION || arg->kind == _ARG_KIND_APPEND;

    char metavar[_ARGPARSE_METAVAR_SIZE] = DEFAULT_INITIALIZATION;

    if (has_value) {
        _argparse_metavar(arg, metavar, sizeof(metavar));
    }

    if (!memory_empty(arg->name_short) && !memory_empty(arg->name_long)) {
        if (has_value) {
            char_format(buffer, size, "%s, %s %s", arg->name_short, arg->name_long, metavar);
        }
        else {
            char_format(buffer, size, "%s, %s", arg->name_short, arg->name_long);
        }

        return;
    }

    char const *const name = memory_empty(arg->name_long) ? arg->name_short : arg->name_long;

    if (has_value) {
        char_format(buffer, size, "%s %s", name, metavar);
    }
    else {
        char_copy_truncate(buffer, size, name);
    }
}

static USize _argparse_positional_count(ArgParser const *const self) {
    USize count = 0;

    for (USize i = 0; i < self->args_size; i += 1) {
        if (self->args[i]->kind == _ARG_KIND_POSITIONAL) {
            count += 1;
        }
    }

    return count;
}

static USize _argparse_terminal_width(FILE *const stream) {
    U16 cols = 0;
    U16 rows = 0;

    if (console_is_terminal(stream) && console_size(&cols, &rows) && cols > 0) {
        return (cols > 120) ? 120 : (USize) cols;
    }

    return 80;
}

static void _argparse_print_entry(FILE *const stream, char const *const invocation, char const *const help, USize const column, USize const width) {
    fprintf(stream, "  %s", invocation);

    if (memory_empty(help) || help[0] == '\0') {
        fprintf(stream, "\n");

        return;
    }

    USize const printed = 2 + char_length(invocation);

    if (printed < column) {
        for (USize i = printed; i < column; i += 1) {
            fputc(' ', stream);
        }
    }
    else {
        fprintf(stream, "\n");

        for (USize i = 0; i < column; i += 1) {
            fputc(' ', stream);
        }
    }

    USize const available = (width > column + 20) ? width - column : 40;
    USize line_length     = 0;
    char const *word      = help;

    while (*word != '\0') {
        while (*word == ' ') {
            word += 1;
        }

        if (*word == '\0') {
            break;
        }

        char const *end = word;

        while (*end != '\0' && *end != ' ') {
            end += 1;
        }

        USize const word_length = (USize) (end - word);

        if (line_length > 0 && line_length + 1 + word_length > available) {
            fprintf(stream, "\n");

            for (USize i = 0; i < column; i += 1) {
                fputc(' ', stream);
            }

            line_length = 0;
        }

        if (line_length > 0) {
            fputc(' ', stream);

            line_length += 1;
        }

        fwrite(word, 1, word_length, stream);

        line_length += word_length;
        word         = end;
    }

    fprintf(stream, "\n");
}

static void _argparse_prog_path(ArgParser const *const self, char *const buffer, USize const size) {
    if (memory_empty(self->parent)) {
        char_copy_truncate(buffer, size, memory_empty(self->prog) ? "program" : self->prog);

        return;
    }

    _argparse_prog_path(self->parent, buffer, size);

    USize const length = char_length(buffer);

    char_format(buffer + length, size - length, " %s", memory_empty(self->name) ? "?" : self->name);
}

static void _argparse_usage_option(Arg const *const arg, char *const buffer, USize const size) {
    char const *const name = memory_empty(arg->name_short) ? arg->name_long : arg->name_short;

    if (arg->kind == _ARG_KIND_OPTION || arg->kind == _ARG_KIND_APPEND) {
        char metavar[_ARGPARSE_METAVAR_SIZE] = DEFAULT_INITIALIZATION;

        _argparse_metavar(arg, metavar, sizeof(metavar));

        char_format(buffer, size, "%s %s", name, metavar);

        return;
    }

    char_copy_truncate(buffer, size, name);
}

static void _argparse_usage_positional(Arg const *const arg, char *const buffer, USize const size) {
    if (arg->nargs_min == 0 && arg->nargs_max == 1) {
        char_format(buffer, size, "[%s]", arg->dest);

        return;
    }

    if (arg->nargs_min == 0) {
        char_format(buffer, size, "[%s ...]", arg->dest);

        return;
    }

    if (arg->nargs_max > 1) {
        char_format(buffer, size, "%s [%s ...]", arg->dest, arg->dest);

        return;
    }

    char_copy_truncate(buffer, size, arg->dest);
}

static void* _argparse_list_create(ArgParser *const self, ArgType const type) {
#ifdef ARENA_IMPLEMENTATION
    if (!memory_empty(self->allocator)) {
        switch (type) {
            case ARG_STRING:   { return al_str_alloc_new_1(self->allocator); }
            case ARG_NUMBER_I: { return al_i64_alloc_new_1(self->allocator); }
            case ARG_NUMBER_U: { return al_u64_alloc_new_1(self->allocator); }
            case ARG_NUMBER_F: { return al_f64_alloc_new_1(self->allocator); }
            default:           { return nullptr; }
        }
    }
#endif // ARENA_IMPLEMENTATION

    switch (type) {
        case ARG_STRING:   { return al_str_new_1(); }
        case ARG_NUMBER_I: { return al_i64_new_1(); }
        case ARG_NUMBER_U: { return al_u64_new_1(); }
        case ARG_NUMBER_F: { return al_f64_new_1(); }
        default:           { return nullptr; }
    }
}

static void _argparse_list_delete(ArgParser *const self, Arg *const arg) {
#ifdef ARENA_IMPLEMENTATION
    if (!memory_empty(self->allocator)) {
        return;
    }
#endif // ARENA_IMPLEMENTATION

    if (memory_empty(arg->list)) {
        return;
    }

    switch (arg->type) {
        case ARG_STRING:   { AL_Str *list = (AL_Str*) arg->list; al_str_delete(&list); break; }
        case ARG_NUMBER_I: { AL_I64 *list = (AL_I64*) arg->list; al_i64_delete(&list); break; }
        case ARG_NUMBER_U: { AL_U64 *list = (AL_U64*) arg->list; al_u64_delete(&list); break; }
        case ARG_NUMBER_F: { AL_F64 *list = (AL_F64*) arg->list; al_f64_delete(&list); break; }
        default:           { break; }
    }
}

static ArgParseResult _argparse_error(ArgParser *const self, ArgParseResult const result, char const *const format, ...) {
    va_list args = DEFAULT_INITIALIZATION;

    va_start(args, format);
    vsnprintf(self->error_message, ARGPARSE_ERROR_MESSAGE_SIZE, format, args);
    va_end(args);

    return result;
}

static ArgParseResult _argparse_check_constraints(ArgParser *const self, Arg *const arg, char const *const value) {
    if (!memory_empty(arg->choices)) {
        bool matched = false;

        for (char const *const *choice = arg->choices; !memory_empty(*choice); choice += 1) {
            if (char_equal_1(*choice, value)) {
                matched = true;

                break;
            }
        }

        if (!matched) {
            return _argparse_error(self, ARGPARSE_ERROR_INVALID_CHOICE, "invalid choice '%s' for '%s'", value, _argparse_display_name(arg));
        }
    }

    if (arg->has_range) {
        FSize number = 0.0;

        if (char_try_to_number_f(value, &number) && (number < arg->range_min || number > arg->range_max)) {
            return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "value '%s' out of range for '%s'", value, _argparse_display_name(arg));
        }
    }

    if (arg->validate != nullptr) {
        char const *message = nullptr;

        if (!arg->validate(arg, value, arg->validate_user, &message)) {
            if (!memory_empty(message)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "%s", message);
            }

            return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid value '%s' for '%s'", value, _argparse_display_name(arg));
        }
    }

    return ARGPARSE_OK;
}

static ArgParseResult _argparse_convert(ArgParser *const self, Arg *const arg, char const *const value) {
    switch (arg->type) {
        case ARG_STRING: {
            arg->value.as_raw = value;

            break;
        }
        case ARG_NUMBER_I: {
            ISize number = 0;

            if (!char_try_to_number_i(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid integer '%s' for '%s'", value, _argparse_display_name(arg));
            }

            arg->value.as_i = number;

            break;
        }
        case ARG_NUMBER_U: {
            USize number = 0;

            if (!char_try_to_number_u(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid unsigned integer '%s' for '%s'", value, _argparse_display_name(arg));
            }

            arg->value.as_u = number;

            break;
        }
        case ARG_NUMBER_F: {
            FSize number = 0.0;

            if (!char_try_to_number_f(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid number '%s' for '%s'", value, _argparse_display_name(arg));
            }

            arg->value.as_f = number;

            break;
        }
        case ARG_BOOL: {
            bool parsed = false;

            if (!char_try_to_bool(value, &parsed)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid boolean '%s' for '%s'", value, _argparse_display_name(arg));
            }

            arg->value.as_bool = parsed;

            break;
        }
    }

    ArgParseResult const check = _argparse_check_constraints(self, arg, value);

    if (check != ARGPARSE_OK) {
        return check;
    }

    arg->is_set = true;

    return ARGPARSE_OK;
}

static ArgParseResult _argparse_append_value(ArgParser *const self, Arg *const arg, char const *const value) {
    ArgParseResult const check = _argparse_check_constraints(self, arg, value);

    if (check != ARGPARSE_OK) {
        return check;
    }

    if (memory_empty(arg->list)) {
        arg->list = _argparse_list_create(self, arg->type);
    }

    switch (arg->type) {
        case ARG_STRING: {
            USize const size = char_length(value);
            Str element      = str_init_1();

            if (size > 0) {
                char *const copy = (char*) _argparse_borrow(self, size + CHAR_END_CHARACTER);

                char_copy_truncate(copy, size + CHAR_END_CHARACTER, value);

                element = str_init_3(copy, size);

                /* str_init_3 yields a non-owning VIEW, so without this the block leaks on
                 * every collected value. The flag is conditional, NOT a plain `true`: this
                 * block comes from _argparse_borrow, which is arena-backed when the parser has
                 * an allocator - and _argparse_list_delete deliberately skips the list in that
                 * case so the arena can reclaim it wholesale. Claiming ownership there would
                 * hand a free() an arena pointer. */
#ifdef ARENA_IMPLEMENTATION
                element.owned = memory_empty(self->allocator);
#else
                element.owned = true;
#endif // ARENA_IMPLEMENTATION
            }

            al_str_add_last((AL_Str*) arg->list, &element);

            break;
        }
        case ARG_NUMBER_I: {
            ISize number = 0;

            if (!char_try_to_number_i(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid integer '%s' for '%s'", value, _argparse_display_name(arg));
            }

            al_i64_add_last((AL_I64*) arg->list, (I64) number);

            break;
        }
        case ARG_NUMBER_U: {
            USize number = 0;

            if (!char_try_to_number_u(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid unsigned integer '%s' for '%s'", value, _argparse_display_name(arg));
            }

            al_u64_add_last((AL_U64*) arg->list, (U64) number);

            break;
        }
        case ARG_NUMBER_F: {
            FSize number = 0.0;

            if (!char_try_to_number_f(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid number '%s' for '%s'", value, _argparse_display_name(arg));
            }

            al_f64_add_last((AL_F64*) arg->list, (F64) number);

            break;
        }
        case ARG_BOOL: {
            error_check_wrong_value(LOG_METADATA, "bool cannot be a list", true);

            break;
        }
    }

    arg->is_set = true;

    return ARGPARSE_OK;
}

static ArgParseResult _argparse_assign_one(ArgParser *const self, Arg *const arg, char const *const token) {
    if (arg->kind == _ARG_KIND_APPEND || arg->nargs_max > 1) {
        return _argparse_append_value(self, arg, token);
    }

    return _argparse_convert(self, arg, token);
}

static ArgParseResult _argparse_consume(ArgParser *const self, Arg *const arg, char const *const inline_value, char **const argv, I32 const argc, I32 *const index) {
    if (arg->kind == _ARG_KIND_APPEND) {
        char const *value = inline_value;

        if (memory_empty(value)) {
            if (*index + 1 >= argc) {
                return _argparse_error(self, ARGPARSE_ERROR_MISSING_VALUE, "option '%s' requires a value", _argparse_display_name(arg));
            }

            *index += 1;
            value = argv[*index];
        }

        return _argparse_append_value(self, arg, value);
    }

    if (arg->nargs_max <= 1) {
        char const *value = inline_value;

        if (memory_empty(value)) {
            if (arg->nargs_min == 0) {
                if (*index + 1 < argc && !_argparse_is_option_token(argv[*index + 1])) {
                    *index += 1;
                    value = argv[*index];
                }
                else {
                    arg->is_set = true;

                    return ARGPARSE_OK;
                }
            }
            else {
                if (*index + 1 >= argc) {
                    return _argparse_error(self, ARGPARSE_ERROR_MISSING_VALUE, "option '%s' requires a value", _argparse_display_name(arg));
                }

                *index += 1;
                value = argv[*index];
            }
        }

        return _argparse_convert(self, arg, value);
    }

    USize consumed = 0;

    if (!memory_empty(inline_value)) {
        ArgParseResult const result = _argparse_append_value(self, arg, inline_value);

        if (result != ARGPARSE_OK) {
            return result;
        }

        consumed += 1;
    }

    while (consumed < arg->nargs_max && *index + 1 < argc && !_argparse_is_option_token(argv[*index + 1])) {
        *index += 1;

        ArgParseResult const result = _argparse_append_value(self, arg, argv[*index]);

        if (result != ARGPARSE_OK) {
            return result;
        }

        consumed += 1;
    }

    if (consumed < arg->nargs_min) {
        return _argparse_error(self, ARGPARSE_ERROR_MISSING_VALUE, "option '%s' requires at least %u value(s)", _argparse_display_name(arg), (U32) arg->nargs_min);
    }

    return ARGPARSE_OK;
}

static ArgParseResult _argparse_match_positionals(ArgParser *const self, char const **const tokens, USize const count) {
    USize sum_min      = 0;
    USize positional_n = 0;
    ISize flexible     = -1;

    for (USize i = 0; i < self->args_size; i += 1) {
        Arg const *const arg = self->args[i];

        if (arg->kind != _ARG_KIND_POSITIONAL) {
            continue;
        }

        sum_min += arg->nargs_min;

        if (arg->nargs_min != arg->nargs_max) {
            error_check_wrong_value(LOG_METADATA, "multiple variadic positionals", flexible != -1);

            flexible = (ISize) positional_n;
        }

        positional_n += 1;
    }

    if (count < sum_min) {
        USize remaining = count;

        for (USize i = 0; i < self->args_size; i += 1) {
            Arg const *const arg = self->args[i];

            if (arg->kind != _ARG_KIND_POSITIONAL) {
                continue;
            }

            if (remaining < arg->nargs_min) {
                return _argparse_error(self, ARGPARSE_ERROR_MISSING_REQUIRED, "missing required argument '%s'", arg->dest);
            }

            remaining -= arg->nargs_min;
        }

        return _argparse_error(self, ARGPARSE_ERROR_MISSING_REQUIRED, "missing required argument(s)");
    }

    USize const extra = count - sum_min;

    if (flexible == -1 && extra > 0) {
        return _argparse_error(self, ARGPARSE_ERROR_UNEXPECTED_POSITIONAL, "unexpected argument '%s'", tokens[count - extra]);
    }

    USize token_index      = 0;
    USize positional_index = 0;

    for (USize i = 0; i < self->args_size; i += 1) {
        Arg *const arg = self->args[i];

        if (arg->kind != _ARG_KIND_POSITIONAL) {
            continue;
        }

        USize take = arg->nargs_min;

        if ((ISize) positional_index == flexible) {
            take += extra;

            if (arg->nargs_max != ARGPARSE_NARGS_UNBOUNDED && take > arg->nargs_max) {
                return _argparse_error(self, ARGPARSE_ERROR_UNEXPECTED_POSITIONAL, "unexpected argument '%s'", tokens[token_index + arg->nargs_max]);
            }
        }

        for (USize k = 0; k < take; k += 1) {
            ArgParseResult const result = _argparse_assign_one(self, arg, tokens[token_index]);

            if (result != ARGPARSE_OK) {
                return result;
            }

            token_index += 1;
        }

        if (take > 0) {
            arg->is_set = true;
        }

        positional_index += 1;
    }

    return ARGPARSE_OK;
}

#ifdef ARENA_IMPLEMENTATION
static ArgParser* _argparse_new(char const *const prog, char const *const description, Arena *const allocator)
#else
static ArgParser* _argparse_new(char const *const prog, char const *const description)
#endif // ARENA_IMPLEMENTATION
{
#ifdef ARENA_IMPLEMENTATION
    ArgParser *const self = (ArgParser*) allocator_borrow(sizeof(ArgParser), allocator);
#else
    ArgParser *const self = (ArgParser*) allocator_borrow(sizeof(ArgParser));
#endif // ARENA_IMPLEMENTATION

    self->prog         = prog;
    self->description  = description;
    self->allow_abbrev = true;
    self->add_help     = true;
#ifdef ARENA_IMPLEMENTATION
    self->allocator    = allocator;
    // A null allocator means heap-backed (argparse_new in an arena build), matching how
    // the parser's own allocations fall back through allocator_borrow(size, nullptr).
    self->groups       = (!memory_empty(allocator)) ? al_void_alloc_init_1(allocator) : al_void_init_1();
    self->exclusives   = (!memory_empty(allocator)) ? al_void_alloc_init_1(allocator) : al_void_init_1();
#else
    self->groups       = al_void_init_1();
    self->exclusives   = al_void_init_1();
#endif // ARENA_IMPLEMENTATION

    return self;
}

static void _argparse_grow(ArgParser *const self) {
    if (self->args_size < self->args_capacity) {
        return;
    }

    USize const capacity = (self->args_capacity == 0) ? 8 : self->args_capacity * 2;
    Arg **const args     = (Arg**) _argparse_borrow(self, sizeof(Arg*) * capacity);

    for (USize i = 0; i < self->args_size; i += 1) {
        args[i] = self->args[i];
    }

    if (!memory_empty(self->args)) {
        _argparse_release(self, self->args);
    }

    self->args          = args;
    self->args_capacity = capacity;
}

static Arg* _argparse_add(ArgParser *const self,
    char const *const name_short, char const *const name_long, char const *const name_pos, ArgType const type, U32 const kind, char const *const help) {
    error_check_null(LOG_METADATA, "self", (void*) self);

    if (!memory_empty(name_short)) {
        error_check_wrong_value(LOG_METADATA, "malformed short name", name_short[0] != '-' || name_short[1] == '\0' || name_short[1] == '-' || name_short[2] != '\0');
    }

    if (!memory_empty(name_long)) {
        error_check_wrong_value(LOG_METADATA, "malformed long name", name_long[0] != '-' || name_long[1] != '-' || name_long[2] == '\0');
    }

    char const *const dest = _argparse_derive_dest(name_short, name_long, name_pos);
    bool duplicate         = false;

    for (USize i = 0; i < self->args_size; i += 1) {
        if (char_equal_1(self->args[i]->dest, dest)) {
            duplicate = true;
        }
    }

    error_check_wrong_value(LOG_METADATA, "duplicate dest", duplicate);

    _argparse_grow(self);

    Arg *const arg = (Arg*) _argparse_borrow(self, sizeof(Arg));

    arg->name_short = name_short;
    arg->name_long  = name_long;
    arg->help       = help;
    arg->type       = type;
    arg->kind       = kind;
    arg->nargs_min  = 1;
    arg->nargs_max  = 1;
    arg->dest       = dest;

    self->args[self->args_size] = arg;
    self->args_size += 1;

    return arg;
}

static Arg* _argparse_find(ArgParser const *const self, char const *const name) {
    char const *const key = _argparse_skip_dashes(name);

    for (USize i = 0; i < self->args_size; i += 1) {
        Arg *const arg = self->args[i];

        if (char_equal_1(arg->dest, key)) {
            return arg;
        }
    }

    return nullptr;
}

static Arg* _argparse_find_long(ArgParser const *const self, char const *const name, USize const name_size, bool *const ambiguous) {
    Arg *prefix_match  = nullptr;
    USize prefix_count = 0;

    for (USize i = 0; i < self->args_size; i += 1) {
        Arg *const arg = self->args[i];

        if (memory_empty(arg->name_long)) {
            continue;
        }

        USize const long_size = char_length(arg->name_long);

        if (long_size == name_size && char_compare_equal_2(arg->name_long, name_size, name, name_size)) {
            return arg;
        }

        if (self->allow_abbrev && long_size > name_size && char_compare_equal_2(arg->name_long, name_size, name, name_size)) {
            prefix_match  = arg;
            prefix_count += 1;
        }
    }

    if (prefix_count > 1) {
        *ambiguous = true;

        return nullptr;
    }

    return prefix_match;
}

static Arg* _argparse_find_short(ArgParser const *const self, char const target) {
    for (USize i = 0; i < self->args_size; i += 1) {
        Arg *const arg = self->args[i];

        if (memory_empty(arg->name_short)) {
            continue;
        }

        if (arg->name_short[1] == target) {
            return arg;
        }
    }

    return nullptr;
}

static ArgParseResult _argparse_parse_long(ArgParser *const self, char const *const token, char **const argv, I32 const argc, I32 *const index) {
    char const *const equal = char_find_slice_1(token, 0, '=');
    USize const name_size   = memory_empty(equal) ? char_length(token) : (USize) (equal - token);

    bool ambiguous = false;
    Arg *const arg = _argparse_find_long(self, token, name_size, &ambiguous);

    if (ambiguous) {
        char candidates[_ARGPARSE_HELP_SIZE] = DEFAULT_INITIALIZATION;
        bool first                           = true;

        for (USize i = 0; i < self->args_size; i += 1) {
            Arg const *const candidate = self->args[i];

            if (memory_empty(candidate->name_long) || char_length(candidate->name_long) <= name_size || !char_compare_equal_2(candidate->name_long, name_size, token, name_size)) {
                continue;
            }

            USize const length = char_length(candidates);

            char_format(candidates + length, sizeof(candidates) - length, "%s%s", first ? "" : ", ", candidate->name_long);

            first = false;
        }

        return _argparse_error(self, ARGPARSE_ERROR_AMBIGUOUS_OPTION, "ambiguous option '%s' matches %s", token, candidates);
    }

    if (memory_empty(arg)) {
        return _argparse_error(self, ARGPARSE_ERROR_UNKNOWN_OPTION, "unknown option '%s'", token);
    }

    if (arg->kind == _ARG_KIND_FLAG) {
        if (!memory_empty(equal)) {
            return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "option '%s' takes no value", arg->name_long);
        }

        arg->value.as_bool = true;
        arg->is_set        = true;

        return ARGPARSE_OK;
    }

    if (arg->kind == _ARG_KIND_COUNT) {
        if (!memory_empty(equal)) {
            return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "option '%s' takes no value", arg->name_long);
        }

        arg->value.as_u += 1;
        arg->is_set      = true;

        return ARGPARSE_OK;
    }

    char const *const inline_value = memory_empty(equal) ? nullptr : (equal + 1);

    return _argparse_consume(self, arg, inline_value, argv, argc, index);
}

static ArgParseResult _argparse_parse_short(ArgParser *const self, char const *const token, char **const argv, I32 const argc, I32 *const index) {
    for (USize c = 1; token[c] != '\0'; c += 1) {
        Arg *const arg = _argparse_find_short(self, token[c]);

        if (memory_empty(arg)) {
            return _argparse_error(self, ARGPARSE_ERROR_UNKNOWN_OPTION, "unknown option '-%c'", token[c]);
        }

        if (arg->kind == _ARG_KIND_FLAG) {
            arg->value.as_bool = true;
            arg->is_set        = true;

            continue;
        }

        if (arg->kind == _ARG_KIND_COUNT) {
            arg->value.as_u += 1;
            arg->is_set      = true;

            continue;
        }

        char const *const inline_value = (token[c + 1] != '\0') ? &token[c + 1] : nullptr;

        return _argparse_consume(self, arg, inline_value, argv, argc, index);
    }

    return ARGPARSE_OK;
}

static ArgParseResult _argparse_resolve(ArgParser *const self) {
    for (USize i = 0; i < self->args_size; i += 1) {
        Arg *const arg = self->args[i];

        if (arg->is_set) {
            arg->source = ARG_SOURCE_CLI;

            continue;
        }

        if (memory_empty(arg->env)) {
            continue;
        }

        char const *const value = getenv(arg->env);

        if (memory_empty(value)) {
            continue;
        }

        ArgParseResult const result = (arg->kind == _ARG_KIND_APPEND || arg->nargs_max > 1)
            ? _argparse_append_value(self, arg, value)
            : _argparse_convert(self, arg, value);

        if (result != ARGPARSE_OK) {
            return result;
        }

        arg->source = ARG_SOURCE_ENV;
    }

    for (USize i = 0; i < self->args_size; i += 1) {
        Arg const *const arg = self->args[i];

        if (arg->required && !arg->is_set && arg->kind != _ARG_KIND_POSITIONAL) {
            return _argparse_error(self, ARGPARSE_ERROR_MISSING_REQUIRED, "the following argument is required: %s", _argparse_display_name(arg));
        }
    }

    return ARGPARSE_OK;
}

static void _argparse_grow_subparsers(ArgParser *const self) {
    if (self->subparsers_size < self->subparsers_capacity) {
        return;
    }

    USize const capacity = (self->subparsers_capacity == 0) ? 4 : self->subparsers_capacity * 2;
    ArgParser **const subparsers = (ArgParser**) _argparse_borrow(self, sizeof(ArgParser*) * capacity);

    for (USize i = 0; i < self->subparsers_size; i += 1) {
        subparsers[i] = self->subparsers[i];
    }

    if (!memory_empty(self->subparsers)) {
        _argparse_release(self, self->subparsers);
    }

    self->subparsers          = subparsers;
    self->subparsers_capacity = capacity;
}

static ArgParser* _argparse_find_subparser(ArgParser const *const self, char const *const name, bool *const ambiguous) {
    ArgParser *prefix_match = nullptr;
    USize prefix_count      = 0;
    USize const name_size   = char_length(name);

    for (USize i = 0; i < self->subparsers_size; i += 1) {
        ArgParser *const sub = self->subparsers[i];
        USize const sub_size = char_length(sub->name);

        if (char_equal_1(sub->name, name)) {
            return sub;
        }

        if (self->allow_abbrev && name_size > 0 && sub_size > name_size && char_compare_equal_2(sub->name, name_size, name, name_size)) {
            prefix_match  = sub;
            prefix_count += 1;
        }
    }

    if (prefix_count > 1) {
        *ambiguous = true;

        return nullptr;
    }

    return prefix_match;
}

static void _argparse_free(ArgParser *const parser) {
    for (USize i = 0; i < parser->args_size; i += 1) {
        _argparse_list_delete(parser, parser->args[i]);
        _argparse_release(parser, parser->args[i]);
    }

    if (!memory_empty(parser->args)) {
        _argparse_release(parser, parser->args);
    }

    for (USize i = 0; i < parser->subparsers_size; i += 1) {
        _argparse_free(parser->subparsers[i]);
    }

    if (!memory_empty(parser->subparsers)) {
        _argparse_release(parser, parser->subparsers);
    }

    for (USize i = 0; i < al_void_get_size(&parser->groups); i += 1) {
        _argparse_release(parser, *al_void_at(&parser->groups, i));
    }

    al_void_uninit(&parser->groups);

    for (USize i = 0; i < al_void_get_size(&parser->exclusives); i += 1) {
        _argparse_release(parser, *al_void_at(&parser->exclusives, i));
    }

    al_void_uninit(&parser->exclusives);

    _argparse_release(parser, parser);
}

static ArgParseResult _argparse_check_exclusives(ArgParser *const self) {
    for (USize e = 0; e < al_void_get_size(&self->exclusives); e += 1) {
        ArgExclusive const *const group = (ArgExclusive*) *al_void_at(&self->exclusives, e);

        USize count      = 0;
        Arg const *first = nullptr;
        Arg const *last  = nullptr;

        for (USize i = 0; i < self->args_size; i += 1) {
            Arg const *const arg = self->args[i];

            if (arg->exclusive != group || !arg->is_set) {
                continue;
            }

            count += 1;

            if (memory_empty(first)) {
                first = arg;
            }
            else {
                last = arg;
            }
        }

        if (count > 1) {
            return _argparse_error(self, ARGPARSE_ERROR_MUTUALLY_EXCLUSIVE, "arguments '%s' and '%s' are mutually exclusive", _argparse_display_name(first), _argparse_display_name(last));
        }

        if (group->required && count == 0) {
            char members[_ARGPARSE_HELP_SIZE] = DEFAULT_INITIALIZATION;
            bool first_member                 = true;

            for (USize i = 0; i < self->args_size; i += 1) {
                Arg const *const arg = self->args[i];

                if (arg->exclusive != group) {
                    continue;
                }

                USize const length = char_length(members);

                char_format(members + length, sizeof(members) - length, "%s%s", first_member ? "" : " | ", _argparse_display_name(arg));

                first_member = false;
            }

            return _argparse_error(self, ARGPARSE_ERROR_MISSING_REQUIRED, "one of these arguments is required: %s", members);
        }
    }

    return ARGPARSE_OK;
}

/*==============================================================================
 * MARK: - API
 *============================================================================*/

bool arg_is_set(Arg const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    bool const value = self->is_set;

    trace_log_pop();

    return value;
}

ArgSource arg_source(Arg const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    ArgSource const value = (ArgSource) self->source;

    trace_log_pop();

    return value;
}

#ifdef ARENA_IMPLEMENTATION
String argparse_alloc_get_string(ArgParser const *const self, char const *const name, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_STRING);

    char const *const raw = arg->value.as_raw;
    String value          = string_alloc_init_1(allocator);

    if (!memory_empty(raw) && raw[0] != '\0') {
        string_add_last_1(&value, (char*) raw);
    }

    trace_log_pop();

    return value;
}

ArgParser* argparse_alloc_new(char const *const prog, char const *const description, Arena *const allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    ArgParser *const self = _argparse_new(prog, description, allocator);

    trace_log_pop();

    return self;
}
#endif // ARENA_IMPLEMENTATION

Arg* argparse_append(ArgParser *const self, char const *const name_short, char const *const name_long, ArgType const type, char const *const help) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "append bool", type == ARG_BOOL);

    Arg *const arg = _argparse_add(self, name_short, name_long, nullptr, type, _ARG_KIND_APPEND, help);

    trace_log_pop();

    return arg;
}

Arg* argparse_count(ArgParser *const self, char const *const name_short, char const *const name_long, char const *const help) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    Arg *const arg = _argparse_add(self, name_short, name_long, nullptr, ARG_NUMBER_U, _ARG_KIND_COUNT, help);

    trace_log_pop();

    return arg;
}

void argparse_delete(ArgParser **const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "*self", (void*) *self);

    _argparse_free(*self);

#ifdef MEMORY_NON_DANGLING_POINTER
    *self = nullptr;
#endif // MEMORY_NON_DANGLING_POINTER

    trace_log_pop();
}

I32 argparse_dispatch(ArgParser const *const self, void *const context) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    ArgParser *handler_node = nullptr;

    for (ArgParser const *node = self; !memory_empty(node->chosen); node = node->chosen) {
        if (node->chosen->handler != nullptr) {
            handler_node = node->chosen;
        }
    }

    I32 result = 0;

    if (!memory_empty(handler_node)) {
        result = handler_node->handler(handler_node, context);
    }

    trace_log_pop();

    return result;
}

char* argparse_error_message(ArgParser const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    char const *const value = self->error_message;

    trace_log_pop();

    return (char*) value;
}

ArgExclusive* argparse_exclusive_add(ArgParser *const self, bool const required) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    ArgExclusive *const group = (ArgExclusive*) _argparse_borrow(self, sizeof(ArgExclusive));

    group->required = required;

    al_void_add_last(&self->exclusives, group);

    trace_log_pop();

    return group;
}

I32 argparse_exit_code(ArgParseResult const result) {
    switch (result) {
        case ARGPARSE_OK:           { return 0; }
        case ARGPARSE_EXIT_HELP:    { return 0; }
        case ARGPARSE_EXIT_VERSION: { return 0; }
        default:                    { return 2; }
    }
}

Arg* argparse_flag(ArgParser *const self, char const *const name_short, char const *const name_long, char const *const help) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    Arg *const arg = _argparse_add(self, name_short, name_long, nullptr, ARG_BOOL, _ARG_KIND_FLAG, help);

    trace_log_pop();

    return arg;
}

bool argparse_get_bool(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_BOOL);

    bool const value = arg->value.as_bool;

    trace_log_pop();

    return value;
}

AL_F64* argparse_get_list_number_f(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_NUMBER_F);

    AL_F64 *const value = (AL_F64*) arg->list;

    trace_log_pop();

    return value;
}

AL_I64* argparse_get_list_number_i(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_NUMBER_I);

    AL_I64 *const value = (AL_I64*) arg->list;

    trace_log_pop();

    return value;
}

AL_U64* argparse_get_list_number_u(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_NUMBER_U);

    AL_U64 *const value = (AL_U64*) arg->list;

    trace_log_pop();

    return value;
}

AL_Str* argparse_get_list_str(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_STRING);

    AL_Str *const value = (AL_Str*) arg->list;

    trace_log_pop();

    return value;
}

FSize argparse_get_number_f(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_NUMBER_F);

    FSize const value = arg->value.as_f;

    trace_log_pop();

    return value;
}

ISize argparse_get_number_i(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_NUMBER_I);

    ISize const value = arg->value.as_i;

    trace_log_pop();

    return value;
}

USize argparse_get_number_u(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_NUMBER_U);

    USize const value = arg->value.as_u;

    trace_log_pop();

    return value;
}

char* argparse_get_raw(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_STRING);

    char const *const value = arg->value.as_raw;

    trace_log_pop();

    return (char*) value;
}

Str argparse_get_str(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_STRING);

    char const *const raw = arg->value.as_raw;
    Str const value       = (memory_empty(raw) || raw[0] == '\0') ? str_init_1() : str_init_3((char*) raw, char_length(raw));

    trace_log_pop();

    return value;
}

String argparse_get_string(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg->type != ARG_STRING);

    char const *const raw = arg->value.as_raw;
    String value          = string_init_1();

    if (!memory_empty(raw) && raw[0] != '\0') {
        string_add_last_1(&value, (char*) raw);
    }

    trace_log_pop();

    return value;
}

ArgGroup* argparse_group_add(ArgParser *const self, char const *const title, char const *const description) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "title", (void*) title);

    ArgGroup *const group = (ArgGroup*) _argparse_borrow(self, sizeof(ArgGroup));

    group->title       = title;
    group->description = description;

    al_void_add_last(&self->groups, group);

    trace_log_pop();

    return group;
}

ArgParser* argparse_new(char const *const prog, char const *const description) {
    trace_log_push(LOG_METADATA);

#ifdef ARENA_IMPLEMENTATION
    ArgParser *const self = _argparse_new(prog, description, nullptr);
#else
    ArgParser *const self = _argparse_new(prog, description);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return self;
}

Arg* argparse_option(ArgParser *const self, char const *const name_short, char const *const name_long, ArgType const type, char const *const help) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    Arg *const arg = _argparse_add(self, name_short, name_long, nullptr, type, _ARG_KIND_OPTION, help);

    trace_log_pop();

    return arg;
}

ArgParseResult argparse_parse(ArgParser *const self, I32 const argc, char **const argv) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "argv", (void*) argv);

    self->error_message[0] = '\0';

    if (memory_empty(self->prog)) {
        self->prog = (argc > 0) ? file_basename_1(argv[0]) : "program";
    }

    USize const capacity      = (argc > 0) ? (USize) argc : 1;
    char const **const tokens = (char const**) _argparse_borrow(self, sizeof(char const*) * capacity);

    USize positional_count = 0;
    bool only_positional   = false;
    ArgParseResult result  = ARGPARSE_OK;

    for (I32 i = 1; i < argc; i += 1) {
        char const *const token = argv[i];

        if (!only_positional && char_equal_1(token, "--")) {
            only_positional = true;

            continue;
        }

        if (only_positional || !_argparse_is_option_token(token)) {
            if (self->subparsers_size > 0) {
                bool ambiguous = false;
                ArgParser *const child = _argparse_find_subparser(self, token, &ambiguous);

                if (ambiguous) {
                    char candidates[_ARGPARSE_HELP_SIZE] = DEFAULT_INITIALIZATION;
                    bool first = true;
                    USize const command_size = char_length(token);

                    for (USize s = 0; s < self->subparsers_size; s += 1) {
                        ArgParser const *const candidate = self->subparsers[s];

                        if (char_length(candidate->name) <= command_size || !char_compare_equal_2(candidate->name, command_size, token, command_size)) {
                            continue;
                        }

                        USize const length = char_length(candidates);

                        char_format(candidates + length, sizeof(candidates) - length, "%s%s", first ? "" : ", ", candidate->name);

                        first = false;
                    }

                    result = _argparse_error(self, ARGPARSE_ERROR_AMBIGUOUS_OPTION, "ambiguous command '%s' matches %s", token, candidates);

                    break;
                }

                if (memory_empty(child)) {
                    result = _argparse_error(self, ARGPARSE_ERROR_INVALID_CHOICE, "unknown command '%s'", token);

                    break;
                }

                self->chosen = child;
                result       = argparse_parse(child, argc - i, argv + i);

                if (result != ARGPARSE_OK && result != ARGPARSE_EXIT_HELP) {
                    char_copy_truncate(self->error_message, ARGPARSE_ERROR_MESSAGE_SIZE, child->error_message);
                }

                break;
            }

            tokens[positional_count] = token;
            positional_count += 1;

            continue;
        }

        if (self->add_help && (char_equal_1(token, "-h") || char_equal_1(token, "--help"))) {
            argparse_print_help(self, stdout);

            result = ARGPARSE_EXIT_HELP;

            break;
        }

        if (!memory_empty(self->version) && char_equal_1(token, "--version")) {
            fprintf(stdout, "%s\n", self->version);

            result = ARGPARSE_EXIT_VERSION;

            break;
        }

        result = (token[1] == '-')
            ? _argparse_parse_long(self, token, argv, argc, &i)
            : _argparse_parse_short(self, token, argv, argc, &i);

        if (result != ARGPARSE_OK) {
            break;
        }
    }

    if (result == ARGPARSE_OK && memory_empty(self->chosen)) {
        result = _argparse_match_positionals(self, tokens, positional_count);
    }

    _argparse_release(self, tokens);

    if (result == ARGPARSE_OK) {
        result = _argparse_resolve(self);
    }

    if (result == ARGPARSE_OK) {
        result = _argparse_check_exclusives(self);
    }

    if (result == ARGPARSE_OK && self->subcommand_required && memory_empty(self->chosen) && self->subparsers_size > 0) {
        result = _argparse_error(self, ARGPARSE_ERROR_MISSING_REQUIRED, "a command is required");
    }

    trace_log_pop();

    return result;
}

Arg* argparse_positional(ArgParser *const self, char const *const name, ArgType const type, char const *const help) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);
    error_check_wrong_value(LOG_METADATA, "positional on a parser with subcommands", self->subparsers_size > 0);

    Arg *const arg = _argparse_add(self, nullptr, nullptr, name, type, _ARG_KIND_POSITIONAL, help);

    trace_log_pop();

    return arg;
}

void argparse_print_help(ArgParser const *const self, FILE *const stream) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "stream", (void*) stream);

    argparse_print_usage(self, stream);

    if (!memory_empty(self->description)) {
        fprintf(stream, "\n%s\n", self->description);
    }

    USize const width = _argparse_terminal_width(stream);
    USize column      = char_length("-h, --help") + 2;

    for (USize i = 0; i < self->args_size; i += 1) {
        char invocation[_ARGPARSE_INVOCATION_SIZE] = DEFAULT_INITIALIZATION;

        _argparse_format_invocation(self->args[i], invocation, sizeof(invocation));

        USize const length = char_length(invocation) + 2;

        if (length > column) {
            column = length;
        }
    }

    column += 2;

    if (column > _ARGPARSE_HELP_COLUMN_MAX || column > width / 2) {
        column = _ARGPARSE_HELP_COLUMN_MAX;
    }

    if (_argparse_positional_count(self) > 0) {
        fprintf(stream, "\npositional arguments:\n");

        for (USize i = 0; i < self->args_size; i += 1) {
            Arg const *const arg = self->args[i];

            if (arg->kind != _ARG_KIND_POSITIONAL) {
                continue;
            }

            char invocation[_ARGPARSE_INVOCATION_SIZE] = DEFAULT_INITIALIZATION;
            char help[_ARGPARSE_HELP_SIZE] = DEFAULT_INITIALIZATION;

            _argparse_format_invocation(arg, invocation, sizeof(invocation));
            _argparse_compose_help(arg, help, sizeof(help));
            _argparse_print_entry(stream, invocation, help, column, width);
        }
    }

    fprintf(stream, "\noptions:\n");

    if (self->add_help) {
        _argparse_print_entry(stream, "-h, --help", "show this help message and exit", column, width);
    }

    if (!memory_empty(self->version)) {
        _argparse_print_entry(stream, "--version", "show version and exit", column, width);
    }

    for (USize i = 0; i < self->args_size; i += 1) {
        Arg const *const arg = self->args[i];

        if (arg->kind == _ARG_KIND_POSITIONAL || !memory_empty(arg->group)) {
            continue;
        }

        char invocation[_ARGPARSE_INVOCATION_SIZE] = DEFAULT_INITIALIZATION;
        char help[_ARGPARSE_HELP_SIZE] = DEFAULT_INITIALIZATION;

        _argparse_format_invocation(arg, invocation, sizeof(invocation));
        _argparse_compose_help(arg, help, sizeof(help));
        _argparse_print_entry(stream, invocation, help, column, width);
    }

    for (USize g = 0; g < al_void_get_size(&self->groups); g += 1) {
        ArgGroup const *const group = (ArgGroup*) *al_void_at(&self->groups, g);

        fprintf(stream, "\n%s:\n", group->title);

        if (!memory_empty(group->description)) {
            fprintf(stream, "%s\n", group->description);
        }

        for (USize i = 0; i < self->args_size; i += 1) {
            Arg const *const arg = self->args[i];

            if (arg->group != group) {
                continue;
            }

            char invocation[_ARGPARSE_INVOCATION_SIZE] = DEFAULT_INITIALIZATION;
            char help[_ARGPARSE_HELP_SIZE] = DEFAULT_INITIALIZATION;

            _argparse_format_invocation(arg, invocation, sizeof(invocation));
            _argparse_compose_help(arg, help, sizeof(help));
            _argparse_print_entry(stream, invocation, help, column, width);
        }
    }

    if (self->subparsers_size > 0) {
        fprintf(stream, "\ncommands:\n");

        for (USize i = 0; i < self->subparsers_size; i += 1) {
            ArgParser const *const sub = self->subparsers[i];

            _argparse_print_entry(stream, sub->name, sub->description, column, width);
        }
    }

    if (!memory_empty(self->epilog)) {
        fprintf(stream, "\n%s\n", self->epilog);
    }

    trace_log_pop();
}

void argparse_print_usage(ArgParser const *const self, FILE *const stream) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "stream", (void*) stream);

    if (!memory_empty(self->usage)) {
        fprintf(stream, "usage: %s\n", self->usage);

        trace_log_pop();

        return;
    }

    char prog[_ARGPARSE_HELP_SIZE] = DEFAULT_INITIALIZATION;

    _argparse_prog_path(self, prog, sizeof(prog));

    fprintf(stream, "usage: %s", prog);

    if (self->add_help) {
        fprintf(stream, " [-h]");
    }

    for (USize e = 0; e < al_void_get_size(&self->exclusives); e += 1) {
        ArgExclusive const *const group = (ArgExclusive*) *al_void_at(&self->exclusives, e);
        bool first                      = true;

        fprintf(stream, " %s", group->required ? "(" : "[");

        for (USize i = 0; i < self->args_size; i += 1) {
            Arg const *const arg = self->args[i];

            if (arg->exclusive != group) {
                continue;
            }

            char token[_ARGPARSE_INVOCATION_SIZE] = DEFAULT_INITIALIZATION;

            _argparse_usage_option(arg, token, sizeof(token));

            fprintf(stream, "%s%s", first ? "" : " | ", token);

            first = false;
        }

        fprintf(stream, "%s", group->required ? ")" : "]");
    }

    for (USize i = 0; i < self->args_size; i += 1) {
        Arg const *const arg = self->args[i];

        if (arg->kind == _ARG_KIND_POSITIONAL || !memory_empty(arg->exclusive)) {
            continue;
        }

        char token[_ARGPARSE_INVOCATION_SIZE] = DEFAULT_INITIALIZATION;

        _argparse_usage_option(arg, token, sizeof(token));

        if (arg->required) {
            fprintf(stream, " %s", token);
        }
        else {
            fprintf(stream, " [%s]", token);
        }
    }

    for (USize i = 0; i < self->args_size; i += 1) {
        Arg const *const arg = self->args[i];

        if (arg->kind != _ARG_KIND_POSITIONAL) {
            continue;
        }

        char token[_ARGPARSE_INVOCATION_SIZE] = DEFAULT_INITIALIZATION;

        _argparse_usage_positional(arg, token, sizeof(token));

        fprintf(stream, " %s", token);
    }

    if (self->subparsers_size > 0) {
        fprintf(stream, " <command>");
    }

    fprintf(stream, "\n");

    trace_log_pop();
}

void argparse_set_add_help(ArgParser *const self, bool const add_help) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->add_help = add_help;

    trace_log_pop();
}

void argparse_set_allow_abbrev(ArgParser *const self, bool const allow_abbrev) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->allow_abbrev = allow_abbrev;

    trace_log_pop();
}

void argparse_set_choices(Arg *const self, char const *const *const choices) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "choices", (void*) choices);

    self->choices = choices;

    trace_log_pop();
}

void argparse_set_color(ArgParser *const self, bool const color) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->color = color;

    trace_log_pop();
}

void argparse_set_default_bool(Arg *const self, bool const value) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "type", self->type != ARG_BOOL);

    self->value.as_bool = value;
    self->has_default   = true;

    trace_log_pop();
}

void argparse_set_default_number_f(Arg *const self, FSize const value) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "type", self->type != ARG_NUMBER_F);

    self->value.as_f  = value;
    self->has_default = true;

    trace_log_pop();
}

void argparse_set_default_number_i(Arg *const self, ISize const value) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "type", self->type != ARG_NUMBER_I);

    self->value.as_i  = value;
    self->has_default = true;

    trace_log_pop();
}

void argparse_set_default_number_u(Arg *const self, USize const value) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "type", self->type != ARG_NUMBER_U);

    self->value.as_u  = value;
    self->has_default = true;

    trace_log_pop();
}

void argparse_set_default_raw(Arg *const self, char const *const value) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "type", self->type != ARG_STRING);

    self->value.as_raw = value;
    self->has_default  = true;

    trace_log_pop();
}

void argparse_set_env(Arg *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    self->env = name;

    trace_log_pop();
}

void argparse_set_epilog(ArgParser *const self, char const *const epilog) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->epilog = epilog;

    trace_log_pop();
}

void argparse_set_exclusive(Arg *const self, ArgExclusive *const group) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "group", (void*) group);
    error_check_wrong_value(LOG_METADATA, "exclusive positional", self->kind == _ARG_KIND_POSITIONAL);

    self->exclusive = group;

    trace_log_pop();
}

void argparse_set_group(Arg *const self, ArgGroup *const group) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "group", (void*) group);

    self->group = group;

    trace_log_pop();
}

void argparse_set_metavar(Arg *const self, char const *const metavar) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "metavar", (void*) metavar);

    self->metavar = metavar;

    trace_log_pop();
}

void argparse_set_nargs(Arg *const self, U32 const count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "nargs on flag/count/bool", self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL);

    self->nargs_min = count;
    self->nargs_max = count;

    trace_log_pop();
}

void argparse_set_nargs_any(Arg *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "nargs on flag/count/bool", self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL);

    self->nargs_min = 0;
    self->nargs_max = ARGPARSE_NARGS_UNBOUNDED;

    trace_log_pop();
}

void argparse_set_nargs_maybe(Arg *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "nargs on flag/count/bool", self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL);

    self->nargs_min = 0;
    self->nargs_max = 1;

    trace_log_pop();
}

void argparse_set_nargs_more(Arg *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "nargs on flag/count/bool", self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL);

    self->nargs_min = 1;
    self->nargs_max = ARGPARSE_NARGS_UNBOUNDED;

    trace_log_pop();
}

void argparse_set_nargs_range(Arg *const self, U32 const min, U32 const max) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "nargs on flag/count/bool", self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL);
    error_check_wrong_value(LOG_METADATA, "min > max", min > max);

    self->nargs_min = min;
    self->nargs_max = max;

    trace_log_pop();
}

void argparse_set_range_f(Arg *const self, FSize const min, FSize const max) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "type", self->type != ARG_NUMBER_F);
    error_check_wrong_value(LOG_METADATA, "min > max", min > max);

    self->has_range = true;
    self->range_min = (F64) min;
    self->range_max = (F64) max;

    trace_log_pop();
}

void argparse_set_range_i(Arg *const self, ISize const min, ISize const max) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "type", self->type != ARG_NUMBER_I);
    error_check_wrong_value(LOG_METADATA, "min > max", min > max);

    self->has_range = true;
    self->range_min = (F64) min;
    self->range_max = (F64) max;

    trace_log_pop();
}

void argparse_set_range_u(Arg *const self, USize const min, USize const max) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_wrong_value(LOG_METADATA, "type", self->type != ARG_NUMBER_U);
    error_check_wrong_value(LOG_METADATA, "min > max", min > max);

    self->has_range = true;
    self->range_min = (F64) min;
    self->range_max = (F64) max;

    trace_log_pop();
}

void argparse_set_required(Arg *const self, bool const required) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->required = required;

    trace_log_pop();
}

void argparse_set_subcommand_required(ArgParser *const self, bool const required) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    self->subcommand_required = required;

    trace_log_pop();
}

void argparse_set_usage(ArgParser *const self, char const *const usage) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "usage", (void*) usage);

    self->usage = usage;

    trace_log_pop();
}

void argparse_set_validator(Arg *const self, FpArgValidate const validate, void *const user) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "validate", (void*) validate);

    self->validate      = validate;
    self->validate_user = user;

    trace_log_pop();
}

char* argparse_subcommand(ArgParser const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    char const *const value = memory_empty(self->chosen) ? nullptr : self->chosen->name;

    trace_log_pop();

    return (char*) value;
}

ArgParser* argparse_subparser_add(ArgParser *const self, char const *const name, char const *const help) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);
    error_check_wrong_value(LOG_METADATA, "subcommand on a parser with positionals", _argparse_positional_count(self) > 0);

    _argparse_grow_subparsers(self);

#ifdef ARENA_IMPLEMENTATION
    ArgParser *const child = _argparse_new(name, help, self->allocator);
#else
    ArgParser *const child = _argparse_new(name, help);
#endif // ARENA_IMPLEMENTATION

    child->name   = name;
    child->parent = self;

    self->subparsers[self->subparsers_size] = child;
    self->subparsers_size += 1;

    trace_log_pop();

    return child;
}

void argparse_subparser_set_handler(ArgParser *const self, FpArgHandler const handler) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "handler", (void*) handler);

    self->handler = handler;

    trace_log_pop();
}

void argparse_version(ArgParser *const self, char const *const version) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "version", (void*) version);

    self->version = version;

    trace_log_pop();
}
