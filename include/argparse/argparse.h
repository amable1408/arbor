/*
 * argparse.h - Command-line argument parser for the CFW framework.
 *
 * Features:
 *   - Builder-style parser: construct a parser, register options/flags/counts, repeatable
 *     (append) options, and positionals, then parse argv.
 *   - Token syntax: short (-o val / -oval), combined short flags (-xvf), long
 *     (--opt val / --opt=val), the "--" terminator, and negative-number values.
 *   - Variable arity (nargs): exactly N, a range, '?' (0 or 1), '*' (0+), '+' (1+). A
 *     multi-value argument collects into a typed list; at most one variadic positional is
 *     allowed and fixed positional counts are reserved deterministically around it.
 *   - Typed values (string / ISize / USize / FSize / bool) with strict conversion, scalar
 *     getters (raw / str / string / number_*), and list getters (AL_*).
 *   - Choices, numeric ranges, and custom validators; per-argument defaults; required
 *     toggles; environment-variable fallback with source tracking (arg_source).
 *   - Nested subcommands (subparsers) with query and handler-dispatch styles; help groups
 *     and mutually-exclusive sets.
 *   - Automatic -h/--help (with choices/defaults/env shown), --version, and unambiguous
 *     long-option/command abbreviation.
 *
 * Usage Examples:
 *   @code
 *   ArgParser *parser = argparse_new("build", "Compile a project");
 *   argparse_count(parser, "-v", "--verbose", "Increase verbosity");
 *   Arg *inc = argparse_append(parser, "-I", "--include", ARG_STRING, "Add an include dir");
 *   Arg *src = argparse_positional(parser, "src", ARG_STRING, "Source files");
 *   argparse_set_nargs_more(src);   // '+'
 *   argparse_positional(parser, "out", ARG_STRING, "Output file");
 *
 *   ArgParseResult const result = argparse_parse(parser, argc, argv);
 *   if (result != ARGPARSE_OK) {
 *       argparse_delete(&parser);
 *       return argparse_exit_code(result);
 *   }
 *
 *   AL_Str const *dirs = argparse_get_list_str(parser, "include");
 *   argparse_delete(&parser);
 *   @endcode
 *
 * Error Handling:
 *   - Programmer misuse (null receiver, an unknown getter name, a wrong-type read, two
 *     variadic positionals, a list/nargs on a bool, an inverted range) is REFUSED
 *     UNCONDITIONALLY: the call logs, sets the parser's sticky build_failed, and returns,
 *     and argparse_parse reports the mis-built parser once as ARGPARSE_ERROR_ALLOCATION.
 *     Under ERROR_CHECK_ENABLED the same misuse ADDITIONALLY aborts with a diagnosed
 *     message - but the abort is the debug convenience, not the contract; the refusal is
 *     what the build arbor and vestigo ship actually does.
 *   - End-user input errors are reported through ArgParseResult and never abort; the
 *     message is available from argparse_error_message. Help requests are the non-error
 *     ARGPARSE_EXIT_HELP outcome of the same enum.
 *
 * Thread Safety:
 *   - Not thread-safe: a parser is single-threaded mutable state. Synchronize externally
 *     if shared across threads.
 *
 * Memory Management:
 *   - argparse_new allocates on the heap; free it with argparse_delete.
 *   - argparse_alloc_new allocates from the given arena; the arena owner frees the
 *     storage and argparse_delete then only clears the caller's pointer.
 *   - NAMES ARE BORROWED, NEVER COPIED. Every name, help string and metavar an argument
 *     carries is a pointer into caller memory, so the parser owns no strings and frees
 *     none. This is a deliberate, load-bearing invariant rather than an accident: it is
 *     what lets the teardown be a flat walk with no per-field ownership logic, and what
 *     lets an arena-backed parser release everything at once. Features that would require
 *     the parser to own even ONE string have been declined on this basis - which is why
 *     argparse_flag_negatable takes the negative spelling from the caller instead of
 *     deriving "--no-X" from the positive one. Anything stored on an Arg must outlive the
 *     parser; string literals and argv both qualify.
 *   - Parsed values are likewise views into argv, with ONE exception: the list-collecting
 *     kinds (argparse_append, and any argument given an nargs above one) COPY each value
 *     into the typed list they own, and that list is freed with the parser.
 *   - Getter return values point into that memory or an internal buffer and must be
 *     treated as read-only, except argparse_get_string / argparse_alloc_get_string, which
 *     return an owned copy, and argparse_new_list_raw, which allocates an array the caller
 *     releases with argparse_delete_list_raw.
 *
 * Performance Characteristics:
 *   - Construction is O(1); registration and name lookup are linear in the argument count.
 *
 * Dependencies:
 *   - <stdarg.h> for the error formatter; <console/console.h> for terminal width and the
 *     stdio surface used by help output; the container headers for the list element types
 *     (which chain char/str for allocation, framework types, diagnostics, and strict
 *     numeric parsing).
 *
 * See argparse.c for implementation details.
 */

#ifndef ARGPARSE_ARGPARSE_H
#define ARGPARSE_ARGPARSE_H

/*==============================================================================
 * MARK: - Includes
 *============================================================================*/

#include <stdarg.h>
// Needed only by the .c (getenv, twice); kept here so the module's includes stay visible in
// one place, per the header-carries-the-manifest convention - not because any declaration
// below uses it.
#include <stdlib.h>

#include <console/console.h>
#include <container/arrayList/al_f64.h>
#include <container/arrayList/al_i64.h>
#include <container/arrayList/al_str.h>
#include <container/arrayList/al_u64.h>
#include <container/arrayList/al_void.h>
#include <container/string/string.h>
#include <file/file.h>

/*==============================================================================
 * MARK: - Constants
 *============================================================================*/

#define ARGPARSE_ERROR_MESSAGE_SIZE 256
#define ARGPARSE_NARGS_UNBOUNDED ((U32) -1)

