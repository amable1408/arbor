#include <datetime/datetime.h>

#define DATETIME_ABBR 4
#define DATETIME_EPOCH_DAY_INDEX 4
#define DATETIME_EPOCH_LEAP_YEAR_FIRST 1972
#define DATETIME_EPOCH_YEAR 1970
#define DATETIME_EPOCH_YEAR_ELAPSED(year) (year - DATETIME_EPOCH_YEAR)
#define DATETIME_ELAPSED_LEAP_YEARS(year) ((year - DATETIME_EPOCH_LEAP_YEAR_FIRST) / 4)
#define DATETIME_DAY_IN_SECONDS 86400
#define DATETIME_DAY_IN_YEAR 365
#define DATETIME_DAY_IN_WEEK 7
#define DATETIME_DAY_MAX 31
#define DATETIME_HOUR_IN_DAY 24
#define DATETIME_HOUR_IN_SECONDS 3600
#define DATETIME_HOUR_MAX 24
#define DATETIME_MINUTE_IN_SECONDS 60
#define DATETIME_MINUTE_MAX 60
#define DATETIME_MONTH_IN_SECONDS 2629743
#define DATETIME_MONTH_MAX 11
#define DATETIME_MONTH_IN_YEAR 12
#define DATETIME_SECOND_MAX 60
#define DATETIME_YEAR_IN_SECONDS 31556926
#define DAYS_IN_WEEK_NAME_SIZE 10
#define DATETIME_HOUR_SIZE CHAR_STATIC_SIZE("00")
#define DATETIME_YEAR_SIZE CHAR_STATIC_SIZE("0000")
#define DATETIME_TO_DATE_SIZE CHAR_STATIC_SIZE("0000-00-00")
#define DATETIME_TO_DATE_FULL_SIZE CHAR_STATIC_SIZE("0000-00-00 00:00:00")

Datetime _datetime_init(USize const epoch) {
    U8 const daysOfMonth[DATETIME_MONTH_IN_YEAR] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

    USize const Epoch_Day_seconds = epoch / DATETIME_DAY_IN_SECONDS;

    // Exact civil-from-days (Howard Hinnant): shift the epoch onto the 400-year
    // cycle anchored at 0000-03-01 so leap years resolve without a branch, then
    // recover the year, month (1-12), and day of month. This replaces the old
    // fixed-length-year/month division, which drifted a day or more per year.
    USize const shifted = Epoch_Day_seconds + 719468;
    USize const era     = shifted / 146097;
    USize const doe     = shifted - era * 146097;
    USize const yoe     = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    USize const doy     = doe - (365 * yoe + yoe / 4 - yoe / 100);
    USize const mp      = (5 * doy + 2) / 153;
    I32   const day     = (I32) (doy - (153 * mp + 2) / 5 + 1);
    I32   const civil_month = (I32) (mp < 10 ? mp + 3 : mp - 9);

    Datetime datetime   = DEFAULT_INITIALIZATION;
    datetime.year       = (I32) (yoe + era * 400) + (civil_month <= 2 ? 1 : 0);
    datetime.month      = civil_month - 1;
    datetime.date       = day;
    datetime.hours      = epoch / DATETIME_HOUR_IN_SECONDS % DATETIME_HOUR_IN_DAY;
    datetime.minutes    = epoch / DATETIME_MINUTE_IN_SECONDS % DATETIME_MINUTE_IN_SECONDS;
    datetime.seconds    = epoch % DATETIME_MINUTE_IN_SECONDS;
    datetime.day_week   = (Epoch_Day_seconds + DATETIME_EPOCH_DAY_INDEX) % DATETIME_DAY_IN_WEEK;

    // .days is the day of the year, matching datetime_init_5's field convention.
    for (I32 i = 0; i < datetime.month; i += 1) {
        datetime.days += daysOfMonth[i];
    }

    datetime.days += datetime.date;

    return datetime;
}

/**
 * Days since the 1970-01-01 epoch for a civil date (month 1-12, day 1-31) — the
 * exact inverse of the Hinnant civil-from-days decode in _datetime_init. The
 * encode reads year/month/date (which both the decode and datetime_init_5 set
 * exactly), never the .days field, whose fixed-length-month accumulation drifts
 * a day across leap years. Untraced pure arithmetic, like _datetime_init.
 */
