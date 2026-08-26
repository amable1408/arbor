#include <argparse/argparse.h>

/*==============================================================================
 * MARK: - Private
 *============================================================================*/

#define _ARGPARSE_ARITY_SHOWN_MAX 8
#define _ARGPARSE_HELP_COLUMN_MAX 28
#define _ARGPARSE_HELP_SIZE 256
#define _ARGPARSE_INVOCATION_SIZE 160
#define _ARGPARSE_METAVAR_SIZE 64

/* Named rather than anonymous: it is stored in Arg.kind and compared in a dozen
 * places, so a name is what lets a reader grep for the type rather than the values. */
typedef enum _ArgKind : U32 {
    _ARG_KIND_OPTION,
    _ARG_KIND_FLAG,
    _ARG_KIND_COUNT,
    _ARG_KIND_APPEND,
    _ARG_KIND_POSITIONAL
} _ArgKind;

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

/* Python's conditional rule, not an unconditional one: the negative-number carve-out is
 * skipped entirely once the parser has a short option that itself looks like a negative
 * number. Before this, `-1`/`-0` were unreachable as option spellings by construction -
 * vestigo shipped two inline apologies for it - and the fix is opt-in: a parser with no
 * digit shorts lexes exactly as before. */
static bool _argparse_is_option_token(ArgParser const *const self, char const *const token) {
    if (token[0] != '-' || token[1] == '\0') {
        return false;
    }

    return self->has_negative_number_shorts || !_argparse_looks_like_negative_number(token);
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

        /* If the list filled the buffer there is no room for the brace, and appending
         * silently produced `{tree,markdow` - an unterminated set that reads as a
         * value. Back up far enough to close it honestly instead. */
        if (length + 2 >= size) {
            USize const cut = size > 5 ? size - 5 : 0;

            buffer[cut] = '\0';

            char_format(buffer + cut, size - cut, "...}");
        }
        else {
            char_format(buffer + length, size - length, "}");
        }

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

/* The metavar plus the arity it actually consumes. _argparse_usage_positional has always
 * rendered all four shapes; options rendered a single metavar no matter what nargs said, so
 * `--files FILES` was shown for an argument that takes any number of them and `--pair PAIR`
 * for one that requires exactly two. The help was describing a feature this module has. */
static void _argparse_metavar_arity(Arg const *const arg, char *const buffer, USize const size) {
    char metavar[_ARGPARSE_METAVAR_SIZE] = DEFAULT_INITIALIZATION;

    _argparse_metavar(arg, metavar, sizeof(metavar));

    if (arg->nargs_max == ARGPARSE_NARGS_UNBOUNDED) {
        if (arg->nargs_min == 0) {
            char_format(buffer, size, "[%s ...]", metavar);
        }
        else {
            char_format(buffer, size, "%s [%s ...]", metavar, metavar);
        }

        return;
    }

    if (arg->nargs_max > 1) {
        /* Clamped: a caller may spell "effectively unlimited" as a huge fixed maximum, and
         * enumerating four billion slots would hang --help rather than describe it. Past the
         * clamp the shape is reported instead of spelled out. */
        U32 const shown = arg->nargs_max > _ARGPARSE_ARITY_SHOWN_MAX ? _ARGPARSE_ARITY_SHOWN_MAX : arg->nargs_max;

        char_copy_truncate(buffer, size, metavar);

        /* A fixed count reads as that many slots, the way Python spells it: two values
         * means "PAIR PAIR", not a bracketed repetition that suggests it is optional. */
        for (U32 i = 1; i < shown; i += 1) {
            USize const length = char_length(buffer);

            char_format(buffer + length, size - length, " %s", metavar);
        }

        if (shown < arg->nargs_max) {
            USize const length = char_length(buffer);

            char_format(buffer + length, size - length, " ...");
        }

        return;
    }

    char_copy_truncate(buffer, size, metavar);
}

static void _argparse_format_invocation(Arg const *const arg, char *const buffer, USize const size) {
    if (arg->kind == _ARG_KIND_POSITIONAL) {
        char_copy_truncate(buffer, size, arg->dest);

        return;
    }

    bool const has_value = arg->kind == _ARG_KIND_OPTION || arg->kind == _ARG_KIND_APPEND;

    char metavar[_ARGPARSE_METAVAR_SIZE] = DEFAULT_INITIALIZATION;

    if (has_value) {
        _argparse_metavar_arity(arg, metavar, sizeof(metavar));
    }

    /* An undiscoverable spelling is barely a feature, so a negatable flag lists both
     * forms wherever it lists its name. */
    if (!memory_empty(arg->name_negative)) {
        if (!memory_empty(arg->name_short)) {
            char_format(buffer, size, "%s, %s / %s", arg->name_short, arg->name_long, arg->name_negative);
        }
        else {
            char_format(buffer, size, "%s / %s", arg->name_long, arg->name_negative);
        }

        return;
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

/* The colour flag was stored and never read. It is honoured here, on the one string
 * every help and usage path emits, and only when the destination is really a terminal -
 * a redirected help text must stay plain, or every consumer's `tool --help > file`
 * grows escape sequences. */
static char const* _argparse_usage_prefix(ArgParser const *const self, FILE *const stream) {
    /* NO_COLOR (https://no-color.org) is honoured by the tools these consumers are modelled
     * on, so a user who sets it once expects it to hold here too. Per the spec it is the
     * variable's PRESENCE with a non-empty value that suppresses colour - an empty
     * NO_COLOR does not. */
    char const *const no_color = getenv("NO_COLOR");

    if (!memory_empty(no_color) && no_color[0] != '\0') {
        return "usage: ";
    }

    if (self->color && console_is_terminal(stream)) {
        return CONSOLE_COLOR_BRIGHT_WHITE "usage: " CONSOLE_FORMAT_RESET;
    }

    return "usage: ";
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

        _argparse_metavar_arity(arg, metavar, sizeof(metavar));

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

/* One invocation site, called at one of two points depending on who owns conversion. A
 * CONVERTER has to run before the range check, because the range now reads the staged value
 * and a converter is what puts it there; a normalising validator runs after, so a value
 * outside the range is rejected as out-of-range rather than by whatever the validator would
 * have said about it. */
static ArgParseResult _argparse_run_validator(ArgParser *const self, Arg *const arg, char const *const value, ArgValue *const staged) {
    if (arg->validate == nullptr) {
        return ARGPARSE_OK;
    }

    char const *message = nullptr;

    /* `staged` is how a callback CONVERTS as well as rejects: it writes the parsed
     * representation there and argparse commits it if every constraint passes. It is
     * nullptr on the append path, where the value goes into a list rather than into the
     * scalar - a callback that writes must tolerate that. Converters are refused on list
     * arguments, so only a normalising validator can ever see the null. */
    if (arg->validate(arg, value, arg->validate_user, staged, &message)) {
        return ARGPARSE_OK;
    }

    /* The custom branch composes the SAME context the default branch has always had -
     * offending token and display name - with the callback's text demoted from the whole
     * message to the hint. Before this, a callback either duplicated the flag's name by
     * hand (all four vestigo complaints did, with names that drift on rename) or the user
     * never saw what they typed. */
    /* %.96s, not %s: the token is ARGV and the message buffer is 256 bytes, so an
     * unbounded echo of a long token truncated away the flag name and the hint - the exact
     * context this composition exists to add. 96 bytes of token is plenty to recognise;
     * the name and hint always survive. */
    if (!memory_empty(message)) {
        return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid value '%.96s' for '%s': %s", value, _argparse_display_name(arg), message);
    }

    return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid value '%.96s' for '%s'", value, _argparse_display_name(arg));
}

static ArgParseResult _argparse_check_constraints(ArgParser *const self, Arg *const arg, char const *const value, ArgValue *const staged) {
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

    if (arg->validate_converts) {
        /* The setters refuse this combination from both directions now, so reaching here
         * with nothing to write to means an Arg was mutated some other way. Refusing beats
         * handing the callback a null it was promised it would never see. */
        if (staged == nullptr) {
            return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "'%s' has a converter but collects multiple values", _argparse_display_name(arg));
        }

        ArgParseResult const converted = _argparse_run_validator(self, arg, value, staged);

        if (converted != ARGPARSE_OK) {
            return converted;
        }
    }

    if (arg->has_range) {
        /* Compared in the ARGUMENT'S type, not through F64. Routing an integer bound
         * through a double meant that above 2^53 the comparison was against a rounded
         * value - and the old guard only tested the range when the token parsed as a
         * float, so anything else skipped the check and happened to fail conversion
         * later instead. Right by accident is not right.
         *
         * Read from `staged` when there is one, rather than re-parsing the token. On the
         * scalar path that is exactly equivalent - _argparse_convert returns early on a
         * parse failure, so staged already holds the converted value - and it drops a
         * redundant second parse. It is also what makes a range meaningful for a
         * CONVERTER: "8K" does not parse as a number, so a re-parsing check would find
         * nothing to compare and silently accept an out-of-range value. Only the
         * list-collection path, which stages nothing, still parses here. */
        bool out_of_range = false;

        switch (arg->type) {
            case ARG_NUMBER_I: {
                ISize number = 0;

                if (staged != nullptr) {
                    out_of_range = staged->as_i < arg->range_min.as_i || staged->as_i > arg->range_max.as_i;
                }
                else {
                    out_of_range = char_try_to_number_i(value, &number) && (number < arg->range_min.as_i || number > arg->range_max.as_i);
                }

                break;
            }
            case ARG_NUMBER_U: {
                USize number = 0;

                if (staged != nullptr) {
                    out_of_range = staged->as_u < arg->range_min.as_u || staged->as_u > arg->range_max.as_u;
                }
                else {
                    out_of_range = char_try_to_number_u(value, &number) && (number < arg->range_min.as_u || number > arg->range_max.as_u);
                }

                break;
            }
            case ARG_NUMBER_F: {
                FSize number = 0.0;

                if (staged != nullptr) {
                    out_of_range = staged->as_f < arg->range_min.as_f || staged->as_f > arg->range_max.as_f;
                }
                else {
                    out_of_range = char_try_to_number_f(value, &number) && (number < arg->range_min.as_f || number > arg->range_max.as_f);
                }

                break;
            }
            default: {
                /* A range on a string or bool is meaningless; the setters refuse it. */
                break;
            }
        }

        if (out_of_range) {
            return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "value '%s' out of range for '%s'", value, _argparse_display_name(arg));
        }
    }

    if (!arg->validate_converts) {
        return _argparse_run_validator(self, arg, value, staged);
    }

    return ARGPARSE_OK;
}

static ArgParseResult _argparse_convert(ArgParser *const self, Arg *const arg, char const *const value) {
    /* Staged, not written: the constraint check below can REJECT this value, and
     * writing straight into arg->value meant a rejected value had already overwritten
     * the default - so the post-failure state told the caller something untrue. The
     * check is left AFTER the parse deliberately: moving it earlier would change which
     * error wins for a value that is both unparseable and out of choices. */
    ArgValue staged = arg->value;

    /* A converter OWNS the parse, so the built-in switch is skipped entirely and `staged`
     * is left for the callback to write. Its refusal message is its own, which is why
     * `--min-size 1Z` reads as a size error rather than "invalid unsigned integer". */
    if (arg->validate_converts) {
        /* Pre-staged for the string case so a converter used purely to REJECT (a custom
         * message, no conversion) still leaves the token behind. Without this, returning
         * true without writing committed the default - nullptr when none was set - while
         * is_set became true, so a getter answered nothing for an option the user
         * demonstrably passed. */
        if (arg->type == ARG_STRING) {
            staged.as_raw = value;
        }

        ArgParseResult const converted = _argparse_check_constraints(self, arg, value, &staged);

        if (converted != ARGPARSE_OK) {
            return converted;
        }

        arg->value  = staged;
        arg->is_set = true;

        return ARGPARSE_OK;
    }

    switch (arg->type) {
        case ARG_STRING: {
            staged.as_raw = value;

            break;
        }
        case ARG_NUMBER_I: {
            ISize number = 0;

            if (!char_try_to_number_i(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid integer '%s' for '%s'", value, _argparse_display_name(arg));
            }

            staged.as_i = number;

            break;
        }
        case ARG_NUMBER_U: {
            USize number = 0;

            if (!char_try_to_number_u(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid unsigned integer '%s' for '%s'", value, _argparse_display_name(arg));
            }

            staged.as_u = number;

            break;
        }
        case ARG_NUMBER_F: {
            FSize number = 0.0;

            if (!char_try_to_number_f(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid number '%s' for '%s'", value, _argparse_display_name(arg));
            }

            staged.as_f = number;

            break;
        }
        case ARG_BOOL: {
            bool parsed = false;

            if (!char_try_to_bool(value, &parsed)) {
                /* Naming the accepted literals: "invalid boolean 'yes'" left the user
                 * to guess whether the problem was the spelling, the case, or the type. */
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid boolean '%s' for '%s' - expected true/false, 1/0, yes/no or on/off", value, _argparse_display_name(arg));
            }

            staged.as_bool = parsed;

            break;
        }
    }

    ArgParseResult const check = _argparse_check_constraints(self, arg, value, &staged);

    if (check != ARGPARSE_OK) {
        return check;
    }

    /* Committed only now, so a refused value leaves the default intact - and a
     * validator that converted has had its result staged along the same path. */
    arg->value = staged;

    arg->is_set = true;

    return ARGPARSE_OK;
}

static ArgParseResult _argparse_append_value(ArgParser *const self, Arg *const arg, char const *const value) {
    /* No staged scalar on this path: the value is destined for a list. */
    ArgParseResult const check = _argparse_check_constraints(self, arg, value, nullptr);

    if (check != ARGPARSE_OK) {
        return check;
    }

    if (memory_empty(arg->list)) {
        /* Registration creates the list now; this remains only for an Arg that
         * predates that path, and still refuses rather than writing through null. */
        arg->list = _argparse_list_create(self, arg->type);

        /* al_*_alloc_new_1 answers null when the parser's arena refuses the borrow;
         * it used to write a struct through that null instead. Without this check
         * the al_*_add_last calls below would take a null list. */
        if (memory_empty(arg->list)) {
            return _argparse_error(self, ARGPARSE_ERROR_ALLOCATION, "could not allocate the value list for '%s'", _argparse_display_name(arg));
        }
    }

    switch (arg->type) {
        case ARG_STRING: {
            USize const size = char_length(value);
            Str element      = str_init_1();

            if (size > 0) {
                char *const copy = (char*) _argparse_borrow(self, size + CHAR_END_CHARACTER);

                /* Same refusable arena; char_copy_truncate would write through null. */
                if (memory_empty((void*) copy)) {
                    return _argparse_error(self, ARGPARSE_ERROR_ALLOCATION, "could not allocate the value for '%s'", _argparse_display_name(arg));
                }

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

            USize const collected_before = al_str_get_size((AL_Str*) arg->list);

            al_str_add_last((AL_Str*) arg->list, &element);

            /* add_last DECLINES rather than growing when the allocator refuses, and
             * said nothing about it - the value simply vanished while the parse went
             * on to report success. This function already returns ArgParseResult and
             * already raises ARGPARSE_ERROR_ALLOCATION a few lines above, so honesty
             * costs three lines. */
            if (al_str_get_size((AL_Str*) arg->list) == collected_before) {
                return _argparse_error(self, ARGPARSE_ERROR_ALLOCATION, "could not collect the value for '%s'", _argparse_display_name(arg));
            }

            break;
        }
        case ARG_NUMBER_I: {
            ISize number = 0;

            if (!char_try_to_number_i(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid integer '%s' for '%s'", value, _argparse_display_name(arg));
            }

            USize const collected_before = al_i64_get_size((AL_I64*) arg->list);

            al_i64_add_last((AL_I64*) arg->list, (I64) number);

            /* add_last DECLINES rather than growing when the allocator refuses, and
             * said nothing about it - the value simply vanished while the parse went
             * on to report success. This function already returns ArgParseResult and
             * already raises ARGPARSE_ERROR_ALLOCATION a few lines above, so honesty
             * costs three lines. */
            if (al_i64_get_size((AL_I64*) arg->list) == collected_before) {
                return _argparse_error(self, ARGPARSE_ERROR_ALLOCATION, "could not collect the value for '%s'", _argparse_display_name(arg));
            }

            break;
        }
        case ARG_NUMBER_U: {
            USize number = 0;

            if (!char_try_to_number_u(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid unsigned integer '%s' for '%s'", value, _argparse_display_name(arg));
            }

            USize const collected_before = al_u64_get_size((AL_U64*) arg->list);

            al_u64_add_last((AL_U64*) arg->list, (U64) number);

            /* add_last DECLINES rather than growing when the allocator refuses, and
             * said nothing about it - the value simply vanished while the parse went
             * on to report success. This function already returns ArgParseResult and
             * already raises ARGPARSE_ERROR_ALLOCATION a few lines above, so honesty
             * costs three lines. */
            if (al_u64_get_size((AL_U64*) arg->list) == collected_before) {
                return _argparse_error(self, ARGPARSE_ERROR_ALLOCATION, "could not collect the value for '%s'", _argparse_display_name(arg));
            }

            break;
        }
        case ARG_NUMBER_F: {
            FSize number = 0.0;

            if (!char_try_to_number_f(value, &number)) {
                return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "invalid number '%s' for '%s'", value, _argparse_display_name(arg));
            }

            USize const collected_before = al_f64_get_size((AL_F64*) arg->list);

            al_f64_add_last((AL_F64*) arg->list, (F64) number);

            /* add_last DECLINES rather than growing when the allocator refuses, and
             * said nothing about it - the value simply vanished while the parse went
             * on to report success. This function already returns ArgParseResult and
             * already raises ARGPARSE_ERROR_ALLOCATION a few lines above, so honesty
             * costs three lines. */
            if (al_f64_get_size((AL_F64*) arg->list) == collected_before) {
                return _argparse_error(self, ARGPARSE_ERROR_ALLOCATION, "could not collect the value for '%s'", _argparse_display_name(arg));
            }

            break;
        }
        case ARG_BOOL: {
            /* A refusal, not an abort marker: error_check_wrong_value(..., true) reports
             * nothing without ERROR_CHECK_ENABLED, so the shipping build fell straight
             * through to `is_set = true; return ARGPARSE_OK` - claiming success for a value
             * it never collected anywhere. There is no bool list to collect into. */
            return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "'%s' is a flag and cannot collect values", _argparse_display_name(arg));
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
                if (*index + 1 < argc && !_argparse_is_option_token(self, argv[*index + 1])) {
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

    while (consumed < arg->nargs_max && *index + 1 < argc && !_argparse_is_option_token(self, argv[*index + 1])) {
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

            /* Unconditional: with the check compiled out, `flexible` was just
             * overwritten by the last variadic and the FIRST one silently received
             * zero tokens - with ARGPARSE_OK returned. A parser declared that way is
             * not a parser the caller can trust, so refuse the parse outright. */
            if (flexible != -1) {
                return _argparse_error(self, ARGPARSE_ERROR_UNEXPECTED_POSITIONAL, "more than one variadic positional is declared");
            }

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

    /* A REFUSED arena hands back null and the nine field stores below wrote
     * through it. This is the constructor every arena user calls first, so an
     * unguarded borrow here bypassed every other guard in the module. No
     * trace_log_push in this function, so there is nothing to pop. */
    if (memory_empty((void*) self)) {
        return nullptr;
    }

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

/* One implementation for both growable pointer arrays. They were the same twenty-four
 * lines over different member sets, which is how the refused-borrow guard came to be
 * written twice and could as easily have been written once and forgotten once. The
 * void** is a deliberate erasure: every caller stores object pointers, so the array
 * element size is uniform and only the member triple differs. */
/* `wanted` is the capacity the caller needs, not the count it holds: registration asks for
 * one more than it has, argparse_reserve asks for the whole figure. Phrasing the early-out
 * as "size < capacity" instead made reserve a silent no-op for any parser that had already
 * doubled once - which is every parser past its eighth argument, so the arena accumulation
 * reserve exists to avoid went right on happening. */
static void _argparse_grow_pointers(ArgParser *const self, void ***const array, USize const size, USize *const capacity, USize const wanted, USize const initial) {
    if (*capacity >= wanted) {
        return;
    }

    /* argparse_reserve passes `wanted` through from its caller, so this product is the one
     * place the figure is not derived from a capacity this module grew itself. A wrap here
     * would borrow zero bytes, pass the null guard, and publish an enormous capacity. */
    if (wanted > USIZE_MAX / sizeof(void*)) {
        return;
    }

    USize grown = (*capacity == 0) ? initial : *capacity * 2;

    if (grown < wanted) {
        grown = wanted;
    }

    /* The doubling has its own ceiling: `wanted` being in range does not bound `capacity * 2`.
     * Falling back to exactly what was asked for keeps the product in range while still
     * satisfying the caller. */
    if (grown > USIZE_MAX / sizeof(void*)) {
        grown = wanted;
    }

    void **const moved = (void**) _argparse_borrow(self, sizeof(void*) * grown);

    /* _argparse_borrow is a bare allocator_borrow: a REFUSED arena hands back null and
     * the copy loop wrote through it. Void return, so this degrades the way
     * al_*_reserve does - the capacity is left alone and the caller re-reads it. */
    if (memory_empty((void*) moved)) {
        return;
    }

    for (USize i = 0; i < size; i += 1) {
        moved[i] = (*array)[i];
    }

    if (!memory_empty((void*) *array)) {
        _argparse_release(self, *array);
    }

    *array    = moved;
    *capacity = grown;
}

/* Through a local void** rather than a cast of &self->args: writing an Arg** object through
 * a void** lvalue is a strict-aliasing violation, and the store the optimiser would be free
 * to reorder is the one that publishes the new array. */
static void _argparse_grow(ArgParser *const self) {
    void **array = (void**) self->args;

    _argparse_grow_pointers(self, &array, self->args_size, &self->args_capacity, self->args_size + 1, 8);

    self->args = (Arg**) array;
}

static void _argparse_grow_subparsers(ArgParser *const self) {
    void **array = (void**) self->subparsers;

    _argparse_grow_pointers(self, &array, self->subparsers_size, &self->subparsers_capacity, self->subparsers_size + 1, 4);

    self->subparsers = (ArgParser**) array;
}

static Arg* _argparse_add(ArgParser *const self,
    char const *const name_short, char const *const name_long, char const *const name_negative, char const *const name_pos, ArgType const type, U32 const kind, char const *const help) {
    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Above every use of the names, because _argparse_derive_dest below falls
     * through to _argparse_skip_dashes(name_short) and dereferences it - a guard
     * placed after that call can never run in the case it names. A plain refusal,
     * not an error_check: error_check_* compiles out entirely without
     * ERROR_CHECK_ENABLED, and build/linux/makefile does not define it, so a check
     * would guard nothing in exactly the build where it is reachable. The header
     * marks each name form "or nullptr" individually, which made an all-null call
     * documented-legal and fatal. */
    if (memory_empty((void*) name_short) && memory_empty((void*) name_long) && memory_empty((void*) name_pos)) {
        self->build_failed = true;

        return nullptr;
    }

    /* A malformed name is a GHOST: it registers, it never matches any token, and the getter
     * for it returns the empty value with no indication why - the same shape the duplicate
     * refusal below calls "worse than a refused one". These were error_check_wrong_value
     * alone, whose body vanishes without ERROR_CHECK_ENABLED, so in the build arbor and
     * vestigo actually ship the malformed name was simply accepted.
     *
     * The negative spelling is checked here too. Assigned after this function returned, it
     * passed through neither this gate nor the duplicate scan below. */
    bool malformed = false;

    if (!memory_empty(name_short) && (name_short[0] != '-' || name_short[1] == '\0' || name_short[1] == '-' || name_short[2] != '\0')) {
        malformed = true;
    }

    if (!memory_empty(name_long) && (name_long[0] != '-' || name_long[1] != '-' || name_long[2] == '\0')) {
        malformed = true;
    }

    if (!memory_empty(name_negative) && (name_negative[0] != '-' || name_negative[1] != '-' || name_negative[2] == '\0')) {
        malformed = true;
    }

    /* The pairwise scan below compares the incoming names against REGISTERED ones, so it
     * cannot see a flag whose own two spellings are identical - and with args_size 0 it does
     * not run at all. `--lines` as both forms registers cleanly and then resolves to the
     * negative every time, because _argparse_find_long tests that spelling first: the
     * positive becomes untypeable while looking perfectly registered, which is the same
     * ghost the cross-argument case is refused for. */
    if (!memory_empty(name_long) && !memory_empty(name_negative) && char_equal_1(name_long, name_negative)) {
        malformed = true;
    }

    error_check_wrong_value(LOG_METADATA, "malformed name", malformed);

    if (malformed) {
        self->build_failed = true;

        return nullptr;
    }

    /* Registering a digit short (`-1`, `-0`) flips the parser to Python's option-first
     * lexing for negative-shaped tokens - see has_negative_number_shorts in the header.
     * Set here, below the malformed-name refusal, and interlocked with the ones below it:
     * a registration those refuse sets build_failed, and argparse_parse bails on that flag
     * before lexing a single token - so a flipped mode on a refused registration can never
     * be observed. */
    if (!memory_empty(name_short) && _argparse_looks_like_negative_number(name_short)) {
        self->has_negative_number_shorts = true;
    }

    char const *const dest = _argparse_derive_dest(name_short, name_long, name_pos);
    bool duplicate         = false;
    bool duplicate_long    = false;
    bool duplicate_short   = false;

    for (USize i = 0; i < self->args_size; i += 1) {
        if (char_equal_1(self->args[i]->dest, dest)) {
            duplicate = true;
        }

        /* The short name was scanned in NO build: only dest was checked. Two options
         * with distinct long names could share a short letter, and _argparse_find_short
         * silently returns the first - so the second was unreachable from the command
         * line while looking perfectly registered. */
        if (!memory_empty((void*) name_short) && !memory_empty((void*) self->args[i]->name_short) && char_equal_1(self->args[i]->name_short, name_short)) {
            duplicate_short = true;
        }

        /* Every long spelling in play - the existing argument's two and the incoming two -
         * checked against each other, because _argparse_find_long resolves them all from
         * one namespace and returns whichever it reaches first. */
        char const *const existing[] = { self->args[i]->name_long, self->args[i]->name_negative };
        char const *const incoming[] = { name_long, name_negative };

        for (USize a = 0; a < 2; a += 1) {
            for (USize b = 0; b < 2; b += 1) {
                if (!memory_empty(existing[a]) && !memory_empty(incoming[b]) && char_equal_1(existing[a], incoming[b])) {
                    duplicate_long = true;
                }
            }
        }
    }

    error_check_wrong_value(LOG_METADATA, "duplicate dest", duplicate);
    error_check_wrong_value(LOG_METADATA, "duplicate long name", duplicate_long);
    error_check_wrong_value(LOG_METADATA, "duplicate short name", duplicate_short);

    /* Unconditional, because the checks above vanish in the shipping build and a
     * ghost argument is worse than a refused one: it parses, it never resolves, and
     * the getter for it returns the empty value with no indication why. */
    if (duplicate || duplicate_long || duplicate_short) {
        self->build_failed = true;

        return nullptr;
    }

    _argparse_grow(self);

    /* grow reports a refused arena by leaving the capacity alone. */
    if (self->args_size >= self->args_capacity) {
        self->build_failed = true;

        return nullptr;
    }

    Arg *const arg = (Arg*) _argparse_borrow(self, sizeof(Arg));

    /* The Arg itself comes from the same refusable arena. */
    if (memory_empty((void*) arg)) {
        self->build_failed = true;

        return nullptr;
    }

    arg->owner         = self;
    arg->name_short    = name_short;
    arg->name_long     = name_long;
    arg->name_negative = name_negative;
    arg->help          = help;
    arg->type          = type;
    arg->kind          = kind;
    arg->nargs_min     = 1;
    arg->nargs_max     = 1;
    arg->dest          = dest;

    /* Created HERE rather than lazily on the first collected value, so a list-bearing
     * argument always has a real, empty list. Lazily meant the getter answered nullptr
     * for "no values were given", which both consumers then had to distinguish from
     * "you asked for a dest that does not exist" - and after the getter guards they
     * could not, because both are nullptr. Two spellings for empty, one of them
     * ambiguous, at every call site. */
    if (kind == _ARG_KIND_APPEND) {
        arg->list = _argparse_list_create(self, type);

        if (memory_empty(arg->list)) {
            self->build_failed = true;

            /* Released, not abandoned: `arg` is not in self->args yet, so _argparse_free
             * will never see it. Deterministically reachable in the shipping build via
             * argparse_append(..., ARG_BOOL, ...), which has no list type to create. */
            _argparse_release(self, arg);

            return nullptr;
        }
    }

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

/* `negated` reports which of the argument's two spellings matched, so a negatable flag
 * stores false for its negative form. A non-negatable argument can never set it, and the
 * negative spelling is matched by exactly the same exact-then-unambiguous-prefix rule as
 * the positive one - a negative form that could not be abbreviated would be the same
 * second-class-token inconsistency the built-ins used to have. */
static Arg* _argparse_find_long(ArgParser const *const self, char const *const name, USize const name_size, bool *const ambiguous, bool *const negated) {
    Arg *prefix_match   = nullptr;
    USize prefix_count  = 0;
    bool prefix_negated = false;

    /* Written up front so every exit carries a defined answer. Only two of the four
     * returns used to set it; the sole caller happened to pre-initialise, which made the
     * contract correct by coincidence rather than by construction. */
    *negated = false;

    for (USize i = 0; i < self->args_size; i += 1) {
        Arg *const arg = self->args[i];

        if (!memory_empty(arg->name_negative)) {
            USize const negative_size = char_length(arg->name_negative);

            if (negative_size == name_size && char_compare_equal_2(arg->name_negative, name_size, name, name_size)) {
                *negated = true;

                return arg;
            }

            /* Counting ARGUMENTS, not spellings: a negatable flag whose positive and
             * negative names share the queried prefix would otherwise report itself as
             * ambiguous with itself - and the candidate list, which scans only long names,
             * would render that complaint with nothing after "matches". */
            if (self->allow_abbrev && negative_size > name_size && char_compare_equal_2(arg->name_negative, name_size, name, name_size)) {
                if (prefix_match != arg) {
                    prefix_count += 1;
                }

                prefix_match   = arg;
                prefix_negated = true;
            }
        }

        if (memory_empty(arg->name_long)) {
            continue;
        }

        USize const long_size = char_length(arg->name_long);

        if (long_size == name_size && char_compare_equal_2(arg->name_long, name_size, name, name_size)) {
            return arg;
        }

        if (self->allow_abbrev && long_size > name_size && char_compare_equal_2(arg->name_long, name_size, name, name_size)) {
            if (prefix_match != arg) {
                prefix_count += 1;
            }

            prefix_match   = arg;
            prefix_negated = false;
        }
    }

    /* The built-ins are candidates in the same namespace: without this, a token that
     * prefix-matched one user option AND --help would resolve the user option as
     * unambiguous here (the builtin check has already declined it), silently picking a
     * side - the same defect as the builtin jumping the queue, with the polarity flipped.
     * Only PREFIX matches count; an exact --help never reaches this function. */
    if (self->allow_abbrev && name_size > 2) {
        char const *const builtins[] = {
            self->add_help ? "--help" : nullptr,
            memory_empty(self->version) ? nullptr : "--version"
        };

        for (USize b = 0; b < 2; b += 1) {
            if (!memory_empty(builtins[b]) && char_length(builtins[b]) > name_size && char_compare_equal_2(builtins[b], name_size, name, name_size)) {
                prefix_count += 1;
            }
        }
    }

    if (prefix_count > 1) {
        *ambiguous = true;

        return nullptr;
    }

    *negated = prefix_negated;

    return prefix_match;
}

/* The built-ins are matched by the same rule as a user's long option: an exact match
 * always, and an unambiguous prefix when the parser allows abbreviation. They used to
 * be whole-token compares, which exempted argparse's own two options from the
 * abbreviation feature argparse advertises. */
static bool _argparse_matches_builtin(ArgParser const *const self, char const *const token, char const *const name) {
    if (char_equal_1(token, name)) {
        return true;
    }

    if (!self->allow_abbrev || token[0] != '-' || token[1] != '-' || token[2] == '\0') {
        return false;
    }

    USize const token_size = char_length(token);

    if (token_size >= char_length(name) || !char_compare_equal_2(token, token_size, name, token_size)) {
        return false;
    }

    /* The built-ins live in the same namespace as user options, so a prefix that ALSO
     * matches a registered long name is ambiguous, not a builtin hit: with a registered
     * --host, the token --h must report the ambiguity (as Python does, having registered
     * -h/--help as ordinary options) rather than silently print help. Declining here routes
     * the token into _argparse_parse_long, whose ambiguity machinery already knows how to
     * name every candidate - the builtin simply stops jumping the queue on a prefix.
     * An EXACT --help/--version still wins above, before this runs. */
    for (USize i = 0; i < self->args_size; i += 1) {
        /* BOTH spellings: a caller-supplied negative (--hide beside --show) is a long name
         * in every sense that matters here, and scanning only name_long left the router
         * blind to it - token --h would print help while --hide sat prefix-matched. The
         * counting half downstream already tests both; the decline half must agree. */
        char const *const spellings[] = { self->args[i]->name_long, self->args[i]->name_negative };

        for (USize s = 0; s < 2; s += 1) {
            if (!memory_empty(spellings[s]) && token_size < char_length(spellings[s]) && char_compare_equal_2(token, token_size, spellings[s], token_size)) {
                return false;
            }
        }
    }

    return true;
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

    /* An EMPTY long name - the token "--=VALUE" - is refused before any matching: its
     * name_size of 2 would prefix-match every registered long name (every one starts
     * "--"), so with exactly one long option registered it silently resolved to it,
     * carrying the attacker's inline value. A script forwarding a user-supplied string as
     * an argument let that string set an option the caller never named. */
    if (name_size <= 2) {
        return _argparse_error(self, ARGPARSE_ERROR_UNKNOWN_OPTION, "unknown option '%s'", token);
    }

    bool ambiguous = false;
    bool negated = false;

    Arg *const arg = _argparse_find_long(self, token, name_size, &ambiguous, &negated);

    if (ambiguous) {
        char candidates[_ARGPARSE_HELP_SIZE] = DEFAULT_INITIALIZATION;
        bool first                           = true;

        /* The built-ins are listed first when they are among the candidates - an ambiguity
         * report that hid the very option the prefix collided with would name one side of
         * the collision and let the user conclude the other does not exist. SAME predicate
         * as the counting half in _argparse_find_long, or the report could name a candidate
         * the resolver never counted. */
        char const *const builtins[] = {
            self->allow_abbrev && self->add_help ? "--help" : nullptr,
            self->allow_abbrev && !memory_empty(self->version) ? "--version" : nullptr
        };

        for (USize b = 0; b < 2; b += 1) {
            if (memory_empty(builtins[b]) || char_length(builtins[b]) <= name_size || !char_compare_equal_2(builtins[b], name_size, token, name_size)) {
                continue;
            }

            USize const length = char_length(candidates);

            char_format(candidates + length, sizeof(candidates) - length, "%s%s", first ? "" : ", ", builtins[b]);

            first = false;
        }

        /* Both user spellings are listed, because both can be what the user's prefix
         * matched - a loop that scanned only long names could report an ambiguity and then
         * name none of the things it was ambiguous between. */
        for (USize i = 0; i < self->args_size; i += 1) {
            Arg const *const candidate    = self->args[i];
            char const *const spellings[] = { candidate->name_long, candidate->name_negative };

            for (USize s = 0; s < 2; s += 1) {
                if (memory_empty(spellings[s]) || char_length(spellings[s]) <= name_size || !char_compare_equal_2(spellings[s], name_size, token, name_size)) {
                    continue;
                }

                USize const length = char_length(candidates);

                char_format(candidates + length, sizeof(candidates) - length, "%s%s", first ? "" : ", ", spellings[s]);

                first = false;
            }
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

        /* Last spelling wins, so `--no-lines --lines` resolves to true the same way
         * `--lines --no-lines` resolves to false. */
        arg->value.as_bool = !negated;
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

        /* `-vh` asks for help just as plainly as `-h` does, and the whole-token compare
         * above never sees a cluster. Checked only when no registered argument claims
         * the letter, so a user-registered `-h` still wins. */
        if (memory_empty(arg) && self->add_help && token[c] == 'h') {
            argparse_print_help(self, stdout);

            return ARGPARSE_EXIT_HELP;
        }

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
            /* Names FIRST and LAST only: with three or more members of the set present,
             * the middle ones go unlisted - the message stays two names long by design. */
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

    /* _argparse_add refuses in EVERY build (duplicate dest, duplicate short name, all-null
     * names), and the header's own idiom chains a getter straight onto a registrar. */
    if (memory_empty((void*) self)) {
        trace_log_pop();

        return false;
    }

    bool const value = self->is_set;

    trace_log_pop();

    return value;
}

ArgSource arg_source(Arg const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (memory_empty((void*) self)) {
        trace_log_pop();

        return ARG_SOURCE_DEFAULT;
    }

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
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_STRING);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_STRING) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no string argument named '%s'", name);

        trace_log_pop();

        return string_alloc_init_1(allocator);
    }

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

    Arg *const arg = _argparse_add(self, name_short, name_long, nullptr, nullptr, type, _ARG_KIND_APPEND, help);

    trace_log_pop();

    return arg;
}

Arg* argparse_count(ArgParser *const self, char const *const name_short, char const *const name_long, char const *const help) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    Arg *const arg = _argparse_add(self, name_short, name_long, nullptr, nullptr, ARG_NUMBER_U, _ARG_KIND_COUNT, help);

    trace_log_pop();

    return arg;
}

void argparse_delete(ArgParser **const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Before the *self check, which dereferences it: error_check_null is a function, so
     * its ARGUMENT evaluates in every build. Every other entry point in this module guards
     * the outer pointer; this one was the exception. */
    if (memory_empty((void*) self)) {
        trace_log_pop();

        return;
    }

    error_check_null(LOG_METADATA, "*self", (void*) *self);

    /* A subparser is owned by its parent and freed by _argparse_free's recursion, so
     * deleting one directly frees it twice. The header says children go with the
     * parent but nothing enforced it, and every consumer keeps child pointers in
     * locals - MEMORY_NON_DANGLING_POINTER only clears the caller's local, never the
     * parent's subparsers[i], so the parent walks a freed pointer afterwards. */
    /* One guard, covering _argparse_free too: testing *self here and then calling
     * _argparse_free(*self) unconditionally read as protection that was not there. */
    if (memory_empty((void*) *self)) {
        trace_log_pop();

        return;
    }

    if ((*self)->parent != nullptr) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: refusing to delete subparser '%s' - it is freed with its parent", (*self)->name != nullptr ? (*self)->name : "(unnamed)");

        trace_log_pop();

        return;
    }

    _argparse_free(*self);

#ifdef MEMORY_NON_DANGLING_POINTER
    *self = nullptr;
#endif // MEMORY_NON_DANGLING_POINTER

    trace_log_pop();
}

void argparse_delete_list_raw(char **const list) {
    trace_log_push(LOG_METADATA);

    if (memory_empty((void*) list)) {
        trace_log_pop();

        return;
    }

    for (USize i = 0; list[i] != nullptr; i += 1) {
        char_delete(list[i]);
    }

    memory_free(list);

    trace_log_pop();
}

I32 argparse_dispatch(ArgParser const *const self, void *const context) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* A null parser is a chained refused constructor; no handler can be found on it, so
     * the no-handler result is the honest answer. The error_check above is the debug abort. */
    if (memory_empty((void*) self)) {
        trace_log_pop();

        return 0;
    }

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

    /* nullptr, not a static empty string: a caller holding a null parser is past the point
     * where a message could explain anything, and a fabricated "" would print as a
     * no-error. The error_check above is the debug abort. */
    if (memory_empty((void*) self)) {
        trace_log_pop();

        return nullptr;
    }

    char const *const value = self->error_message;

    trace_log_pop();

    return (char*) value;
}

ArgExclusive* argparse_exclusive_add(ArgParser *const self, bool const required) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    ArgExclusive *const group = (ArgExclusive*) _argparse_borrow(self, sizeof(ArgExclusive));

    /* A refused arena hands back null here. */
    if (memory_empty((void*) group)) {
        trace_log_pop();

        return nullptr;
    }

    group->required = required;

    USize const registered_before = al_void_get_size(&self->exclusives);

    al_void_add_last(&self->exclusives, group);

    /* Worse than a lost value: _argparse_check_exclusives iterates THIS list, so a
     * dropped group leaves the mutual-exclusion constraint silently unenforced while
     * every member still points at it - and the members also disappear from the usage
     * line, which walks the same list. A parser that quietly stops enforcing a
     * constraint the caller declared is not one to hand back. */
    if (al_void_get_size(&self->exclusives) == registered_before) {
        self->build_failed = true;

        /* Released for the same reason as the APPEND path: `group` never entered the
         * parser's list, so _argparse_free's loop can never reclaim it. */
        _argparse_release(self, group);

        trace_log_pop();

        return nullptr;
    }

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

    Arg *const arg = _argparse_add(self, name_short, name_long, nullptr, nullptr, ARG_BOOL, _ARG_KIND_FLAG, help);

    trace_log_pop();

    return arg;
}

Arg* argparse_flag_negatable(ArgParser *const self,
    char const *const name_short, char const *const name_long, char const *const name_negative, char const *const help, bool const value_default) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* The negative spelling is supplied rather than derived. Deriving "--no-lines" from
     * "--lines" would mean the parser owning a string it built, while every other name in
     * this module is borrowed from the caller - that single allocation would introduce an
     * ownership rule to a struct that currently has none. */
    if (memory_empty((void*) self) || memory_empty((void*) name_long) || memory_empty((void*) name_negative)) {
        if (!memory_empty((void*) self)) {
            self->build_failed = true;
        }

        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: a negatable flag needs both a long name and a negative name");

        trace_log_pop();

        return nullptr;
    }

    /* Handed to _argparse_add rather than assigned afterwards, so the malformed-name and
     * duplicate scans see it. Assigning it after the fact put this one name outside both
     * gates every other name passes through. */
    Arg *const arg = _argparse_add(self, name_short, name_long, name_negative, nullptr, ARG_BOOL, _ARG_KIND_FLAG, help);

    if (memory_empty(arg)) {
        trace_log_pop();

        return nullptr;
    }

    arg->value.as_bool = value_default;
    arg->has_default   = true;

    trace_log_pop();

    return arg;
}

bool argparse_get_bool(ArgParser const *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    Arg const *const arg = _argparse_find(self, name);

    error_check_null(LOG_METADATA, "arg", (void*) arg);
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_BOOL);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_BOOL) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no bool argument named '%s'", name);

        trace_log_pop();

        return false;
    }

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
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_NUMBER_F);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_NUMBER_F) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no number_f argument named '%s'", name);

        trace_log_pop();

        return nullptr;
    }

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
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_NUMBER_I);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_NUMBER_I) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no number_i argument named '%s'", name);

        trace_log_pop();

        return nullptr;
    }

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
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_NUMBER_U);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_NUMBER_U) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no number_u argument named '%s'", name);

        trace_log_pop();

        return nullptr;
    }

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
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_STRING);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_STRING) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no string argument named '%s'", name);

        trace_log_pop();

        return nullptr;
    }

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
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_NUMBER_F);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_NUMBER_F) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no number_f argument named '%s'", name);

        trace_log_pop();

        return 0.0;
    }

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
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_NUMBER_I);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_NUMBER_I) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no number_i argument named '%s'", name);

        trace_log_pop();

        return 0;
    }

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
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_NUMBER_U);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_NUMBER_U) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no number_u argument named '%s'", name);

        trace_log_pop();

        return 0;
    }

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
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_STRING);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_STRING) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no string argument named '%s'", name);

        trace_log_pop();

        return nullptr;
    }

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
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_STRING);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_STRING) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no string argument named '%s'", name);

        trace_log_pop();

        return str_init_1();
    }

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
    error_check_wrong_value(LOG_METADATA, "type", arg != nullptr && arg->type != ARG_STRING);

    /* Guarded INSIDE the condition, not around the call: error_check_* are functions
     * whose #ifdef is in the body, so the argument is evaluated at the call site in
     * every build - and `arg->type` through a null arg was a segfault in exactly the
     * build that ships (arbor and vestigo both omit ERROR_CHECK_ENABLED). The refusal
     * below is what actually protects the release build; the check above stays for the
     * debug build's loud abort. */
    if (arg == nullptr || arg->type != ARG_STRING) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: no string argument named '%s'", name);

        trace_log_pop();

        return string_init_1();
    }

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

    /* A refused arena hands back null here. */
    if (memory_empty((void*) group)) {
        trace_log_pop();

        return nullptr;
    }

    group->title       = title;
    group->description = description;

    USize const registered_before = al_void_get_size(&self->groups);

    al_void_add_last(&self->groups, group);

    /* A dropped group makes every argument assigned to it INVISIBLE in help - the
     * help writer skips grouped args and then never reaches the group - while they
     * still parse. Silently undocumented options are worse than a refused build. */
    if (al_void_get_size(&self->groups) == registered_before) {
        self->build_failed = true;

        /* Released for the same reason as the APPEND path: `group` never entered the
         * parser's list, so _argparse_free's loop can never reclaim it. */
        _argparse_release(self, group);

        trace_log_pop();

        return nullptr;
    }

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