/*==============================================================================
 * MARK: - Types
 *============================================================================*/

/**
 * @brief Value type an argument parses into.
 */
typedef enum ArgType : U32 {
    ARG_STRING,
    ARG_NUMBER_I,
    ARG_NUMBER_U,
    ARG_NUMBER_F,
    ARG_BOOL
} ArgType;

/**
 * @brief Outcome of a parse: OK to run, an exit signal (help/version), or a specific error.
 */
typedef enum ArgParseResult : U32 {
    ARGPARSE_OK,
    ARGPARSE_EXIT_HELP,
    ARGPARSE_EXIT_VERSION,
    ARGPARSE_ERROR_UNKNOWN_OPTION,
    ARGPARSE_ERROR_MISSING_VALUE,
    ARGPARSE_ERROR_BAD_VALUE,
    ARGPARSE_ERROR_MISSING_REQUIRED,
    ARGPARSE_ERROR_UNEXPECTED_POSITIONAL,
    ARGPARSE_ERROR_INVALID_CHOICE,
    ARGPARSE_ERROR_AMBIGUOUS_OPTION,
    ARGPARSE_ERROR_MUTUALLY_EXCLUSIVE,
    /* Appended, not inserted: the existing values keep their numbers. Raised when
     * the parser's arena declines a borrow - al_*_alloc_new_1 answers null on a
     * refused arena rather than writing a struct through it, so the collection
     * list for a repeatable argument cannot be created. */
    ARGPARSE_ERROR_ALLOCATION
} ArgParseResult;

/**
 * @brief A titled help section that arguments can be assigned to (help-only, no semantics).
 */
typedef struct ArgGroup {
    char const *title;        /**< Section title shown in help. */
    char const *description;  /**< Optional section description, or nullptr. */
} ArgGroup;

/**
 * @brief A mutually-exclusive set: at most one member may be given (exactly one if required).
 */
typedef struct ArgExclusive {
    bool required;            /**< Whether exactly one member must be given. */
} ArgExclusive;

/**
 * @brief Where an argument's value came from (CLI beats env beats default).
 */
typedef enum ArgSource : U32 {
    ARG_SOURCE_DEFAULT,
    ARG_SOURCE_CLI,
    ARG_SOURCE_ENV
} ArgSource;

/**
 * @brief A single registered argument.
 *
 * Fields are framework-internal; use the argparse_* / arg_* API rather than reading
 * them directly.
 */
typedef struct Arg Arg;

/**
 * @brief A parsed scalar value, interpreted according to the argument's ArgType.
 *
 * Named rather than anonymous so a conversion can build one locally and commit it only
 * once the constraints pass: writing straight into the Arg meant a REJECTED value had
 * already overwritten the default, leaving the post-failure state a lie.
 */
typedef union ArgValue {
    ISize       as_i;
    USize       as_u;
    FSize       as_f;
    bool        as_bool;
    char const *as_raw;
} ArgValue;

/**
 * @brief Custom value validator, in either of two roles.
 *
 * Registered with argparse_set_validator, argparse has ALREADY parsed the token into the
 * argument's declared type before this runs, and @p out holds that parsed value; writing to
 * it normalises (fold a sign, clamp, canonicalise), and the callback cannot accept text the
 * built-in parser rejected, because such a token never reaches it.
 *
 * Registered with argparse_set_converter, this callback OWNS conversion: argparse does not
 * parse first, @p value is the raw token, and whatever is written to @p out is what gets
 * stored. That is the role for byte counts, durations and other syntax the built-in parsers
 * do not know.
 *
 * @param arg The argument being validated.
 * @param value The raw token being checked.
 * @param user Caller-supplied context registered with the setter (may be nullptr).
 * @param out Staged value to write, or NULLPTR on the list-collection path - a callback that
 *        writes MUST check it first. A CONVERTER never sees a null: the converter and nargs
 *        setters refuse that combination in both directions, so the promise is enforced
 *        rather than merely stated. A normalising validator on a list argument does see one.
 * @param message Optional out-param for a failure HINT (leave untouched for the default).
 *        Composed by the library into "invalid value '<token>' for '<name>': <hint>", so the
 *        callback should not repeat the flag name or the token - just the reason. THE POINTED-AT
 *        TEXT MUST OUTLIVE THE CALLBACK'S RETURN: it is read after the callback exits, so a
 *        stack-local formatted buffer dangles - use a string literal, or storage owned by the
 *        `user` context.
 * @return true if the value is acceptable.
 */
typedef bool (*FpArgValidate)(Arg const *const arg, char const *const value, void *const user, ArgValue *const out, char const **const message);

/**
 * @brief Command-line argument parser (forward declaration for FpArgHandler).
 */
typedef struct ArgParser ArgParser;

/**
 * @brief Subcommand handler invoked by argparse_dispatch.
 * @param self The matched subparser.
 * @param context Caller-supplied application state (may be nullptr).
 * @return A process-style exit code.
 */
typedef I32 (*FpArgHandler)(ArgParser *const self, void *const context);