static ISize _datetime_days_from_civil(I32 const year, I32 const month, I32 const day) {
    ISize const y = year - (month <= 2 ? 1 : 0);
    ISize const era = (y >= 0 ? y : y - 399) / 400;
    ISize const year_of_era = y - era * 400;
    ISize const day_of_year = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
    ISize const day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;

    return era * 146097 + day_of_era - 719468;
}

#ifdef ARENA_IMPLEMENTATION
char* datetime_to_date_alloc_char_1(Datetime *const self, Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    /* Both of these were the NON-arena constructors inside an _alloc_ function that takes an
     * allocator, which broke ownership twice over: `buffer` is handed to str_alloc_init_3 by
     * datetime_to_date_alloc_str_1, which wraps it as a non-owning view on the assumption the
     * arena reclaims it - so a heap buffer leaked; and `year` was released below through
     * char_alloc_delete, i.e. a heap pointer freed by the arena's deleter. Each now allocates
     * from the same allocator it is released with. */
    char *const buffer          = char_alloc_new_1(DATETIME_TO_DATE_SIZE, allocator);
    U8          Buffer_index    = 0;

    char const* year   = char_alloc_from_numbers_int_1(self->year, allocator);
    char const* month  = self->month    <  9 ? char_alloc_from_numbers_int_2(self->month + 1, 1, allocator)  : char_alloc_from_numbers_int_1(self->month + 1, allocator);
    char const* date   = self->date     < 10 ? char_alloc_from_numbers_int_2(self->date, 1, allocator)       : char_alloc_from_numbers_int_1(self->date, allocator);

    char_copy_2(buffer, year, DATETIME_YEAR_SIZE);
    Buffer_index += DATETIME_YEAR_SIZE;

    char_copy_2(buffer + Buffer_index, "-", CHAR_STATIC_SIZE("-"));
    Buffer_index += 1;

    char_copy_2(buffer + Buffer_index, month, DATETIME_HOUR_SIZE);
    Buffer_index += DATETIME_HOUR_SIZE;

    char_copy_2(buffer + Buffer_index, "-", CHAR_STATIC_SIZE("-"));
    Buffer_index += 1;

    char_copy_2(buffer + Buffer_index, date, DATETIME_HOUR_SIZE);

    char_alloc_delete((char*) date, allocator);
    char_alloc_delete((char*) month, allocator);
    char_alloc_delete((char*) year, allocator);

    trace_log_pop();

    return buffer;
}

Str datetime_to_date_alloc_str_1(Datetime *const self, Arena *allocator) {
    trace_log_push(LOG_METADATA);

    Str str = str_alloc_init_3(datetime_to_date_alloc_char_1(self, allocator), DATETIME_TO_DATE_SIZE, allocator);

    trace_log_pop();

    return str;
}

String datetime_to_date_alloc_string_1(Datetime *const self, Arena *allocator) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "allocator", (void*) allocator);

    String buffer = string_alloc_init_2(DATETIME_TO_DATE_SIZE, allocator);

    char const* year   = char_alloc_from_numbers_int_1(self->year, allocator);
    char const* month  = self->month <  9  ? char_alloc_from_numbers_int_2(self->month + 1, 1, allocator)  : char_alloc_from_numbers_int_1(self->month + 1, allocator);
    char const* date   = self->date  < 10  ? char_alloc_from_numbers_int_2(self->date, 1, allocator)       : char_alloc_from_numbers_int_1(self->date, allocator);

    string_add_last_2(&buffer, (char*) year, DATETIME_YEAR_SIZE);
    string_add_last_2(&buffer, "-", CHAR_STATIC_SIZE("-"));
    string_add_last_2(&buffer, (char*) month, DATETIME_HOUR_SIZE);
    string_add_last_2(&buffer, "-", CHAR_STATIC_SIZE("-"));
    string_add_last_2(&buffer, (char*) date, DATETIME_HOUR_SIZE);

    char_alloc_delete((char*) date, allocator);
    char_alloc_delete((char*) month, allocator);
    char_alloc_delete((char*) year, allocator);

    trace_log_pop();

    return buffer;
}
#endif // ARENA_IMPLEMENTATION

bool datetime_compare_equal(Datetime const *const self, Datetime const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    trace_log_pop();

    if (self->year      == data->year &&
        self->month     == data->month &&
        self->date      == data->date &&
        self->hours     == data->hours &&
        self->minutes   == data->minutes &&
        self->seconds   == data->seconds) {
            return true;
    }

    return false;
}