char** argparse_new_list_raw(ArgParser const *const self, char const *const name, bool *const refused) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    /* nullptr alone cannot carry both "no values" and "could not allocate": a consumer
     * reading the first meaning for the second silently proceeds WITHOUT the filter the
     * user asked for, which is a wrong answer rather than a failure. */
    if (!memory_empty((void*) refused)) {
        *refused = false;
    }

    AL_Str const *const list = argparse_get_list_str(self, name);

    if (memory_empty((void*) list) || al_str_get_size(list) == 0) {
        trace_log_pop();

        return nullptr;
    }

    USize const size      = al_str_get_size(list);
    char **const elements = (char**) memory_try_alloc((size + 1) * sizeof(char*));

    /* try_alloc, not alloc: the size comes from how many values the user passed, and
     * the aborting form would end the process on a long command line. */
    if (memory_empty((void*) elements)) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: could not allocate the list copy for '%s'", name);

        if (!memory_empty((void*) refused)) {
            *refused = true;
        }

        trace_log_pop();

        return nullptr;
    }

    for (USize i = 0; i < size; i += 1) {
        Str const *const item = al_str_at(list, i);
        USize const item_size = str_get_size(item);

        /* The trap both consumers hit independently: an empty collected value (`-e ""`)
         * is str_init_1, whose data is nullptr, and char_new_3 refuses a null source -
         * the zero SIZE is fine, since empty became a legal value, but the null pointer
         * is a separate guard. Build the owned "" directly. */
        elements[i] = item_size == 0 ? char_new_1(1) : char_new_3(str_get_data(item), item_size);

        /* Checked per element, not just for the array: a null entry would TERMINATE the
         * array early, so delete_list_raw would stop there and leak the rest while the
         * caller silently ran with a truncated filter list - the same fail-open shape the
         * `refused` flag exists to close, one allocation deeper. */
        if (memory_empty((void*) elements[i])) {
            for (USize done = 0; done < i; done += 1) {
                char_delete(elements[done]);
            }

            memory_free(elements);

            log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: could not allocate element %llu of the list copy for '%s'", (unsigned long long) i, name);

            if (!memory_empty((void*) refused)) {
                *refused = true;
            }

            trace_log_pop();

            return nullptr;
        }
    }

    elements[size] = nullptr;

    trace_log_pop();

    return elements;
}