struct Arg {
    char const *name_short;   /**< Short form, e.g. "-v", or nullptr. */
    char const *name_long;    /**< Long form, e.g. "--verbose", or nullptr. */
    char const *name_negative; /**< Negative spelling of a negatable flag, e.g. "--no-lines", or nullptr. */
    char const *dest;         /**< Lookup key: long minus dashes, else short, else positional name. */
    char const *help;         /**< Help text, or nullptr. */
    char const *metavar;      /**< Help value placeholder override; nullptr derives from dest. */
    char const *env;          /**< Environment variable fallback, or nullptr. */
    char const *const *choices; /**< NULL-terminated array of allowed values, or nullptr. */
    FpArgValidate validate;   /**< Custom validator, or nullptr. */
    void         *validate_user; /**< Context passed to the validator, or nullptr. */
    ArgGroup     *group;      /**< Help section this argument belongs to, or nullptr. */
    ArgExclusive *exclusive;  /**< Mutually-exclusive set this argument belongs to, or nullptr. */
    ArgType     type;         /**< Value type. */
    U32         kind;         /**< Internal argument kind (option / flag / count / append / positional). */
    ArgSource   source;       /**< Where the resolved value came from. */
    U32         nargs_min;    /**< Minimum values consumed (default 1). */
    U32         nargs_max;    /**< Maximum values consumed (default 1; ARGPARSE_NARGS_UNBOUNDED for * / +). */
    ArgValue    range_min;    /**< Lower bound when has_range, in the argument's own type. */
    ArgValue    range_max;    /**< Upper bound when has_range, in the argument's own type. */
    bool        validate_converts; /**< Whether `validate` OWNS conversion (argparse_set_converter). */
    bool        has_range;    /**< Whether a numeric range constraint is set. */
    bool        has_default;  /**< Whether a default value has been set (distinguishes an unset default-0). */
    bool        required;     /**< Whether an optional argument must be provided. */
    bool        is_set;       /**< Whether the value was provided (CLI or env). */
    ArgParser  *owner;        /**< Parser that registered this argument; how a setter reports a refusal. */
    void       *list;         /**< Typed list (AL_Str/AL_I64/AL_U64/AL_F64) for multi-value args; nullptr otherwise. */
    ArgValue    value;        /**< Scalar parsed value (or default), interpreted by type. */
};

/**
 * @brief Command-line argument parser.
 *
 * Fields are framework-internal; use the argparse_* API rather than reading them directly.
 */
struct ArgParser {
    char const  *prog;                               /**< Program name (nullptr -> derived from argv[0] at parse). */
    char const  *name;                               /**< Subcommand keyword (nullptr for the root parser). */
    char const  *description;                        /**< One-line description shown in help (nullptr -> omitted). */
    char const  *epilog;                             /**< Trailing help text (nullptr -> omitted). */
    Arg        **args;                               /**< Growable array of Arg pointers (stable handles). */
    USize        args_size;                          /**< Number of registered arguments. */
    USize        args_capacity;                      /**< Capacity of the args array. */
    ArgParser  **subparsers;                         /**< Growable array of child parsers. */
    USize        subparsers_size;                    /**< Number of registered subparsers. */
    USize        subparsers_capacity;                /**< Capacity of the subparsers array. */
    AL_Void      groups;                             /**< Growable list of ArgGroup* help groups. */
    AL_Void      exclusives;                         /**< Growable list of ArgExclusive* mutually-exclusive sets. */
    ArgParser   *chosen;                             /**< Subparser selected during parsing, or nullptr. */
    ArgParser   *parent;                             /**< Parent parser for a subparser, or nullptr for the root. */
    FpArgHandler handler;                            /**< Handler invoked by argparse_dispatch, or nullptr. */
    char const  *version;                            /**< --version text, or nullptr (disabled). */
    char const  *usage;                              /**< Usage-line override, or nullptr (generated). */
    bool         subcommand_required;                /**< Whether a subcommand must be given. */
    bool         allow_abbrev;                       /**< Whether unambiguous long-option/command prefixes match. */
    bool         add_help;                           /**< Whether -h/--help is auto-handled. */
    bool         color;                              /**< Colorize help output when the stream is a terminal. */
    /**
     * @brief Sticky: a registration or setter call was refused, so the parser is not as declared.
     *
     * The registration functions can answer nullptr (a refused arena, a malformed name), and the
     * idiomatic caller chains straight into a setter - `argparse_arg_required(argparse_flag(...),
     * true)` - so asking every call site to null-check is asking for something no caller writes,
     * and none did: arbor makes 40 registration calls and checks none. Instead every refusal sets
     * this, and argparse_parse reports it once as ARGPARSE_ERROR_ALLOCATION. A caller that already
     * tests the parse result gets the report for free.
     *
     * Set UNCONDITIONALLY, never through error_check_*: those compile out in exactly the build
     * that ships, which is the whole reason this flag exists.
     */
    bool         build_failed;
    /**
     * @brief Sticky: argparse_parse has already run on this parser.
     *
     * One-shot was always the documented contract; nothing enforced it, so a second
     * call double-counted count flags and appended to lists that still held the first
     * run's values, returning ARGPARSE_OK either way.
     */
    bool         parsed;
    char         error_message[ARGPARSE_ERROR_MESSAGE_SIZE]; /**< Last error, formatted on failure. */
    /**
     * @brief A registered SHORT option itself looks like a negative number (`-1`, `-0`).
     *
     * Python's conditional lexing rule: a negative-shaped token (`-5`, `-.5`) reads as a
     * VALUE only while this is false. Registering a digit short flips the whole parser to
     * option-first lexing for such tokens - opt-in by construction, since a parser that
     * never registers one keeps the value reading, and `--` still escapes either way. The
     * cost is Python's own: with a digit short registered, a bare negative positional needs
     * `--` before it.
     */
    bool         has_negative_number_shorts;
#ifdef ARENA_IMPLEMENTATION
    Arena       *allocator;                          /**< Backing arena, or nullptr when heap-allocated. */
#endif // ARENA_IMPLEMENTATION
};

/*==============================================================================
 * MARK: - API
 *============================================================================*/

/**
 * @brief Report whether the user provided an argument (as opposed to falling back).
 * @param self Argument handle returned by a registration call. Must not be nullptr.
 * @return true if the argument was seen during parsing.
 */
bool arg_is_set(Arg const *const self);

/**
 * @brief Report where an argument's resolved value came from.
 * @param self Argument handle. Must not be nullptr.
 * @return ARG_SOURCE_CLI, ARG_SOURCE_ENV, or ARG_SOURCE_DEFAULT.
 */
ArgSource arg_source(Arg const *const self);

#ifdef ARENA_IMPLEMENTATION
/**
 * @brief Read a string-typed argument as a String copy allocated from an arena.
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_STRING.
 * @param allocator Arena to allocate the copy from. Must not be nullptr.
 * @return An owned String (empty when the argument is absent).
 */