bool datetime_compare_equal_date(Datetime const *const self, Datetime const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    trace_log_pop();

    if (self->year      == data->year &&
        self->month     == data->month &&
        self->date      == data->date) {
            return true;
    }

    return false;
}

bool datetime_compare_equal_time(Datetime const *const self, Datetime const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    trace_log_pop();

    if (self->hours     == data->hours &&
        self->minutes   == data->minutes &&
        self->seconds   == data->seconds) {
            return true;
    }

    return false;
}

bool datetime_compare_greater(Datetime const *const self, Datetime const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    trace_log_pop();

    return true;
}

bool datetime_compare_greater_date(Datetime const *const self, Datetime const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    bool match = datetime_to_timestamp_date((Datetime*) self) > datetime_to_timestamp_date((Datetime*) data);

    trace_log_pop();

    return match;
}

bool datetime_compare_greater_time(Datetime const *const self, Datetime const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    trace_log_pop();

    return true;
}

bool datetime_compare_greater_equal(Datetime const *const self, Datetime const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    trace_log_pop();

    return true;
}

bool datetime_compare_greater_equal_date(Datetime const *const self, Datetime const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    bool match = datetime_to_timestamp_date((Datetime*) self) >= datetime_to_timestamp_date((Datetime*) data);

    trace_log_pop();

    return match;
}

bool datetime_compare_greater_equal_time(Datetime const *const self, Datetime const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    trace_log_pop();

    return true;
}

USize datetime_days_operation_sub(Datetime const *const self, Datetime const *const data) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "data", (void*) data);

    trace_log_pop();

    return 0;
}

Datetime datetime_from_char_1(char const *const date, char const *const format) {
    trace_log_push(LOG_METADATA);

    Datetime datetime = datetime_from_char_4(date, char_length(date), format, char_length(format));

    trace_log_pop();

    return datetime;
}

Datetime datetime_from_char_2(char const *const date, char const *const format, USize const Format_size) {
    trace_log_push(LOG_METADATA);

    Datetime datetime = datetime_from_char_4(date, char_length(date), format, Format_size);

    trace_log_pop();

    return datetime;
}

Datetime datetime_from_char_3(char const *const date, USize const Date_size, char const *const format) {
    trace_log_push(LOG_METADATA);

    Datetime datetime = datetime_from_char_4(date, Date_size, format, char_length(format));

    trace_log_pop();

    return datetime;
}

Datetime datetime_from_char_4(char const *const date, USize const Date_size, char const *const format, USize const Format_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "date", (void*) date);
    error_check_non_value_uint(LOG_METADATA, "Date_size", Date_size);
    error_check_null(LOG_METADATA, "format", (void*) format);
    error_check_non_value_uint(LOG_METADATA, "Format_size", Format_size);

    Datetime datetime = datetime_init_1();

    if (char_compare_equal_2(format, Format_size, "%F", CHAR_STATIC_SIZE("%F"))) {
        char Buffer_year[5] = DEFAULT_INITIALIZATION;
        char_copy_3(&Buffer_year[0], 5, date, 4);

        char Buffer_month[3] = DEFAULT_INITIALIZATION;
        char_copy_3(&Buffer_month[0], 3, date + 5, 2);

        char Buffer_day[3] = DEFAULT_INITIALIZATION;
        char_copy_3(&Buffer_day[0], 3, date + 5 + 3, 2);

        U16 const Number_year  = char_to_numbers_uint_2(&Buffer_year[0], 4);
        U8  const Number_month = char_to_numbers_uint_2(&Buffer_month[0], 2) - 1;
        U8  const Number_day   = char_to_numbers_uint_2(&Buffer_day[0], 2);

        datetime = datetime_init_3(Number_year, Number_month, Number_day);
    }

    trace_log_pop();

    return datetime;
}

Datetime datetime_from_str_1(Str *const date, char const *const format) {
    trace_log_push(LOG_METADATA);

    Datetime datetime = datetime_from_str_2(date, format, char_length(format));

    trace_log_pop();

    return datetime;
}