Arg* argparse_option(ArgParser *const self, char const *const name_short, char const *const name_long, ArgType const type, char const *const help) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    Arg *const arg = _argparse_add(self, name_short, name_long, nullptr, nullptr, type, _ARG_KIND_OPTION, help);

    trace_log_pop();

    return arg;
}

ArgParseResult argparse_parse(ArgParser *const self, I32 const argc, char **const argv) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "argv", (void*) argv);

    self->error_message[0] = '\0';

    /* Reported here, once, rather than at 40 call sites. A registration or setter
     * that was refused set this flag, and a caller that already tests the parse
     * result - which every consumer does - learns about it for free. Checked before
     * anything else, because a parser that is not as declared cannot parse
     * correctly: a missing argument would otherwise surface as "unknown option",
     * blaming the user for the allocator. */
    /* Re-parsing was documented as unsupported and enforced nowhere, so a second call
     * double-counted every count flag and appended to lists that already held the first
     * run's values - quietly, with ARGPARSE_OK. A contract worth documenting is worth
     * refusing. */
    if (self->parsed) {
        trace_log_pop();

        return _argparse_error(self, ARGPARSE_ERROR_BAD_VALUE, "this parser has already parsed; construct a new one rather than re-parsing");
    }

    self->parsed = true;

    if (self->build_failed) {
        trace_log_pop();

        return _argparse_error(self, ARGPARSE_ERROR_ALLOCATION, "the parser was not fully built: a registration or setter call was refused");
    }

    if (memory_empty(self->prog)) {
        self->prog = (argc > 0) ? file_basename_1(argv[0]) : "program";
    }

    USize const capacity      = (argc > 0) ? (USize) argc : 1;
    char const **const tokens = (char const**) _argparse_borrow(self, sizeof(char const*) * capacity);

    /* The token array comes from the same refusable arena; everything below
     * indexes it. This is what makes ARGPARSE_ERROR_ALLOCATION reachable. */
    if (memory_empty((void*) tokens)) {
        /* _argparse_error does not pop, and this function pushed at the top, so the
         * frame has to be released here or every refused parse leaks one. */
        trace_log_pop();

        return _argparse_error(self, ARGPARSE_ERROR_ALLOCATION, "could not allocate the token array");
    }

    USize positional_count = 0;
    bool only_positional   = false;
    ArgParseResult result  = ARGPARSE_OK;

    for (I32 i = 1; i < argc; i += 1) {
        char const *const token = argv[i];

        if (!only_positional && char_equal_1(token, "--")) {
            only_positional = true;

            continue;
        }

        if (only_positional || !_argparse_is_option_token(self, token)) {
            /* `!only_positional`: everything after `--` is a positional BY DEFINITION,
             * so it must not be matched as a subcommand. With the disjunction alone the
             * only outcomes after `--` were "routed as a command" or "unknown command",
             * because a parser carrying subcommands refuses positionals - so `--` could
             * not do the one thing it exists for. */
            if (!only_positional && self->subparsers_size > 0) {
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

                /* Both EXIT_* outcomes, not just help: version is a stop-the-run
                 * SUCCESS too, and copying the child's (empty) message for it made the
                 * code read as though version were a failure. Near-moot since the
                 * parent's message is cleared at parse entry, but the asymmetry was
                 * the kind that outlives the reason for it. */
                if (result != ARGPARSE_OK && result != ARGPARSE_EXIT_HELP && result != ARGPARSE_EXIT_VERSION) {
                    char_copy_truncate(self->error_message, ARGPARSE_ERROR_MESSAGE_SIZE, child->error_message);
                }

                break;
            }

            tokens[positional_count] = token;
            positional_count += 1;

            continue;
        }

        if (self->add_help && (char_equal_1(token, "-h") || _argparse_matches_builtin(self, token, "--help"))) {
            argparse_print_help(self, stdout);

            result = ARGPARSE_EXIT_HELP;

            break;
        }

        if (!memory_empty(self->version) && _argparse_matches_builtin(self, token, "--version")) {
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

    if (memory_empty((void*) self)) {
        trace_log_pop();

        return nullptr;
    }

    error_check_wrong_value(LOG_METADATA, "positional on a parser with subcommands", self->subparsers_size > 0);

    /* Refused unconditionally, not only error_check'd: in the build that ships, the check
     * above is gone, and the mis-declared parser would route every positional token into
     * subcommand lookup - the user gets "unknown command" for a programmer error, and the
     * positional is permanently unreachable. */
    if (self->subparsers_size > 0) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA,
            "argparse: positional '%s' on a parser with subcommands - the token would be read as a command", memory_empty((void*) name) ? "(unnamed)" : name);

        self->build_failed = true;

        trace_log_pop();

        return nullptr;
    }

    Arg *const arg = _argparse_add(self, nullptr, nullptr, nullptr, name, type, _ARG_KIND_POSITIONAL, help);

    trace_log_pop();

    return arg;
}