String argparse_alloc_get_string(ArgParser const *const self, char const *const name, Arena *const allocator);

/**
 * @brief Create a parser allocated from the given arena.
 * @param prog Program name (nullptr -> derived from argv[0] at parse time).
 * @param description One-line description for help (may be nullptr).
 * @param allocator Arena to allocate from. Must not be nullptr.
 * @return New parser owned by the arena; clear the pointer with argparse_delete.
 * @note Answers nullptr when the arena REFUSES the borrow. This is THE arena
 *         constructor, so that is its primary failure mode - check the result
 *         before chaining into any argparse_* call, which would otherwise trip
 *         its own error_check_null and abort.
 */
ArgParser* argparse_alloc_new(char const *const prog, char const *const description, Arena *const allocator);
#endif // ARENA_IMPLEMENTATION

/**
 * @brief Register a repeatable option; each occurrence appends one value to a typed list.
 * @param self Parser. Must not be nullptr.
 * @param name_short Short form (e.g. "-I") or nullptr.
 * @param name_long Long form (e.g. "--include") or nullptr.
 * @param type Value type (must not be ARG_BOOL).
 * @param help Help text (may be nullptr).
 * @return The registered argument handle.
 * @note Answers nullptr when the parser's arena REFUSES the borrow, and also on a
 *         duplicate dest, a duplicate short name, or an all-null name set. The whole
 *         registration family degrades that way rather than aborting. Chaining straight
 *         into argparse_set_* is safe: every setter refuses a null Arg, and the
 *         registration that answered nullptr already marked the parser failed, so
 *         argparse_parse reports it once rather than each setter complaining.
 */
Arg* argparse_append(ArgParser *const self, char const *const name_short, char const *const name_long, ArgType const type, char const *const help);

/* Two properties worth knowing that the function list does not advertise:
 *   - APPEND vs EXTEND is one registration, not two: a repeated `-I x -I y` appends per
 *     occurrence, and an nargs above one on the same argument extends per occurrence -
 *     Python's two actions collapse into argparse_append + argparse_set_nargs.
 *   - Parsing is ALREADY INTERMIXED: options and positionals may interleave freely
 *     (`prog a -v b`), which Python only offers through a separate parse_intermixed_args
 *     entry point. No flag enables it; it is the only mode. */

/**
 * @brief Register a counting flag (e.g. -vvv yields 3). Read the total with argparse_get_number_u.
 * @param self Parser. Must not be nullptr.
 * @param name_short Short form (e.g. "-v") or nullptr.
 * @param name_long Long form (e.g. "--verbose") or nullptr.
 * @param help Help text (may be nullptr).
 * @return The registered argument handle.
 * @note Answers nullptr when the parser's arena REFUSES the borrow, and also on a
 *         duplicate dest, a duplicate short name, or an all-null name set. The whole
 *         registration family degrades that way rather than aborting. Chaining straight
 *         into argparse_set_* is safe: every setter refuses a null Arg, and the
 *         registration that answered nullptr already marked the parser failed, so
 *         argparse_parse reports it once rather than each setter complaining.
 */
Arg* argparse_count(ArgParser *const self, char const *const name_short, char const *const name_long, char const *const help);

/**
 * @brief Destroy a parser and clear the caller's pointer.
 * @param self Address of the parser pointer. Must not be nullptr, nor point to nullptr.
 * @note Heap parsers (and their value lists) are freed; arena parsers are left to the
 *       arena owner (only the caller's pointer is cleared).
 */
void argparse_delete(ArgParser **const self);

/**
 * @brief Release an array returned by argparse_new_list_raw.
 * @param list Array to free, or nullptr (ignored).
 */
void argparse_delete_list_raw(char **const list);

/**
 * @brief Invoke the matched subcommand's handler after a successful parse.
 * @param self Root parser. Must not be nullptr.
 * @param context Application state passed to the handler (may be nullptr).
 * @return The handler's return value, or 0 when no subcommand or handler is set.
 */
I32 argparse_dispatch(ArgParser const *const self, void *const context);

/**
 * @brief Return the message describing the most recent parse error.
 * @param self Parser. Must not be nullptr.
 * @return Read-only, NUL-terminated message ("" when no error has occurred), or NULLPTR
 *         when self is itself null - a chained refused constructor - since a fabricated ""
 *         would print as a no-error. Do not free.
 */
char* argparse_error_message(ArgParser const *const self);

/**
 * @brief Create a mutually-exclusive set; assign members with argparse_set_exclusive.
 * @param self Parser. Must not be nullptr.
 * @param required Whether exactly one member must be given.
 * @return The set handle (freed together with the parser).
 * @note Answers nullptr when the parser's arena REFUSES the borrow, and also on a
 *         duplicate dest, a duplicate short name, or an all-null name set. The whole
 *         registration family degrades that way rather than aborting. Chaining straight
 *         into argparse_set_* is safe: every setter refuses a null Arg, and the
 *         registration that answered nullptr already marked the parser failed, so
 *         argparse_parse reports it once rather than each setter complaining.
 */
ArgExclusive* argparse_exclusive_add(ArgParser *const self, bool const required);

/**
 * @brief Map a parse result to a process exit code (help/version -> 0, errors -> 2).
 * @param result A result returned by argparse_parse.
 * @return Suggested exit code.
 */
I32 argparse_exit_code(ArgParseResult const result);

/**
 * @brief Register a boolean flag (present -> true).
 * @param self Parser. Must not be nullptr.
 * @param name_short Short form (e.g. "-v") or nullptr.
 * @param name_long Long form (e.g. "--verbose") or nullptr.
 * @param help Help text (may be nullptr).
 * @return The registered argument handle.
 * @note Answers nullptr when the parser's arena REFUSES the borrow, and also on a
 *         duplicate dest, a duplicate short name, or an all-null name set. The whole
 *         registration family degrades that way rather than aborting. Chaining straight
 *         into argparse_set_* is safe: every setter refuses a null Arg, and the
 *         registration that answered nullptr already marked the parser failed, so
 *         argparse_parse reports it once rather than each setter complaining.
 */