Datetime datetime_from_str_2(Str *const date, char const *const format, USize const Format_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "date", (void*) date);
    error_check_null(LOG_METADATA, "format", (void*) format);
    error_check_non_value_uint(LOG_METADATA, "Format_size", Format_size);

    Datetime datetime = datetime_init_1();

    if (char_compare_equal_2(format, Format_size, "%F", CHAR_STATIC_SIZE("%F"))) {
        char Buffer_year[5] = DEFAULT_INITIALIZATION;
        char_copy_3(&Buffer_year[0], 5, str_get_data(date), 4);

        char Buffer_month[3] = DEFAULT_INITIALIZATION;
        char_copy_3(&Buffer_month[0], 3, str_get_data(date) + 5, 2);

        char Buffer_day[3] = DEFAULT_INITIALIZATION;
        char_copy_3(&Buffer_day[0], 3, str_get_data(date) + 5 + 3, 2);

        U16 const Number_year  = char_to_numbers_uint_2(&Buffer_year[0], 4);
        U8  const Number_month = char_to_numbers_uint_2(&Buffer_month[0], 2) - 1;
        U8  const Number_day   = char_to_numbers_uint_2(&Buffer_day[0], 2);

        datetime = datetime_init_3(Number_year, Number_month, Number_day);
    }

    trace_log_pop();

    return datetime;
}

Datetime datetime_from_string_1(String *const date, char const *const format) {
    trace_log_push(LOG_METADATA);

    Datetime datetime = datetime_from_string_2(date, format, char_length(format));

    trace_log_pop();

    return datetime;
}

Datetime datetime_from_string_2(String *const date, char const *const format, USize const Format_size) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "date", (void*) date);
    error_check_null(LOG_METADATA, "format", (void*) format);
    error_check_non_value_uint(LOG_METADATA, "Format_size", Format_size);

    Datetime datetime = datetime_init_1();

    if (char_compare_equal_2(format, Format_size, "%F", CHAR_STATIC_SIZE("%F"))) {
        char Buffer_year[5] = DEFAULT_INITIALIZATION;
        char_copy_3(&Buffer_year[0], 5, string_get_data(date), 4);

        char Buffer_month[3] = DEFAULT_INITIALIZATION;
        char_copy_3(&Buffer_month[0], 3, string_get_data(date) + 5, 2);

        char Buffer_day[3] = DEFAULT_INITIALIZATION;
        char_copy_3(&Buffer_day[0], 3, string_get_data(date) + 5 + 3, 2);

        U16 const Number_year  = char_to_numbers_uint_2(&Buffer_year[0], 4);
        U8  const Number_month = char_to_numbers_uint_2(&Buffer_month[0], 2) - 1;
        U8  const Number_day   = char_to_numbers_uint_2(&Buffer_day[0], 2);

        datetime = datetime_init_3(Number_year, Number_month, Number_day);
    }

    trace_log_pop();

    return datetime;
}

Datetime datetime_init_1(void) {
    return _datetime_init(time(nullptr));
}

Datetime datetime_init_2(USize const epoch) {
    return _datetime_init(epoch);
}

Datetime datetime_init_3(I32 const year, I32 const month, I32 const day) {
    return datetime_init_5(year, month, day, 0, 0, 0);
}

Datetime datetime_init_4(I32 const hours, I32 const minutes, I32 const second) {
    trace_log_push(LOG_METADATA);

    error_check_wrong_value(LOG_METADATA, "hours < 0", hours < 0);
    error_check_wrong_value(LOG_METADATA, "hours > 24", hours > DATETIME_HOUR_MAX);
    error_check_wrong_value(LOG_METADATA, "minutes < 0", minutes < 0);
    error_check_wrong_value(LOG_METADATA, "minutes > 60", minutes > DATETIME_MINUTE_MAX);
    error_check_wrong_value(LOG_METADATA, "second < 0", second < 0);
    error_check_wrong_value(LOG_METADATA, "second > 60", second > DATETIME_MINUTE_MAX);

    U8 const daysOfMonth[DATETIME_MONTH_IN_YEAR] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

    Time const epoch = time(nullptr);

    USize const Epoch_Day_seconds = epoch / DATETIME_DAY_IN_SECONDS;

    Datetime datetime   = datetime_init_1();
    datetime.year       = epoch / DATETIME_YEAR_IN_SECONDS + DATETIME_EPOCH_YEAR;
    datetime.month      = epoch / DATETIME_MONTH_IN_SECONDS % DATETIME_MONTH_IN_YEAR;
    datetime.days       = Epoch_Day_seconds - (DATETIME_EPOCH_YEAR_ELAPSED(datetime.year) * DATETIME_DAY_IN_YEAR + DATETIME_ELAPSED_LEAP_YEARS(datetime.year));
    datetime.day_week    = (Epoch_Day_seconds + DATETIME_EPOCH_DAY_INDEX) % DATETIME_DAY_IN_WEEK;
    datetime.hours      = hours;
    datetime.minutes    = minutes;
    datetime.seconds    = second;
    datetime.date       = datetime.days;

    for (U8 i = 0; i < datetime.month; ++i) {
        datetime.date -= daysOfMonth[i];
    }

    trace_log_pop();

    return datetime;
}