void argparse_print_help(ArgParser const *const self, FILE *const stream) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "stream", (void*) stream);

    /* Nothing to print for a parser that never existed; silent for the chaining reason
     * the setters share. The error_check above is the debug abort. */
    if (memory_empty((void*) self) || memory_empty((void*) stream)) {
        trace_log_pop();

        return;
    }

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

    /* The old form assigned the CAP whenever either bound was exceeded, so on a
     * 40-column terminal `width / 2` is 20 and the "fix" wrote 28 - still violating
     * the very condition it had just tested. Take the smaller of both bounds. */
    USize const column_cap = (USize) (_ARGPARSE_HELP_COLUMN_MAX < width / 2 ? _ARGPARSE_HELP_COLUMN_MAX : width / 2);

    if (column > column_cap) {
        column = column_cap;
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

    /* Nothing to print for a parser that never existed; silent for the chaining reason
     * the setters share. The error_check above is the debug abort. */
    if (memory_empty((void*) self) || memory_empty((void*) stream)) {
        trace_log_pop();

        return;
    }

    if (!memory_empty(self->usage)) {
        fprintf(stream, "%s%s\n", _argparse_usage_prefix(self, stream), self->usage);

        trace_log_pop();

        return;
    }

    char prog[_ARGPARSE_HELP_SIZE] = DEFAULT_INITIALIZATION;

    _argparse_prog_path(self, prog, sizeof(prog));

    fprintf(stream, "%s%s", _argparse_usage_prefix(self, stream), prog);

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

I32 argparse_report(ArgParser const *const self, ArgParseResult const result, char const *const prefix, FILE *const stream) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refuses rather than aborting: the caller is already on a failure path here, and
     * turning a bad report call into a process kill would replace a diagnosable error
     * with an undiagnosable one. */
    if (self == nullptr) {
        trace_log_pop();

        return argparse_exit_code(result);
    }

    /* Help and version are stop-the-run SUCCESSES, not failures - printing anything for
     * them would put "no error" text on stderr. */
    if (result != ARGPARSE_OK && result != ARGPARSE_EXIT_HELP && result != ARGPARSE_EXIT_VERSION) {
        char *const message = argparse_error_message(self);

        if (!memory_empty((void*) message)) {
            FILE *const destination = stream != nullptr ? stream : stderr;

            if (!memory_empty((void*) prefix)) {
                fprintf(destination, "%s: %s\n", prefix, message);
            }
            else {
                fprintf(destination, "%s\n", message);
            }
        }
    }

    I32 const code = argparse_exit_code(result);

    trace_log_pop();

    return code;
}