Arg* argparse_flag(ArgParser *const self, char const *const name_short, char const *const name_long, char const *const help);

/**
 * @brief Register a boolean flag that has both a positive and a negative spelling.
 *
 * Both spellings resolve to the same destination, so `--lines` stores true and
 * `--no-lines` stores false, and the last one on the command line wins. Either spelling
 * may be abbreviated exactly as any other long option can.
 *
 * The negative name is supplied rather than derived from the positive one: every name in
 * this module is borrowed from the caller and never copied, and deriving `--no-X` would
 * require the parser to own one allocated string.
 *
 * @param self Parser to register with.
 * @param name_short Short form, e.g. "-l", or nullptr.
 * @param name_long Positive long form, e.g. "--lines". Required.
 * @param name_negative Negative long form, e.g. "--no-lines". Required.
 * @param help Help text, or nullptr.
 * @param value_default Value taken when neither spelling appears.
 * @note The dest derives from the POSITIVE form: register --lines/--no-lines and read
 *       "lines". More generally this module's dest keeps the long name's own hyphens
 *       ("--dry-run" reads back as "dry-run") where Python would rewrite to underscores
 *       (dry_run) - a deliberate divergence, since a C caller passes the same literal to
 *       registration and getter and never touches an attribute namespace.
 * @return The registered argument, or nullptr if the parser or either required name was
 *         null - in which case the parser is marked failed and argparse_parse reports it.
 * @note Both names must outlive the parser; neither is copied.
 */
Arg* argparse_flag_negatable(ArgParser *const self,
    char const *const name_short, char const *const name_long, char const *const name_negative, char const *const help, bool const value_default);

/**
 * @brief Read a bool-typed argument by name (leading dashes are ignored).
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_BOOL.
 * @return The parsed value, or false if absent.
 */
bool argparse_get_bool(ArgParser const *const self, char const *const name);

/**
 * @brief Read an FSize-typed multi-value argument by name as a list.
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_NUMBER_F.
 * @return The list, or nullptr if no such argument is registered or it is not of this
 *         type. A registered list argument that collected nothing answers an EMPTY list,
 *         not nullptr, so a caller need not tell those two cases apart. Do not free.
 */
AL_F64* argparse_get_list_number_f(ArgParser const *const self, char const *const name);

/**
 * @brief Read an ISize-typed multi-value argument by name as a list.
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_NUMBER_I.
 * @return The list, or nullptr if no such argument is registered or it is not of this
 *         type. A registered list argument that collected nothing answers an EMPTY list,
 *         not nullptr, so a caller need not tell those two cases apart. Do not free.
 */
AL_I64* argparse_get_list_number_i(ArgParser const *const self, char const *const name);

/**
 * @brief Read a USize-typed multi-value argument by name as a list.
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_NUMBER_U.
 * @return The list, or nullptr if no such argument is registered or it is not of this
 *         type. A registered list argument that collected nothing answers an EMPTY list,
 *         not nullptr, so a caller need not tell those two cases apart. Do not free.
 */
AL_U64* argparse_get_list_number_u(ArgParser const *const self, char const *const name);

/**
 * @brief Read a string-typed multi-value argument by name as a list of views.
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_STRING.
 * @return The list, or nullptr if no such argument is registered or it is not of this
 *         type. A registered list argument that collected nothing answers an EMPTY list,
 *         not nullptr, so a caller need not tell those two cases apart. Do not free.
 */
AL_Str* argparse_get_list_str(ArgParser const *const self, char const *const name);

/**
 * @brief Read an FSize-typed argument by name (leading dashes are ignored).
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_NUMBER_F.
 * @return The parsed value, or 0.0 if absent.
 */
FSize argparse_get_number_f(ArgParser const *const self, char const *const name);

/**
 * @brief Read an ISize-typed argument by name (leading dashes are ignored).
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_NUMBER_I.
 * @return The parsed value, or 0 if absent.
 */
ISize argparse_get_number_i(ArgParser const *const self, char const *const name);

/**
 * @brief Read a USize-typed argument by name (leading dashes are ignored).
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_NUMBER_U (or a count).
 * @return The parsed value, or 0 if absent.
 */
USize argparse_get_number_u(ArgParser const *const self, char const *const name);

/**
 * @brief Read a string-typed argument by name as a raw pointer (leading dashes ignored).
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_STRING.
 * @return Read-only pointer into argv, or nullptr if absent. Do not free.
 */
char* argparse_get_raw(ArgParser const *const self, char const *const name);

/**
 * @brief Read a string-typed argument by name as a zero-copy Str view.
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_STRING.
 * @return A Str view into argv (empty when absent). References argv; do not outlive it.
 */
Str argparse_get_str(ArgParser const *const self, char const *const name);

/**
 * @brief Read a string-typed argument by name as an owned String copy (heap).
 * @param self Parser. Must not be nullptr.
 * @param name Argument name/dest. Must be registered as ARG_STRING.
 * @return An owned String (empty when absent). Free with string_uninit / string_delete.
 */
String argparse_get_string(ArgParser const *const self, char const *const name);

/**
 * @brief Create a titled help section; assign members with argparse_set_group.
 * @param self Parser. Must not be nullptr.
 * @param title Section title. Must not be nullptr; referenced, not copied.
 * @param description Optional section description (may be nullptr; referenced).
 * @return The group handle (freed together with the parser).
 * @note Answers nullptr when the parser's arena REFUSES the borrow, and also on a
 *         duplicate dest, a duplicate short name, or an all-null name set. The whole
 *         registration family degrades that way rather than aborting. Chaining straight
 *         into argparse_set_* is safe: every setter refuses a null Arg, and the
 *         registration that answered nullptr already marked the parser failed, so
 *         argparse_parse reports it once rather than each setter complaining.
 */