Datetime datetime_init_5(I32 const year, I32 const month, I32 const day, I32 const hours, I32 const minutes, I32 const second) {
    trace_log_push(LOG_METADATA);

    error_check_wrong_value(LOG_METADATA, "month < 0",      month < 0);
    error_check_wrong_value(LOG_METADATA, "month > 11",     month > DATETIME_MONTH_MAX);
    error_check_wrong_value(LOG_METADATA, "day < 1",        day < 1);
    error_check_wrong_value(LOG_METADATA, "day > 31",       day > DATETIME_DAY_MAX);
    error_check_wrong_value(LOG_METADATA, "hours < 0",      hours < 0);
    error_check_wrong_value(LOG_METADATA, "hours > 24",     hours > DATETIME_HOUR_MAX);
    error_check_wrong_value(LOG_METADATA, "minutes < 0",    minutes < 0);
    error_check_wrong_value(LOG_METADATA, "minutes > 60",   minutes > DATETIME_MINUTE_MAX);
    error_check_wrong_value(LOG_METADATA, "second < 0",     second < 0);
    error_check_wrong_value(LOG_METADATA, "second > 60",    second > DATETIME_MINUTE_MAX);

    U8 const daysOfMonth[DATETIME_MONTH_IN_YEAR] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

    Datetime datetime = datetime_init_1();
    datetime.year      = year;
    datetime.month     = month;
    datetime.date      = day;
    datetime.hours     = hours;
    datetime.minutes   = minutes;
    datetime.seconds   = second;

    for (U8 i = 0; i < datetime.month; ++i) {
        datetime.days += daysOfMonth[i];
    }

    datetime.days += datetime.date;
    datetime.day_week =
        (DATETIME_EPOCH_YEAR_ELAPSED(datetime.year) *
        DATETIME_DAY_IN_YEAR                        +
        DATETIME_ELAPSED_LEAP_YEARS(datetime.year)  +
        datetime.days                               +
        DATETIME_EPOCH_DAY_INDEX)                   %
        DATETIME_DAY_IN_WEEK;

    trace_log_pop();

    return datetime;
}

ISize datetime_now(void) {
    return (ISize) time(nullptr);
}

void datetime_next_day(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    U8 const daysOfMonth[DATETIME_MONTH_IN_YEAR] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

    if (self->date == daysOfMonth[self->month]) {
        if (self->month == DATETIME_MONTH_FEBRUARY) {
            if ((self->year - DATETIME_EPOCH_LEAP_YEAR_FIRST) % 4 == 0) {
                self->date += 1;
                self->days += 1;
            }
            else {
                self->month += 1;
                self->date = 1;
                self->days += 1;
            }
        }
        else if (self->month == 11) {
            self->year += 1;
            self->month = 0;
            self->date = 1;
            self->days = 0;
        }
        else {
            self->month += 1;
            self->date = 1;
            self->days += 1;
        }
    }
    else {
        self->date += 1;
        self->days += 1;
    }

    if (self->day_week == 6) {
        self->day_week = 0;
    }
    else {
        self->day_week += 1;
    }

    trace_log_pop();
}

void datetime_print(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    printf("%d-%.2d-%.2d %.2d:%.2d:%.2d", self->year, self->month + 1, self->date, self->hours, self->minutes, self->seconds);

    trace_log_pop();
}

void datetime_print_full(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    char const Days_name[DATETIME_DAY_IN_WEEK][DATETIME_ABBR]       = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    char const Months_name[DATETIME_MONTH_IN_YEAR][DATETIME_ABBR]   = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

    printf("%s %s %.2d %d %.2d:%.2d:%.2d", Days_name[self->day_week], Months_name[self->month] + 1, self->date, self->year, self->hours, self->minutes, self->seconds);

    trace_log_pop();
}

// Append up to size bytes of source into buffer, bounded so the terminator
// always fits; returns the new written count (unchanged when nothing fits).
static USize _datetime_format_append(char *const buffer, USize const capacity, USize const written, char const *const source, USize const size) {
    USize count = 0;

    while (count < size && written + count + CHAR_END_CHARACTER < capacity) {
        buffer[written + count] = source[count];
        count += 1;
    }

    return written + count;
}