void argparse_reserve(ArgParser *const self, USize const arguments, USize const subcommands) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Doubling from 8 costs four allocations and three pointer copies for a tool with
     * thirty-odd arguments - trivial against the work such a tool then does. It matters
     * on an ARENA, where every superseded array is retained until the arena is released,
     * so the growth is not merely repeated but cumulative. */
    if (arguments > self->args_capacity) {
        void **array = (void**) self->args;

        _argparse_grow_pointers(self, &array, self->args_size, &self->args_capacity, arguments, arguments);

        self->args = (Arg**) array;
    }

    if (subcommands > self->subparsers_capacity) {
        void **array = (void**) self->subparsers;

        _argparse_grow_pointers(self, &array, self->subparsers_size, &self->subparsers_capacity, subcommands, subcommands);

        self->subparsers = (ArgParser**) array;
    }

    trace_log_pop();
}

void argparse_set_add_help(ArgParser *const self, bool const add_help) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Same as the Arg setters: argparse_new and argparse_alloc_new can answer nullptr,
     * and the check below evaluates its argument in every build. The construction that
     * failed is what reports; this only has to survive. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    self->add_help = add_help;

    trace_log_pop();
}

void argparse_set_allow_abbrev(ArgParser *const self, bool const allow_abbrev) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Same as the Arg setters: argparse_new and argparse_alloc_new can answer nullptr,
     * and the check below evaluates its argument in every build. The construction that
     * failed is what reports; this only has to survive. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    self->allow_abbrev = allow_abbrev;

    trace_log_pop();
}