ArgGroup* argparse_group_add(ArgParser *const self, char const *const title, char const *const description);

/**
 * @brief Create a heap-allocated parser.
 * @param prog Program name (nullptr -> derived from argv[0] at parse time).
 * @param description One-line description for help (may be nullptr).
 * @return New heap parser; free it with argparse_delete.
 * @note Answers nullptr when the allocator refuses. On the heap path the
 *         allocation aborts rather than declining, so this is reachable only in an
 *         arena build - but check it before chaining into any argparse_* call.
 */
ArgParser* argparse_new(char const *const prog, char const *const description);

/**
 * @brief Copy a collected string list into a NULL-terminated char** the caller owns.
 *
 * The zero-copy getters hand back the parser's own storage; this one ALLOCATES, which is
 * why it is named for it. It exists because both shipping consumers wrote the identical
 * ~45-line loop to do it, working around the same trap: an empty collected value (from
 * `-e ""`) is a Str with a null data pointer, which char_new_3 refuses, so the obvious
 * loop crashes on a legal input.
 *
 * @param self Parser to read from.
 * @param name Argument dest or long name.
 * @param refused Optional out-param, or nullptr. Set true only when the copy could not be
 *        allocated - which is how a caller tells that failure apart from an absent or empty
 *        list, since nullptr is the answer to all three.
 * @return NULL-terminated array of owned strings, or nullptr when the argument does not
 *         exist, holds no values, or could not be allocated. Release with
 *         argparse_delete_list_raw.
 * @note An empty collected value comes back as an owned "" rather than a null entry, so
 *       the array is safe to walk with strlen-style code.
 * @note A caller that ignores @p refused and treats nullptr as "absent" will run WITHOUT
 *       the values the user asked for rather than stopping - silently wrong, not failed.
 */
char** argparse_new_list_raw(ArgParser const *const self, char const *const name, bool *const refused);

/**
 * @brief Register an option that consumes value(s) (one by default; see the nargs setters).
 * @param self Parser. Must not be nullptr.
 * @param name_short Short form (e.g. "-o") or nullptr.
 * @param name_long Long form (e.g. "--output") or nullptr.
 * @param type Value type the option parses into.
 * @param help Help text (may be nullptr).
 * @return The registered argument handle.
 * @note Answers nullptr when the parser's arena REFUSES the borrow, and also on a
 *         duplicate dest, a duplicate short name, or an all-null name set. The whole
 *         registration family degrades that way rather than aborting. Chaining straight
 *         into argparse_set_* is safe: every setter refuses a null Arg, and the
 *         registration that answered nullptr already marked the parser failed, so
 *         argparse_parse reports it once rather than each setter complaining.
 */
Arg* argparse_option(ArgParser *const self, char const *const name_short, char const *const name_long, ArgType const type, char const *const help);

/**
 * @brief Parse argv against the registered arguments.
 * @param self Parser. Must not be nullptr.
 * @param argc Argument count (as received by main).
 * @param argv Argument vector (as received by main). Must not be nullptr.
 * @return ARGPARSE_OK on success, ARGPARSE_EXIT_HELP when -h/--help was seen, or an
 *         ARGPARSE_ERROR_* code (see argparse_error_message).
 * @note Parse a given parser once: counts, lists, and is_set accumulate across calls, so
 *       re-parsing the same parser is not supported (the error message is reset each call).
 */
ArgParseResult argparse_parse(ArgParser *const self, I32 const argc, char **const argv);

/**
 * @brief Register a positional argument (filled left-to-right; required by default).
 * @param self Parser. Must not be nullptr.
 * @param name Positional name (used as the lookup key and in help). Must not be nullptr.
 * @param type Value type the positional parses into.
 * @param help Help text (may be nullptr).
 * @return The registered argument handle.
 * @note Answers nullptr when the parser's arena REFUSES the borrow, and also on a
 *         duplicate dest, a duplicate short name, or an all-null name set. The whole
 *         registration family degrades that way rather than aborting. Chaining straight
 *         into argparse_set_* is safe: every setter refuses a null Arg, and the
 *         registration that answered nullptr already marked the parser failed, so
 *         argparse_parse reports it once rather than each setter complaining.
 */
Arg* argparse_positional(ArgParser *const self, char const *const name, ArgType const type, char const *const help);

/**
 * @brief Print full help (usage, description, argument sections) to a stream.
 * @param self Parser. Must not be nullptr.
 * @param stream Destination stream. Must not be nullptr.
 */
void argparse_print_help(ArgParser const *const self, FILE *const stream);

/**
 * @brief Print the one-line usage summary to a stream.
 * @param self Parser. Must not be nullptr.
 * @param stream Destination stream. Must not be nullptr.
 */
void argparse_print_usage(ArgParser const *const self, FILE *const stream);

/**
 * @brief Print a parse failure to a stream and answer the process exit code.
 *
 * The whole of the usual `if (result != ARGPARSE_OK)` epilogue, which both shipping
 * consumers had written identically: it prints nothing for the help and version exits
 * (those are successful outcomes that merely stop the run), prints `prefix: message` for
 * a real failure when a message was recorded, and returns what argparse_exit_code would.
 *
 * It does NOT delete the parser. Callers have their own teardown to run in that branch -
 * one of the two consumers also shuts its console down and frees three lists - so the
 * ordering stays theirs.
 *
 * @param self Parser whose error message is reported.
 * @param result Result returned by argparse_parse.
 * @param prefix Program name printed before the message, or nullptr to print the message alone.
 * @param stream Destination, typically stderr. Nullptr selects stderr.
 * @return The exit code for `result`, as argparse_exit_code defines it.
 */
I32 argparse_report(ArgParser const *const self, ArgParseResult const result, char const *const prefix, FILE *const stream);