USize datetime_format(Datetime const *const self, char const *const format, char *const buffer, USize const capacity) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);
    error_check_null(LOG_METADATA, "format", (void*) format);
    error_check_null(LOG_METADATA, "buffer", (void*) buffer);

    if (capacity == 0) {
        trace_log_pop();

        return 0;
    }

    char const Months_name[DATETIME_MONTH_IN_YEAR][DATETIME_ABBR] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

    USize written = 0;

    for (USize i = 0; format[i] != '\0'; i += 1) {
        if (format[i] != '%' || format[i + 1] == '\0') {
            written = _datetime_format_append(buffer, capacity, written, &format[i], 1);

            continue;
        }

        i += 1;

        char field[16] = DEFAULT_INITIALIZATION;

        switch (format[i]) {
            case 'Y': {
                USize const size = (USize) snprintf(field, sizeof field, "%d", self->year);

                written = _datetime_format_append(buffer, capacity, written, field, size);

                break;
            }
            case 'm': {
                USize const size = (USize) snprintf(field, sizeof field, "%.2d", self->month + 1);

                written = _datetime_format_append(buffer, capacity, written, field, size);

                break;
            }
            case 'd': {
                USize const size = (USize) snprintf(field, sizeof field, "%.2d", self->date);

                written = _datetime_format_append(buffer, capacity, written, field, size);

                break;
            }
            case 'H': {
                USize const size = (USize) snprintf(field, sizeof field, "%.2d", self->hours);

                written = _datetime_format_append(buffer, capacity, written, field, size);

                break;
            }
            case 'M': {
                USize const size = (USize) snprintf(field, sizeof field, "%.2d", self->minutes);

                written = _datetime_format_append(buffer, capacity, written, field, size);

                break;
            }
            case 'S': {
                USize const size = (USize) snprintf(field, sizeof field, "%.2d", self->seconds);

                written = _datetime_format_append(buffer, capacity, written, field, size);

                break;
            }
            case 'b': {
                if (self->month >= 0 && self->month < DATETIME_MONTH_IN_YEAR) {
                    written = _datetime_format_append(buffer, capacity, written, Months_name[self->month], char_length(Months_name[self->month]));
                }

                break;
            }
            case '%': {
                written = _datetime_format_append(buffer, capacity, written, "%", 1);

                break;
            }
            default: {
                written = _datetime_format_append(buffer, capacity, written, "%", 1);
                written = _datetime_format_append(buffer, capacity, written, &format[i], 1);

                break;
            }
        }
    }

    buffer[written] = '\0';

    trace_log_pop();

    return written;
}

char* datetime_to_char(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

#ifdef ARENA_IMPLEMENTATION
    Arena arena = arena_init_1(memory_fit_size(sizeof(Byte), DATETIME_TO_DATE_FULL_SIZE + (CHAR_END_CHARACTER * 6)), ARENA_TYPE_LINEAR);

    char const* year    = char_alloc_from_numbers_int_1(self->year, &arena);
    char const* month   = self->month    <  9 ? char_alloc_from_numbers_int_2(self->month + 1, 1, &arena)  : char_alloc_from_numbers_int_1(self->month + 1, &arena);
    char const* date    = self->date     < 10 ? char_alloc_from_numbers_int_2(self->date, 1, &arena)       : char_alloc_from_numbers_int_1(self->date, &arena);
    char const* hour    = char_alloc_from_numbers_int_1(self->hours, &arena);
    char const* minute  = char_alloc_from_numbers_int_1(self->minutes, &arena);
    char const* second  = char_alloc_from_numbers_int_1(self->seconds, &arena);
#else
    char const* year    = char_new_from_numbers_int_1(self->year);
    char const* month   = self->month    < 10 ? char_new_from_numbers_int_2(self->month + 1, 1)  : char_new_from_numbers_int_1(self->month + 1);
    char const* date    = self->date     < 10 ? char_new_from_numbers_int_2(self->date, 1)       : char_new_from_numbers_int_1(self->date);
    char const* hour    = char_new_from_numbers_int_1(self->hours);
    char const* minute  = char_new_from_numbers_int_1(self->minutes);
    char const* second  = char_new_from_numbers_int_1(self->seconds);
#endif // ARENA_IMPLEMENTATION

    char *const buffer          = char_new_1(DATETIME_TO_DATE_FULL_SIZE + CHAR_END_CHARACTER);
    U8          Buffer_index    = 0;

    char_copy_2(buffer, year, DATETIME_YEAR_SIZE);
    Buffer_index += DATETIME_YEAR_SIZE;
    char_copy_2(buffer + Buffer_index, "-", CHAR_STATIC_SIZE("-"));
    Buffer_index += 1;
    char_copy_2(buffer + Buffer_index, month, DATETIME_HOUR_SIZE);
    Buffer_index += DATETIME_HOUR_SIZE;
    char_copy_2(buffer + Buffer_index, "-", CHAR_STATIC_SIZE("-"));
    Buffer_index += 1;
    char_copy_2(buffer + Buffer_index, date, DATETIME_HOUR_SIZE);
    Buffer_index += DATETIME_HOUR_SIZE;
    char_copy_2(buffer + Buffer_index, " ", CHAR_STATIC_SIZE(" "));
    Buffer_index += 1;
    char_copy_2(buffer + Buffer_index, hour, DATETIME_HOUR_SIZE);
    Buffer_index += DATETIME_HOUR_SIZE;
    char_copy_2(buffer + Buffer_index, ":", CHAR_STATIC_SIZE(":"));
    Buffer_index += 1;
    char_copy_2(buffer + Buffer_index, minute, DATETIME_HOUR_SIZE);
    Buffer_index += DATETIME_HOUR_SIZE;
    char_copy_2(buffer + Buffer_index, ":", CHAR_STATIC_SIZE(":"));
    Buffer_index += 1;
    char_copy_2(buffer + Buffer_index, second, DATETIME_HOUR_SIZE);

#ifdef ARENA_IMPLEMENTATION
    arena_uninit(&arena, ARENA_TYPE_LINEAR);
#else
    char_delete(year);
    char_delete(month);
    char_delete(date);
    char_delete(hour);
    char_delete(minute);
    char_delete(second);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return buffer;
}