void argparse_set_choices(Arg *const self, char const *const *const choices) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    error_check_null(LOG_METADATA, "choices", (void*) choices);

    self->choices = choices;

    trace_log_pop();
}

void argparse_set_color(ArgParser *const self, bool const color) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Same as the Arg setters: argparse_new and argparse_alloc_new can answer nullptr,
     * and the check below evaluates its argument in every build. The construction that
     * failed is what reports; this only has to survive. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    self->color = color;

    trace_log_pop();
}

void argparse_set_converter(Arg *const self, FpArgValidate const convert, void *const user) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "convert", (void*) convert);

    if (self == nullptr || convert == nullptr) {
        trace_log_pop();

        return;
    }

    /* Refused rather than half-supported: the collection path hands the callback a null
     * `staged`, so a converter would have nowhere to write and the values would silently
     * go into the list unconverted - a wrong answer dressed as a working feature. */
    if (self->kind == _ARG_KIND_APPEND || self->nargs_max > 1) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' collects multiple values - a converter needs a single staged value", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->validate          = convert;
    self->validate_user     = user;
    self->validate_converts = true;

    trace_log_pop();
}

void argparse_set_default_bool(Arg *const self, bool const value) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Unconditional, not error_check_wrong_value: that check's BODY compiles out of the
     * shipping build, so a mistyped default was stored anyway - and the union is read back
     * through the argument's declared type. Writing an ISize default onto an ARG_STRING
     * argument left _argparse_compose_help handing value.as_raw, an integer reinterpreted
     * as a pointer, to a %s on the very first --help. */
    if (self->type != ARG_BOOL) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' is not a boolean argument", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    /* A list-bearing argument never reads this - the append path collects into the
     * list and consults neither value nor has_default - but _argparse_compose_help
     * DOES, so accepting it silently printed a "(default: ...)" to the user that could
     * never apply. Refuse rather than advertise something untrue. */
    if (self->kind == _ARG_KIND_APPEND || self->nargs_max > 1) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' collects multiple values - a scalar default cannot apply to it", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->value.as_bool = value;
    self->has_default   = true;

    trace_log_pop();
}

void argparse_set_default_number_f(Arg *const self, FSize const value) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Unconditional, not error_check_wrong_value: that check's BODY compiles out of the
     * shipping build, so a mistyped default was stored anyway - and the union is read back
     * through the argument's declared type. Writing an ISize default onto an ARG_STRING
     * argument left _argparse_compose_help handing value.as_raw, an integer reinterpreted
     * as a pointer, to a %s on the very first --help. */
    if (self->type != ARG_NUMBER_F) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' is not a floating-point argument", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    /* A list-bearing argument never reads this - the append path collects into the
     * list and consults neither value nor has_default - but _argparse_compose_help
     * DOES, so accepting it silently printed a "(default: ...)" to the user that could
     * never apply. Refuse rather than advertise something untrue. */
    if (self->kind == _ARG_KIND_APPEND || self->nargs_max > 1) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' collects multiple values - a scalar default cannot apply to it", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->value.as_f  = value;
    self->has_default = true;

    trace_log_pop();
}