/**
 * @brief Pre-size the argument and subcommand arrays.
 *
 * Purely an allocation hint; registration grows on demand regardless. Worth calling on
 * an ARENA-backed parser, where each superseded array is retained until the arena is
 * released, so repeated doubling accumulates rather than merely repeats.
 *
 * @param self Parser to size.
 * @param arguments Expected argument count, or 0 to leave that array alone.
 * @param subcommands Expected subcommand count, or 0 to leave that array alone.
 * @note A refused allocation leaves the parser usable at its current capacity; it is
 *       not an error, because registration will try again.
 */
void argparse_reserve(ArgParser *const self, USize const arguments, USize const subcommands);

/**
 * @brief Enable or disable the automatic -h/--help handling.
 * @param self Parser. Must not be nullptr.
 * @param add_help Whether -h/--help is auto-handled (default true).
 */
void argparse_set_add_help(ArgParser *const self, bool const add_help);

/**
 * @brief Enable or disable matching unambiguous long-option and command prefixes.
 * @param self Parser. Must not be nullptr.
 * @param allow_abbrev Whether prefixes match (default true).
 */
void argparse_set_allow_abbrev(ArgParser *const self, bool const allow_abbrev);

/**
 * @brief Restrict an argument to a NULL-terminated set of allowed string values.
 * @param self Argument handle. Must not be nullptr.
 * @param choices NULL-terminated array of allowed values. Must not be nullptr; referenced, not copied.
 * @note Choices compare LEXICALLY, before any conversion: "08" does not match a choice of
 *       "8" even on a numeric argument. Spell the choices the way users will type them.
 */
void argparse_set_choices(Arg *const self, char const *const *const choices);

/**
 * @brief Enable or disable colorized help output.
 * @param self Parser. Must not be nullptr.
 * @param color Whether section headers are colored when the stream is a terminal.
 * @note LIVE, not the dormant no-op this once documented: the help renderer colors section
 *       headers on a terminal, and the NO_COLOR environment variable (set, regardless of
 *       value) suppresses it - both suite-pinned.
 */
void argparse_set_color(ArgParser *const self, bool const color);

/**
 * @brief Register a callback that OWNS conversion for this argument.
 *
 * Unlike argparse_set_validator, argparse does not parse the token first: the callback
 * receives the raw text and writes the resulting value through @p out, which is what gets
 * stored. That is what lets an argument accept syntax the built-in parsers do not - a byte
 * count like "10K", a duration like "7d" - while still being read back through the typed
 * getter for its declared ArgType.
 *
 * The reason to prefer this over parsing in main() is ORDERING: a converter runs inside
 * argparse_parse, so a bad value is refused before the program has done anything. Parsing
 * afterwards has bitten this tree already - arbor validated --min-size after opening its
 * -o target, so a refusal left the user's file truncated.
 *
 * @param self Argument to convert for.
 * @param convert Conversion callback. Must not be nullptr.
 * @param user Context passed through to the callback, or nullptr.
 * @note Declare the argument as the type the CONVERTED value has, not the type its text
 *       looks like: a "10K" byte count is an ARG_NUMBER_U whose converter yields 10240.
 * @note A range constraint is compared against the CONVERTED value, so the bound is
 *       written in converted units.
 * @note Refused on a list-collecting argument (argparse_append, or any nargs above one) -
 *       the collection path has no single staged value to write. The nargs setters refuse
 *       the reverse order for the same reason, so the order of the two calls cannot decide
 *       whether the rule holds. The parser is marked failed and argparse_parse reports it.
 * @note Mutually exclusive with argparse_set_validator: whichever is called last wins, and
 *       calling set_validator afterwards returns the argument to argparse-owns-conversion.
 * @note A converter SHOULD write @p out. Returning true without writing commits whatever
 *       was already there - which is the default, or the raw token for an ARG_STRING.
 * @note Choices are still matched against the RAW token, since a choice is a spelling.
 */
void argparse_set_converter(Arg *const self, FpArgValidate const convert, void *const user);

/**
 * @brief Set the default value used when a bool argument is absent.
 * @param self Argument handle. Must not be nullptr and must be ARG_BOOL.
 * @param value Default value.
 */
void argparse_set_default_bool(Arg *const self, bool const value);

/**
 * @brief Set the default value used when an FSize argument is absent.
 * @param self Argument handle. Must not be nullptr and must be ARG_NUMBER_F.
 * @param value Default value.
 */
void argparse_set_default_number_f(Arg *const self, FSize const value);

/**
 * @brief Set the default value used when an ISize argument is absent.
 * @param self Argument handle. Must not be nullptr and must be ARG_NUMBER_I.
 * @param value Default value.
 */
void argparse_set_default_number_i(Arg *const self, ISize const value);

/**
 * @brief Set the default value used when a USize argument is absent.
 * @param self Argument handle. Must not be nullptr and must be ARG_NUMBER_U.
 * @param value Default value.
 */
void argparse_set_default_number_u(Arg *const self, USize const value);

/**
 * @brief Set the default value used when a string argument is absent.
 * @param self Argument handle. Must not be nullptr and must be ARG_STRING.
 * @param value Default value (referenced, not copied).
 */
void argparse_set_default_raw(Arg *const self, char const *const value);

/**
 * @brief Set an environment variable to fall back to when the argument is absent from argv.
 * @param self Argument handle. Must not be nullptr.
 * @param name Environment variable name (referenced, not copied). Must not be nullptr.
 */
void argparse_set_env(Arg *const self, char const *const name);

/**
 * @brief Set trailing help text shown after the argument sections.
 * @param self Parser. Must not be nullptr.
 * @param epilog Trailing text (referenced, not copied). May be nullptr to clear.
 * @note Printed VERBATIM, never re-wrapped (Python's RawDescriptionHelpFormatter,
 *       permanently): the caller owns the line breaks. The description shares the rule.
 */
void argparse_set_epilog(ArgParser *const self, char const *const epilog);

/**
 * @brief Assign an argument to a mutually-exclusive set (optionals only).
 * @param self Argument handle. Must not be nullptr and must not be a positional.
 * @param group Exclusive set from argparse_exclusive_add. Must not be nullptr.
 */