Str datetime_to_str(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    Str buffer = str_init_2(datetime_to_char(self));

    trace_log_pop();

    return buffer;
}

String datetime_to_string(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    #ifdef ARENA_IMPLEMENTATION
    Arena arena = arena_init_1(memory_fit_size(sizeof(Byte), DATETIME_TO_DATE_FULL_SIZE + (CHAR_END_CHARACTER * 6)), ARENA_TYPE_LINEAR);

    char const* year    = char_alloc_from_numbers_int_1(self->year, &arena);
    char const* month   = self->month    <  9 ? char_alloc_from_numbers_int_2(self->month + 1, 1, &arena)  : char_alloc_from_numbers_int_1(self->month + 1, &arena);
    char const* date    = self->date     < 10 ? char_alloc_from_numbers_int_2(self->date, 1, &arena)       : char_alloc_from_numbers_int_1(self->date, &arena);
    char const* hour    = char_alloc_from_numbers_int_1(self->hours, &arena);
    char const* minute  = char_alloc_from_numbers_int_1(self->minutes, &arena);
    char const* second  = char_alloc_from_numbers_int_1(self->seconds, &arena);
#else
    char const* year    = char_new_from_numbers_int_1(self->year);
    char const* month   = self->month    < 10 ? char_new_from_numbers_int_2(self->month + 1, 1)  : char_new_from_numbers_int_1(self->month + 1);
    char const* date    = self->date     < 10 ? char_new_from_numbers_int_2(self->date, 1)       : char_new_from_numbers_int_1(self->date);
    char const* hour    = char_new_from_numbers_int_1(self->hours);
    char const* minute  = char_new_from_numbers_int_1(self->minutes);
    char const* second  = char_new_from_numbers_int_1(self->seconds);
#endif // ARENA_IMPLEMENTATION

    String buffer = string_init_2(DATETIME_TO_DATE_FULL_SIZE + CHAR_END_CHARACTER);
    string_add_last_2(&buffer, (char*) year, DATETIME_YEAR_SIZE);
    string_add_last_2(&buffer, "-", CHAR_STATIC_SIZE("-"));
    string_add_last_2(&buffer, (char*) month, DATETIME_HOUR_SIZE);
    string_add_last_2(&buffer, "-", CHAR_STATIC_SIZE("-"));
    string_add_last_2(&buffer, (char*) date, DATETIME_HOUR_SIZE);
    string_add_last_2(&buffer, " ", CHAR_STATIC_SIZE(" "));
    string_add_last_2(&buffer, (char*) hour, DATETIME_HOUR_SIZE);
    string_add_last_2(&buffer, ":", CHAR_STATIC_SIZE(":"));
    string_add_last_2(&buffer, (char*) minute, DATETIME_HOUR_SIZE);
    string_add_last_2(&buffer, ":", CHAR_STATIC_SIZE(":"));
    string_add_last_2(&buffer, (char*) second, DATETIME_HOUR_SIZE);

#ifdef ARENA_IMPLEMENTATION
    arena_uninit(&arena, ARENA_TYPE_LINEAR);
#else
    char_delete(year);
    char_delete(month);
    char_delete(date);
    char_delete(hour);
    char_delete(minute);
    char_delete(second);
#endif // ARENA_IMPLEMENTATION

    trace_log_pop();

    return buffer;
}