void argparse_set_default_number_i(Arg *const self, ISize const value) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Unconditional, not error_check_wrong_value: that check's BODY compiles out of the
     * shipping build, so a mistyped default was stored anyway - and the union is read back
     * through the argument's declared type. Writing an ISize default onto an ARG_STRING
     * argument left _argparse_compose_help handing value.as_raw, an integer reinterpreted
     * as a pointer, to a %s on the very first --help. */
    if (self->type != ARG_NUMBER_I) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' is not a signed integer argument", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    /* A list-bearing argument never reads this - the append path collects into the
     * list and consults neither value nor has_default - but _argparse_compose_help
     * DOES, so accepting it silently printed a "(default: ...)" to the user that could
     * never apply. Refuse rather than advertise something untrue. */
    if (self->kind == _ARG_KIND_APPEND || self->nargs_max > 1) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' collects multiple values - a scalar default cannot apply to it", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->value.as_i  = value;
    self->has_default = true;

    trace_log_pop();
}

void argparse_set_default_number_u(Arg *const self, USize const value) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Unconditional, not error_check_wrong_value: that check's BODY compiles out of the
     * shipping build, so a mistyped default was stored anyway - and the union is read back
     * through the argument's declared type. Writing an ISize default onto an ARG_STRING
     * argument left _argparse_compose_help handing value.as_raw, an integer reinterpreted
     * as a pointer, to a %s on the very first --help. */
    if (self->type != ARG_NUMBER_U) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' is not an unsigned integer argument", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    /* A list-bearing argument never reads this - the append path collects into the
     * list and consults neither value nor has_default - but _argparse_compose_help
     * DOES, so accepting it silently printed a "(default: ...)" to the user that could
     * never apply. Refuse rather than advertise something untrue. */
    if (self->kind == _ARG_KIND_APPEND || self->nargs_max > 1) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' collects multiple values - a scalar default cannot apply to it", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->value.as_u  = value;
    self->has_default = true;

    trace_log_pop();
}

void argparse_set_default_raw(Arg *const self, char const *const value) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Unconditional, not error_check_wrong_value: that check's BODY compiles out of the
     * shipping build, so a mistyped default was stored anyway - and the union is read back
     * through the argument's declared type. Writing an ISize default onto an ARG_STRING
     * argument left _argparse_compose_help handing value.as_raw, an integer reinterpreted
     * as a pointer, to a %s on the very first --help. */
    if (self->type != ARG_STRING) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' is not a string argument", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    /* A list-bearing argument never reads this - the append path collects into the
     * list and consults neither value nor has_default - but _argparse_compose_help
     * DOES, so accepting it silently printed a "(default: ...)" to the user that could
     * never apply. Refuse rather than advertise something untrue. */
    if (self->kind == _ARG_KIND_APPEND || self->nargs_max > 1) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' collects multiple values - a scalar default cannot apply to it", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->value.as_raw = value;
    self->has_default  = true;

    trace_log_pop();
}

void argparse_set_env(Arg *const self, char const *const name) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    error_check_null(LOG_METADATA, "name", (void*) name);

    self->env = name;

    trace_log_pop();
}

void argparse_set_epilog(ArgParser *const self, char const *const epilog) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Same as the Arg setters: argparse_new and argparse_alloc_new can answer nullptr,
     * and the check below evaluates its argument in every build. The construction that
     * failed is what reports; this only has to survive. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    self->epilog = epilog;

    trace_log_pop();
}

void argparse_set_exclusive(Arg *const self, ArgExclusive *const group) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    error_check_null(LOG_METADATA, "group", (void*) group);
    error_check_wrong_value(LOG_METADATA, "exclusive positional", self->kind == _ARG_KIND_POSITIONAL);

    /* Refused unconditionally: stored, a positional's null name_short/name_long reach the
     * usage line's exclusive walk on the first --help, and the mutual-exclusion errors
     * start naming a positional against options - nonsense in both directions. */
    if (self->kind == _ARG_KIND_POSITIONAL) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: positional '%s' cannot join an exclusive group", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->exclusive = group;

    trace_log_pop();
}

void argparse_set_group(Arg *const self, ArgGroup *const group) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    error_check_null(LOG_METADATA, "group", (void*) group);

    self->group = group;

    trace_log_pop();
}

void argparse_set_metavar(Arg *const self, char const *const metavar) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    error_check_null(LOG_METADATA, "metavar", (void*) metavar);

    self->metavar = metavar;

    trace_log_pop();
}

void argparse_set_nargs(Arg *const self, U32 const count) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Symmetric with argparse_set_converter's refusal of list arguments. Enforcing only
     * one direction meant the ORDER of two setter calls decided whether the rule held: a
     * converter set first and a multi-value nargs set second produced exactly the
     * combination set_converter exists to prevent, and the collection path then handed the
     * callback a null `out` - which every callback written to the documented contract
     * writes through unconditionally.
     *
     * Gated on the RESULT, not on the call: `set_nargs(arg, 1)` collects nothing, so it is
     * a no-op here, and refusing it would fail the build over a caller being explicit. */
    if (self->validate_converts && count > 1) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' has a converter - a converter needs a single staged value and cannot collect", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    error_check_wrong_value(LOG_METADATA, "nargs on flag/count/bool", self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL);

    /* Refused unconditionally: parse handles FLAG and COUNT before nargs is ever read, so
     * in the shipped build this was a silent no-op - the declared arity simply never
     * happened, with nothing saying why. */
    if (self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: nargs on '%s' - a flag, count, or bool takes no value list", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    /* Zero is not a count: it made nargs_max <= 1 with nargs_min == 0, which is
     * exactly the '?' shape - reached by a spelling nothing documents and nothing
     * wants. The dedicated setter says what it means. */
    if (count == 0) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: nargs of 0 is not meaningful for '%s' - use argparse_set_nargs_maybe", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->nargs_min = count;
    self->nargs_max = count;

    /* This is where an argument BECOMES list-bearing (_argparse_assign_one collects
     * whenever nargs_max > 1), so the list is created here for the same reason
     * registration creates it for an append: so the getter never has to answer nullptr
     * for "no values were given" and leave the caller unable to tell that from "no such
     * argument". Owner is the parser that registered this Arg. */
    if (self->nargs_max > 1 && memory_empty(self->list) && self->owner != nullptr) {
        self->list = _argparse_list_create(self->owner, self->type);

        if (memory_empty(self->list)) {
            self->owner->build_failed = true;
        }
    }

    trace_log_pop();
}