void argparse_set_exclusive(Arg *const self, ArgExclusive *const group);

/**
 * @brief Assign an argument to a help group.
 * @param self Argument handle. Must not be nullptr.
 * @param group Help group from argparse_group_add. Must not be nullptr.
 */
void argparse_set_group(Arg *const self, ArgGroup *const group);

/**
 * @brief Override the value placeholder shown for an argument in help/usage.
 * @param self Argument handle. Must not be nullptr.
 * @param metavar Placeholder text (referenced, not copied). Must not be nullptr.
 */
void argparse_set_metavar(Arg *const self, char const *const metavar);

/**
 * @brief Set an argument to consume exactly count values (count > 1 makes it a list).
 * @param self Argument handle. Must not be nullptr and must not be a flag/count/bool.
 * @param count Exact number of values to consume.
 */
void argparse_set_nargs(Arg *const self, U32 const count);

/**
 * @brief Set an argument to consume zero or more values ('*').
 * @param self Argument handle. Must not be nullptr and must not be a flag/count/bool.
 */
void argparse_set_nargs_any(Arg *const self);

/**
 * @brief Set an argument to consume zero or one value ('?').
 * @param self Argument handle. Must not be nullptr and must not be a flag/count/bool.
 */
void argparse_set_nargs_maybe(Arg *const self);

/**
 * @brief Set an argument to consume one or more values ('+').
 * @param self Argument handle. Must not be nullptr and must not be a flag/count/bool.
 */
void argparse_set_nargs_more(Arg *const self);

/**
 * @brief Set an argument to consume between min and max values (inclusive).
 * @param self Argument handle. Must not be nullptr and must not be a flag/count/bool.
 * @param min Minimum number of values.
 * @param max Maximum number of values (must be >= min).
 */
void argparse_set_nargs_range(Arg *const self, U32 const min, U32 const max);

/**
 * @brief Constrain an FSize argument to the inclusive range [min, max].
 * @param self Argument handle. Must not be nullptr and must be ARG_NUMBER_F.
 * @param min Lower bound.
 * @param max Upper bound (must be >= min).
 */
void argparse_set_range_f(Arg *const self, FSize const min, FSize const max);

/**
 * @brief Constrain an ISize argument to the inclusive range [min, max].
 * @param self Argument handle. Must not be nullptr and must be ARG_NUMBER_I.
 * @param min Lower bound.
 * @param max Upper bound (must be >= min).
 */
void argparse_set_range_i(Arg *const self, ISize const min, ISize const max);

/**
 * @brief Constrain a USize argument to the inclusive range [min, max].
 * @param self Argument handle. Must not be nullptr and must be ARG_NUMBER_U.
 * @param min Lower bound.
 * @param max Upper bound (must be >= min).
 */
void argparse_set_range_u(Arg *const self, USize const min, USize const max);

/**
 * @brief Mark an optional argument as required (a missing one fails the parse).
 * @param self Argument handle. Must not be nullptr.
 * @param required Whether the argument must be provided.
 */
void argparse_set_required(Arg *const self, bool const required);

/**
 * @brief Require the user to supply a subcommand (a missing one fails the parse).
 * @param self Parser. Must not be nullptr.
 * @param required Whether a subcommand is mandatory.
 */
void argparse_set_subcommand_required(ArgParser *const self, bool const required);

/**
 * @brief Override the generated one-line usage summary.
 * @param self Parser. Must not be nullptr.
 * @param usage Usage text (referenced, not copied). Must not be nullptr.
 */
void argparse_set_usage(ArgParser *const self, char const *const usage);

/**
 * @brief Attach a custom validator invoked for each value.
 * @param self Argument handle. Must not be nullptr.
 * @param validate Validator callback. Must not be nullptr.
 * @param user Context passed to the validator on each call (may be nullptr).
 * @note argparse parses the token BEFORE this runs, so it cannot accept syntax the built-in
 *       parser rejects - use argparse_set_converter for that.
 */
void argparse_set_validator(Arg *const self, FpArgValidate const validate, void *const user);

/**
 * @brief Return the name of the subcommand chosen during parsing.
 * @param self Parser. Must not be nullptr.
 * @return The chosen subcommand's name, or nullptr if none was given. Do not free.
 */
char* argparse_subcommand(ArgParser const *const self);

/**
 * @brief Register a subcommand as a child parser (build it with the same argparse_* API).
 * @param self Parent parser. Must not be nullptr.
 * @param name Subcommand keyword. Must not be nullptr; referenced, not copied.
 * @param help One-line description shown in the parent's help (may be nullptr).
 * @return The child parser (freed together with its parent).
 * @note Answers nullptr when the parser's arena REFUSES the borrow, and also on a
 *         duplicate dest, a duplicate short name, or an all-null name set. The whole
 *         registration family degrades that way rather than aborting. Chaining straight
 *         into argparse_set_* is safe: every setter refuses a null Arg, and the
 *         registration that answered nullptr already marked the parser failed, so
 *         argparse_parse reports it once rather than each setter complaining.
 */
ArgParser* argparse_subparser_add(ArgParser *const self, char const *const name, char const *const help);

/**
 * @brief Attach a handler invoked for this subparser by argparse_dispatch.
 * @param self Subparser. Must not be nullptr.
 * @param handler Handler callback. Must not be nullptr.
 */
void argparse_subparser_set_handler(ArgParser *const self, FpArgHandler const handler);

/**
 * @brief Enable a --version action that prints the given text and stops parsing.
 * @param self Parser. Must not be nullptr; in practice the ROOT parser - the builtin is
 *        recognised before subcommand dispatch, so a version set only on a subparser is
 *        never consulted.
 * @param version Version text (referenced, not copied). Must not be nullptr.
 */
void argparse_version(ArgParser *const self, char const *const version);

#endif // ARGPARSE_ARGPARSE_H