char* datetime_to_date_char(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    char *const buffer          = char_new_1(DATETIME_TO_DATE_SIZE);
    U8          Buffer_index    = 0;

    char const* year   = char_new_from_numbers_int_1(self->year);
    char const* month  = self->month    <  9 ? char_new_from_numbers_int_2(self->month + 1, 1)  : char_new_from_numbers_int_1(self->month + 1);
    char const* date   = self->date     < 10 ? char_new_from_numbers_int_2(self->date, 1)       : char_new_from_numbers_int_1(self->date);

    char_copy_2(buffer, year, DATETIME_YEAR_SIZE);
    Buffer_index += DATETIME_YEAR_SIZE;

    char_copy_2(buffer + Buffer_index, "-", CHAR_STATIC_SIZE("-"));
    Buffer_index += 1;

    char_copy_2(buffer + Buffer_index, month, DATETIME_HOUR_SIZE);
    Buffer_index += DATETIME_HOUR_SIZE;

    char_copy_2(buffer + Buffer_index, "-", CHAR_STATIC_SIZE("-"));
    Buffer_index += 1;

    char_copy_2(buffer + Buffer_index, date, DATETIME_HOUR_SIZE);

    char_delete((char*) date);
    char_delete((char*) month);
    char_delete((char*) year);

    trace_log_pop();

    return buffer;
}

Str datetime_to_date_str(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    /* datetime_to_date_char hands back a fresh heap buffer, and str_init_3 would wrap it as a
     * non-owning VIEW - so str_uninit would skip it and the buffer would leak on every call.
     * Copy into an owned Str and release the original. */
    char *const buffer = datetime_to_date_char(self);

    Str const str = str_init_static(buffer, DATETIME_TO_DATE_SIZE);

    char_delete(buffer);

    trace_log_pop();

    return str;
}

String datetime_to_date_string(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    String buffer = string_init_2(DATETIME_TO_DATE_SIZE);

    char const* year   = char_new_from_numbers_int_1(self->year);
    char const* month  = self->month    <  9    ? char_new_from_numbers_int_2(self->month + 1, 1)    : char_new_from_numbers_int_1(self->month + 1);
    char const* date   = self->date     < 10    ? char_new_from_numbers_int_2(self->date, 1)         : char_new_from_numbers_int_1(self->date);

    string_add_last_2(&buffer, (char*) year, DATETIME_YEAR_SIZE);
    string_add_last_2(&buffer, "-", CHAR_STATIC_SIZE("-"));
    string_add_last_2(&buffer, (char*) month, DATETIME_HOUR_SIZE);
    string_add_last_2(&buffer, "-", CHAR_STATIC_SIZE("-"));
    string_add_last_2(&buffer, (char*) date, DATETIME_HOUR_SIZE);

    char_delete((char*) date);
    char_delete((char*) month);
    char_delete((char*) year);

    trace_log_pop();

    return buffer;
}

USize datetime_to_days(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize const days = (USize) _datetime_days_from_civil(self->year, self->month + 1, self->date);

    trace_log_pop();

    return days;
}

USize datetime_to_timestamp(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize const timestamp = datetime_to_timestamp_date(self) + (USize) self->hours * DATETIME_HOUR_IN_SECONDS + (USize) self->minutes * DATETIME_MINUTE_IN_SECONDS + (USize) self->seconds;

    trace_log_pop();

    return timestamp;
}

USize datetime_to_timestamp_date(Datetime *const self) {
    trace_log_push(LOG_METADATA);

    error_check_null(LOG_METADATA, "self", (void*) self);

    USize const timestamp = (USize) (_datetime_days_from_civil(self->year, self->month + 1, self->date) * DATETIME_DAY_IN_SECONDS);

    trace_log_pop();

    return timestamp;
}