void argparse_set_nargs_any(Arg *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Symmetric with argparse_set_converter's refusal of list arguments. Enforcing only
     * one direction meant the ORDER of two setter calls decided whether the rule held: a
     * converter set first and a multi-value nargs set second produced exactly the
     * combination set_converter exists to prevent, and the collection path then handed the
     * callback a null `out` - which every callback written to the documented contract
     * writes through unconditionally. */
    if (self->validate_converts) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' has a converter - a converter needs a single staged value and cannot collect", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    error_check_wrong_value(LOG_METADATA, "nargs on flag/count/bool", self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL);

    /* Refused unconditionally: parse handles FLAG and COUNT before nargs is ever read, so
     * in the shipped build this was a silent no-op - the declared arity simply never
     * happened, with nothing saying why. */
    if (self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: nargs on '%s' - a flag, count, or bool takes no value list", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->nargs_min = 0;
    self->nargs_max = ARGPARSE_NARGS_UNBOUNDED;

    /* This is where an argument BECOMES list-bearing (_argparse_assign_one collects
     * whenever nargs_max > 1), so the list is created here for the same reason
     * registration creates it for an append: so the getter never has to answer nullptr
     * for "no values were given" and leave the caller unable to tell that from "no such
     * argument". Owner is the parser that registered this Arg. */
    if (self->nargs_max > 1 && memory_empty(self->list) && self->owner != nullptr) {
        self->list = _argparse_list_create(self->owner, self->type);

        if (memory_empty(self->list)) {
            self->owner->build_failed = true;
        }
    }

    trace_log_pop();
}

void argparse_set_nargs_maybe(Arg *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    error_check_wrong_value(LOG_METADATA, "nargs on flag/count/bool", self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL);

    /* Refused unconditionally: parse handles FLAG and COUNT before nargs is ever read, so
     * in the shipped build this was a silent no-op - the declared arity simply never
     * happened, with nothing saying why. */
    if (self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: nargs on '%s' - a flag, count, or bool takes no value list", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->nargs_min = 0;
    self->nargs_max = 1;

    trace_log_pop();
}

void argparse_set_nargs_more(Arg *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Symmetric with argparse_set_converter's refusal of list arguments. Enforcing only
     * one direction meant the ORDER of two setter calls decided whether the rule held: a
     * converter set first and a multi-value nargs set second produced exactly the
     * combination set_converter exists to prevent, and the collection path then handed the
     * callback a null `out` - which every callback written to the documented contract
     * writes through unconditionally. */
    if (self->validate_converts) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' has a converter - a converter needs a single staged value and cannot collect", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    error_check_wrong_value(LOG_METADATA, "nargs on flag/count/bool", self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL);

    /* Refused unconditionally: parse handles FLAG and COUNT before nargs is ever read, so
     * in the shipped build this was a silent no-op - the declared arity simply never
     * happened, with nothing saying why. */
    if (self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: nargs on '%s' - a flag, count, or bool takes no value list", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->nargs_min = 1;
    self->nargs_max = ARGPARSE_NARGS_UNBOUNDED;

    /* This is where an argument BECOMES list-bearing (_argparse_assign_one collects
     * whenever nargs_max > 1), so the list is created here for the same reason
     * registration creates it for an append: so the getter never has to answer nullptr
     * for "no values were given" and leave the caller unable to tell that from "no such
     * argument". Owner is the parser that registered this Arg. */
    if (self->nargs_max > 1 && memory_empty(self->list) && self->owner != nullptr) {
        self->list = _argparse_list_create(self->owner, self->type);

        if (memory_empty(self->list)) {
            self->owner->build_failed = true;
        }
    }

    trace_log_pop();
}

void argparse_set_nargs_range(Arg *const self, U32 const min, U32 const max) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Symmetric with argparse_set_converter's refusal of list arguments. Enforcing only
     * one direction meant the ORDER of two setter calls decided whether the rule held: a
     * converter set first and a multi-value nargs set second produced exactly the
     * combination set_converter exists to prevent, and the collection path then handed the
     * callback a null `out` - which every callback written to the documented contract
     * writes through unconditionally.
     *
     * Gated on the RESULT, as in argparse_set_nargs: a range whose maximum is one collects
     * nothing, so it is a no-op beside a converter rather than a conflict. */
    if (self->validate_converts && max > 1) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' has a converter - a converter needs a single staged value and cannot collect", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    error_check_wrong_value(LOG_METADATA, "nargs on flag/count/bool", self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL);

    /* Refused unconditionally: parse handles FLAG and COUNT before nargs is ever read, so
     * in the shipped build this was a silent no-op - the declared arity simply never
     * happened, with nothing saying why. */
    if (self->kind == _ARG_KIND_FLAG || self->kind == _ARG_KIND_COUNT || self->type == ARG_BOOL) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: nargs on '%s' - a flag, count, or bool takes no value list", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    error_check_wrong_value(LOG_METADATA, "min > max", min > max);

    /* Refused unconditionally: STORED, inverted bounds make every user value fail as
     * "out of range" - a registration bug reported as a user error, the polarity
     * inversion this module's redesign existed to remove. */
    if (min > max) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: inverted range (min > max) on '%s'", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->nargs_min = min;
    self->nargs_max = max;

    /* This is where an argument BECOMES list-bearing (_argparse_assign_one collects
     * whenever nargs_max > 1), so the list is created here for the same reason
     * registration creates it for an append: so the getter never has to answer nullptr
     * for "no values were given" and leave the caller unable to tell that from "no such
     * argument". Owner is the parser that registered this Arg. */
    if (self->nargs_max > 1 && memory_empty(self->list) && self->owner != nullptr) {
        self->list = _argparse_list_create(self->owner, self->type);

        if (memory_empty(self->list)) {
            self->owner->build_failed = true;
        }
    }

    trace_log_pop();
}

void argparse_set_range_f(Arg *const self, FSize const min, FSize const max) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Unconditional, not error_check_wrong_value: that check's BODY compiles out of the
     * shipping build, so a mistyped default was stored anyway - and the union is read back
     * through the argument's declared type. Writing an ISize default onto an ARG_STRING
     * argument left _argparse_compose_help handing value.as_raw, an integer reinterpreted
     * as a pointer, to a %s on the very first --help. */
    if (self->type != ARG_NUMBER_F) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' is not a floating-point argument", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    error_check_wrong_value(LOG_METADATA, "min > max", min > max);

    /* Refused unconditionally: STORED, inverted bounds make every user value fail as
     * "out of range" - a registration bug reported as a user error, the polarity
     * inversion this module's redesign existed to remove. */
    if (min > max) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: inverted range (min > max) on '%s'", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->has_range = true;
    self->range_min.as_f = (FSize) min;
    self->range_max.as_f = (FSize) max;

    trace_log_pop();
}

void argparse_set_range_i(Arg *const self, ISize const min, ISize const max) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Unconditional, not error_check_wrong_value: that check's BODY compiles out of the
     * shipping build, so a mistyped default was stored anyway - and the union is read back
     * through the argument's declared type. Writing an ISize default onto an ARG_STRING
     * argument left _argparse_compose_help handing value.as_raw, an integer reinterpreted
     * as a pointer, to a %s on the very first --help. */
    if (self->type != ARG_NUMBER_I) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' is not a signed integer argument", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    error_check_wrong_value(LOG_METADATA, "min > max", min > max);

    /* Refused unconditionally: STORED, inverted bounds make every user value fail as
     * "out of range" - a registration bug reported as a user error, the polarity
     * inversion this module's redesign existed to remove. */
    if (min > max) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: inverted range (min > max) on '%s'", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->has_range = true;
    self->range_min.as_i = (ISize) min;
    self->range_max.as_i = (ISize) max;

    trace_log_pop();
}

void argparse_set_range_u(Arg *const self, USize const min, USize const max) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* Unconditional, not error_check_wrong_value: that check's BODY compiles out of the
     * shipping build, so a mistyped default was stored anyway - and the union is read back
     * through the argument's declared type. Writing an ISize default onto an ARG_STRING
     * argument left _argparse_compose_help handing value.as_raw, an integer reinterpreted
     * as a pointer, to a %s on the very first --help. */
    if (self->type != ARG_NUMBER_U) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' is not an unsigned integer argument", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    error_check_wrong_value(LOG_METADATA, "min > max", min > max);

    /* Refused unconditionally: STORED, inverted bounds make every user value fail as
     * "out of range" - a registration bug reported as a user error, the polarity
     * inversion this module's redesign existed to remove. */
    if (min > max) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: inverted range (min > max) on '%s'", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->has_range = true;
    self->range_min.as_u = (USize) min;
    self->range_max.as_u = (USize) max;

    trace_log_pop();
}

void argparse_set_required(Arg *const self, bool const required) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    /* A positional's requiredness comes from its nargs, and the missing-positional
     * check never consults this flag - so setting it here changed nothing while
     * reading as though it had. Refuse loudly rather than accept a no-op. */
    if (self->kind == _ARG_KIND_POSITIONAL) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA, "argparse: '%s' is a positional - its requiredness comes from nargs, not from set_required", _argparse_display_name(self));

        if (self->owner != nullptr) {
            self->owner->build_failed = true;
        }

        trace_log_pop();

        return;
    }

    self->required = required;

    trace_log_pop();
}

void argparse_set_subcommand_required(ArgParser *const self, bool const required) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Same as the Arg setters: argparse_new and argparse_alloc_new can answer nullptr,
     * and the check below evaluates its argument in every build. The construction that
     * failed is what reports; this only has to survive. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    self->subcommand_required = required;

    trace_log_pop();
}

void argparse_set_usage(ArgParser *const self, char const *const usage) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Same as the Arg setters: argparse_new and argparse_alloc_new can answer nullptr,
     * and the check below evaluates its argument in every build. The construction that
     * failed is what reports; this only has to survive. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    error_check_null(LOG_METADATA, "usage", (void*) usage);

    self->usage = usage;

    trace_log_pop();
}

void argparse_set_validator(Arg *const self, FpArgValidate const validate, void *const user) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* Refused BEFORE any dereference, including the one inside the next check's
     * ARGUMENT: error_check_* are functions, so that argument is evaluated in every
     * build while the check body is not. A null Arg became reachable when the
     * registration functions gained a nullptr return, and the idiomatic caller chains
     * straight into a setter. Nothing is reported here - the registration that
     * answered nullptr already set build_failed, and parse surfaces it once. */
    if (self == nullptr) {
        trace_log_pop();

        return;
    }

    error_check_null(LOG_METADATA, "validate", (void*) validate);

    self->validate      = validate;
    self->validate_user = user;

    /* The two setters are role-exclusive. Leaving the flag set meant a validator written
     * for the normalising role ran in CONVERTER mode, where the built-in parse is skipped -
     * so a callback registered to TIGHTEN a check instead loosened it, accepting an
     * unparseable token and committing the default. */
    self->validate_converts = false;

    trace_log_pop();
}

char* argparse_subcommand(ArgParser const *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    /* nullptr = no subcommand chosen, which is also the honest answer for a parser that
     * never existed. The error_check above is the debug abort. */
    if (memory_empty((void*) self)) {
        trace_log_pop();

        return nullptr;
    }

    char const *const value = memory_empty(self->chosen) ? nullptr : self->chosen->name;

    trace_log_pop();

    return (char*) value;
}

ArgParser* argparse_subparser_add(ArgParser *const self, char const *const name, char const *const help) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "name", (void*) name);

    /* _argparse_positional_count walks self->args, and it does so inside a check
     * ARGUMENT - which is evaluated in every build, including the one that ships. */
    if (memory_empty((void*) self)) {
        trace_log_pop();

        return nullptr;
    }

    error_check_wrong_value(LOG_METADATA, "subcommand on a parser with positionals", _argparse_positional_count(self) > 0);

    /* The mirror of argparse_positional's refusal, for the same shipped-build reason. */
    if (_argparse_positional_count(self) > 0) {
        log_message_2(LOG_LEVEL_ERROR, LOG_METADATA,
            "argparse: subcommand '%s' on a parser with positionals - the two contend for the same tokens", memory_empty((void*) name) ? "(unnamed)" : name);

        self->build_failed = true;

        trace_log_pop();

        return nullptr;
    }

    _argparse_grow_subparsers(self);

    /* grow reports a refused arena by leaving the capacity alone, exactly as
     * _argparse_add checks. Without this re-read the store below lands one
     * element past the pointer array - or through null on the first subcommand -
     * and subparsers_size then claims an element the array does not own, which
     * every later walk (including _argparse_free) would follow. */
    if (self->subparsers_size >= self->subparsers_capacity) {
        self->build_failed = true;

        trace_log_pop();

        return nullptr;
    }

#ifdef ARENA_IMPLEMENTATION
    ArgParser *const child = _argparse_new(name, help, self->allocator);
#else
    ArgParser *const child = _argparse_new(name, help);
#endif // ARENA_IMPLEMENTATION

    /* _argparse_new answers null on the same refused arena. */
    if (memory_empty((void*) child)) {
        self->build_failed = true;

        trace_log_pop();

        return nullptr;
    }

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

    /* Refused unconditionally, silently: a null parser here is a chained refused
     * registration, and the refusal that produced it already set the parent's
     * build_failed - parse reports it once. The error_check above is the debug abort. */
    if (memory_empty((void*) self)) {
        trace_log_pop();

        return;
    }

    self->handler = handler;

    trace_log_pop();
}

void argparse_version(ArgParser *const self, char const *const version) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "version", (void*) version);

    /* Refused unconditionally, silently: a null parser here is a chained refused
     * registration, and the refusal that produced it already set the parent's
     * build_failed - parse reports it once. The error_check above is the debug abort. */
    if (memory_empty((void*) self)) {
        trace_log_pop();

        return;
    }

    self->version = version;

    trace_log_pop();
}