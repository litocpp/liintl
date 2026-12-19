export module liintl:format;
import :table;
import :calendar;
import :locale;
import :locale_data;
import :format_data;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;

export namespace liintl
{
struct DateTimeInput {
    rstd::int64_t days {}, nanoseconds {};
    ref<str>      time_zone {};
    int           offset_seconds {};
};

struct DateTimeOptions {
    CalendarId calendar { CalendarId::Gregorian };
    ref<str>   numbering_system {}, hour_cycle {}, weekday {}, era {}, year {}, month {}, day {};
    ref<str>   day_period {}, hour {}, minute {}, second {}, time_zone_name {}, date_style {},
        time_style {};
    unsigned fractional_second_digits {};
    bool     year_month {}, month_day {}, plain {};
};

struct Part {
    ref<str> type;
    String   value;
};

auto format_datetime(const Locale&, DateTimeInput, const DateTimeOptions&) -> Vec<Part>;
auto supports_date_locale(const Locale&) -> bool;
auto resolved_month_width(const Locale&, const DateTimeOptions&) -> ref<str>;

inline auto format_parts(const Vec<Part>& parts) -> String {
    String out;
    for (const auto& part : parts) out.push_str(part.value.as_str());
    return out;
}
} // namespace liintl

namespace liintl::format_data
{
using Text = ref<str>;
auto token(Index index) -> Text {
    return table_at(blocks, index / 128)
        .get(usize(table_at(offsets, index * 2)), usize(table_at(offsets, index * 2 + 1)))
        .unwrap();
}

auto match(const Locale& locale) -> Option<ref<Data>> {
    Option<ref<Data>> base;
    auto              language = locale.language();
    for (auto& data : locales) {
        auto name = token(data.tag);
        if (language == name)
            base = Some(ref<Data>::from_ref(data));
        else if (auto split = name.split_once("-"_str)) {
            if (language == split->get<0>() && locale.region() == split->get<1>())
                return Some(ref<Data>::from_ref(data));
        }
    }
    return base;
}
} // namespace liintl::format_data

namespace liintl
{
auto supports_date_locale(const Locale& locale) -> bool {
    return format_data::match(locale).is_some();
}
} // namespace liintl

namespace liintl::format_data
{
unsigned calendar_set(CalendarId id) {
    using enum CalendarId;
    switch (id) {
    case Japanese: return 1;
    case Buddhist: return 2;
    case Roc: return 3;
    case Coptic: return 4;
    case Ethiopic:
    case Ethioaa: return 5;
    case Indian: return 6;
    case Persian: return 7;
    case IslamicCivil:
    case IslamicTbla:
    case IslamicUmalqura: return 8;
    case Hebrew: return 9;
    case Chinese: return 10;
    case Dangi: return 11;
    default: return 0;
    }
}

auto era_index(CalendarId id, Text era) -> unsigned {
    using enum CalendarId;
    if (id == Japanese) {
        if (era == "reiwa"_str) return 4;
        if (era == "heisei"_str) return 3;
        if (era == "showa"_str) return 2;
        if (era == "taisho"_str) return 1;
    }
    if (id == Roc) return era == "roc"_str;
    if (id == Ethiopic || id == Ethioaa) return era == "am"_str;
    if (id == IslamicCivil || id == IslamicTbla || id == IslamicUmalqura) return era == "bh"_str;
    if (id == Coptic) return 1;
    return era == "ce"_str;
}

auto style(Text option) -> unsigned {
    return option == "full"_str ? 0 : option == "long"_str ? 1 : option == "medium"_str ? 2 : 3;
}
auto width(Text option, unsigned length) -> unsigned {
    if (option.is_empty()) return length == 5 ? 2 : length == 4 ? 1 : 0;
    return option == "narrow"_str ? 2 : option == "long"_str ? 1 : 0;
}

auto date_locale(const Locale& locale) -> const Data& {
    auto data = match(locale);
    return data ? data->get() : table_at(locales, 0);
}

auto date_pattern(const Data& data, const DateTimeOptions& o) -> Index {
    auto& dates =
        table_at(date_patterns, table_at(data.calendars, calendar_set(o.calendar)).patterns);
    if (! o.date_style.is_empty() && ! o.year_month && ! o.month_day)
        return table_at(dates, 64 + style(o.date_style));
    unsigned mask = 0;
    if (! o.date_style.is_empty())
        mask = (o.year_month ? 3u : 6u) | (o.date_style == "short"_str ? 0u : 32u);
    else {
        if (! o.year.is_empty()) mask |= 1;
        if (! o.month.is_empty()) mask |= 2;
        if (! o.day.is_empty()) mask |= 4;
        if (! o.weekday.is_empty()) mask |= 8;
        if (! o.era.is_empty()) mask |= 16;
        if (o.month == "long"_str || o.month == "short"_str || o.month == "narrow"_str) mask |= 32;
    }
    return table_at(dates, mask);
}

auto month_width(const DateTimeOptions& options, unsigned length) -> Text {
    auto month = options.month;
    // The matched pattern can put the month suffix in a separate literal.
    if (length <= 2 || month == "numeric"_str || month == "2-digit"_str) {
        if (options.calendar == CalendarId::Hebrew) return "long"_str;
        return length == 2 || month == "2-digit"_str ? "2-digit"_str : "numeric"_str;
    }
    if (! month.is_empty()) return month;
    return length == 5 ? "narrow"_str : length == 4 ? "long"_str : "short"_str;
}

struct NumberWriter {
    Text     system;
    char32_t symbols[10] {};
    explicit NumberWriter(Text name): system(name) {
        unsigned i = 0;
        for (auto cp : locale_data::digits.lookup(name).chars())
            table_at(symbols, i++) = cp.to_primitive();
    }
    void append(String& out, unsigned number, unsigned minimum = 1) const {
        unsigned char digits[10];
        unsigned      count = 0;
        do {
            table_at(digits, count++) = number % 10;
            number /= 10;
        } while (number || count < minimum);
        while (count) {
            auto value = table_at(digits, --count);
            if (table_at(symbols, 0))
                out.push(table_at(symbols, value));
            else
                out.push_ascii(u8('0' + value));
        }
    }
};

struct Writer {
    const Data&            data;
    const DateTimeOptions& options;
    DateTimeInput          input;
    DateFields             date;
    NumberWriter           numbers;
    Text                   cycle;
    Vec<Part>              out {};

    void emit(Text type, Text value) {
        if (value.is_empty()) return;
        if (type == "literal"_str && ! out.is_empty()) {
            auto& last = out[out.len() - usize(1)];
            if (last.type == type) {
                last.value.push_str(value);
                return;
            }
        }
        out.push(Part { type, String::make(value) });
    }
    void number(Text type, unsigned n, unsigned minimum) {
        String result;
        numbers.append(result, n, minimum);
        out.push(Part { type, rstd::move(result) });
    }
    void zone(Text mode, unsigned length) {
        bool wide = mode == "long"_str || mode == "longOffset"_str || mode == "longGeneric"_str ||
                    (mode.is_empty() && length == 4);
        bool generic = mode == "shortGeneric"_str || mode == "longGeneric"_str;
        if (mode != "shortOffset"_str && mode != "longOffset"_str) {
            unsigned lo = 0, hi = sizeof(zones) / sizeof(zones[0]);
            while (lo < hi) {
                auto  i    = (lo + hi) / 2;
                auto& z    = table_at(zones, i);
                auto  name = token(z.name);
                if (input.time_zone < name)
                    hi = i;
                else if (input.time_zone > name)
                    lo = i + 1;
                else {
                    auto& names = table_at(zone_names, table_at(data.zones, i));
                    auto  kind  = generic ? 2 : input.offset_seconds == z.offset ? 0 : 1;
                    auto  label = token(table_at(names, (wide ? 3 : 0) + kind));
                    if (! label.is_empty()) {
                        emit("timeZoneName"_str, label);
                        return;
                    }
                    break;
                }
            }
        }
        String label = String::make("GMT"_str);
        if (input.offset_seconds) {
            auto seconds = input.offset_seconds;
            label.push_ascii(seconds < 0 ? '-' : '+');
            auto offset = unsigned(seconds < 0 ? -seconds : seconds);
            numbers.append(label, offset / 3600, wide ? 2 : 1);
            if (wide || offset % 3600) {
                label.push_ascii(':');
                numbers.append(label, offset / 60 % 60, 2);
            }
            if (offset % 60) {
                label.push_ascii(':');
                numbers.append(label, offset % 60, 2);
            }
        }
        out.push(Part { "timeZoneName"_str, rstd::move(label) });
    }
    void fraction(bool separator) {
        unsigned n = options.fractional_second_digits;
        if (! n || n > 3) return;
        if (separator) {
            auto digits  = numbers.system;
            auto variant = digits == "arab"_str ? 1 : digits == "arabext"_str ? 2 : 0;
            emit("literal"_str, token(table_at(data.decimal, variant)));
        }
        unsigned part = unsigned(input.nanoseconds % 1000000000);
        for (unsigned i = n; i < 9; ++i) part /= 10;
        number("fractionalSecond"_str, part, n);
    }
    void pattern(Index index) {
        auto  sequence = table_at(patterns, index);
        auto  id       = options.calendar;
        auto& names    = table_at(data.calendars, calendar_set(id));
        auto  time     = unsigned(input.nanoseconds / 1000000000);
        auto  hour     = time / 3600;
        for (unsigned i = 0; i < sequence.count; ++i) {
            auto [field, len] = table_at(tokens, sequence.start + i);
            auto padded       = [&](Text option) {
                return len == 2 || option == "2-digit"_str ? 2 : 1;
            };
            switch (field) {
            case ' ': emit("literal"_str, token(len)); break;
            case 'G': {
                auto era  = date.era;
                auto kind = id;
                if (id == CalendarId::Iso || era == "ce"_str || era == "bce"_str) {
                    kind = CalendarId::Gregorian;
                    era  = date.year > 0 ? "ce"_str : "bce"_str;
                }
                auto group = table_at(table_at(data.calendars, calendar_set(kind)).eras,
                                      width(options.era, len));
                auto label = token(table_at(table_at(eras, group), era_index(kind, era)));
                emit("era"_str, label.is_empty() ? era : label);
                break;
            }
            case 'U': {
                auto& lunar = table_at(data.lunar, id == CalendarId::Dangi);
                auto  index = ((date.year - 1984) % 60 + 60) % 60;
                emit("yearName"_str, token(table_at(lunar.years, index)));
                break;
            }
            case 'r':
            case 'y': {
                auto n = date.era.is_empty() ? date.year : date.era_year;
                if (n <= 0 && id == CalendarId::Iso) n = 1 - n;
                bool short_year =
                    options.year == "2-digit"_str || (options.year.is_empty() && len == 2);
                unsigned value = unsigned(n < 0 ? -n : n);
                String   result;
                if (n < 0) result.push_ascii('-');
                numbers.append(result, short_year ? value % 100 : value, short_year ? 2 : 1);
                auto key = field == 'r' ? "relatedYear"_str : "year"_str;
                out.push(Part { key, rstd::move(result) });
                break;
            }
            case 'L':
            case 'M': {
                auto  month    = month_width(options, len);
                bool  numeric  = month == "numeric"_str || month == "2-digit"_str;
                auto  size     = width(month, len);
                auto  position = numeric ? 0 : size + 1;
                auto& leap = table_at(table_at(data.lunar, id == CalendarId::Dangi).leap, position);
                auto  marked =
                    date.code.leap && (id == CalendarId::Chinese || id == CalendarId::Dangi);
                String result;
                if (marked) result.push_str(token(table_at(leap, 0)));
                if (numeric)
                    numbers.append(result, date.code.number, padded(month));
                else {
                    auto m = date.code.number - 1;
                    if (id == CalendarId::Hebrew) {
                        if (date.code.leap)
                            m = 5;
                        else if (date.code.number == 6 && date.leap_year)
                            m = 13;
                        else if (date.code.number >= 6)
                            ++m;
                    }
                    auto set   = table_at(table_at(names.months, field == 'L'), size);
                    auto label = token(table_at(table_at(months, set), m));
                    if (label.is_empty())
                        numbers.append(result, date.month);
                    else
                        result.push_str(label);
                }
                if (marked) result.push_str(token(table_at(leap, 1)));
                out.push(Part { "month"_str, rstd::move(result) });
                break;
            }
            case 'd': number("day"_str, date.day, padded(options.day)); break;
            case 'E':
            case 'c': {
                auto weekday = unsigned(((input.days + 4) % 7 + 7) % 7);
                emit(
                    "weekday"_str,
                    token(table_at(table_at(data.weekdays, width(options.weekday, len)), weekday)));
                break;
            }
            case 'H':
            case 'h':
            case 'K':
            case 'k': {
                auto h = cycle == "h11"_str             ? hour % 12
                         : cycle == "h12"_str           ? (hour + 11) % 12 + 1
                         : cycle == "h24"_str && ! hour ? 24
                                                        : hour;
                number("hour"_str, h, padded(options.hour));
                break;
            }
            case 'm': number("minute"_str, time / 60 % 60, padded(options.minute)); break;
            case 's':
                number("second"_str, time % 60, padded(options.second));
                fraction(true);
                break;
            case 'B': {
                auto i = 2 * hour + (input.nanoseconds % 3600000000000 != 0);
                emit("dayPeriod"_str,
                     token(table_at(table_at(data.periods, width(options.day_period, len)), i)));
                break;
            }
            case 'a': emit("dayPeriod"_str, token(table_at(data.am_pm, hour / 12))); break;
            case 'z': zone(options.time_zone_name, len); break;
            }
        }
    }
    auto time_pattern() const -> Index {
        bool  twelve = cycle == "h11"_str || cycle == "h12"_str;
        auto& o      = options;
        if (! o.time_style.is_empty()) {
            auto mode = style(o.time_style);
            if (o.plain && mode < 2) mode = 2;
            return table_at(data.time_styles, mode + (twelve ? 4 : 0));
        }
        unsigned mask = 0;
        if (! o.hour.is_empty()) mask |= 1;
        if (! o.minute.is_empty()) mask |= 2;
        if (! o.second.is_empty()) mask |= 4;
        if (twelve) mask |= 8;
        if (! o.day_period.is_empty()) mask |= 16;
        if (! o.time_zone_name.is_empty()) mask |= 32;
        return table_at(data.times, mask);
    }
    auto render() -> Vec<Part> {
        auto date_index = date_pattern(data, options), time_index = time_pattern();
        bool time_present = time_index || options.fractional_second_digits;
        auto time         = [&] {
            pattern(time_index);
            if (options.second.is_empty()) fraction(false);
        };
        if (date_index && time_present) {
            auto mode = options.date_style.is_empty() ? 2 : style(options.date_style);
            auto join = table_at(data.join, mode);
            emit("literal"_str, token(join.prefix));
            if (join.time_first)
                time();
            else
                pattern(date_index);
            emit("literal"_str, token(join.separator));
            if (join.time_first)
                pattern(date_index);
            else
                time();
            emit("literal"_str, token(join.suffix));
        } else if (date_index)
            pattern(date_index);
        else if (time_present)
            time();
        return rstd::move(out);
    }
};
} // namespace liintl::format_data

namespace liintl
{
auto resolved_month_width(const Locale& locale, const DateTimeOptions& options) -> ref<str> {
    if (options.month.is_empty()) return {};
    using namespace format_data;
    auto sequence = table_at(patterns, date_pattern(date_locale(locale), options));
    for (unsigned i = 0; i < sequence.count; ++i) {
        auto [field, length] = table_at(tokens, sequence.start + i);
        if (field == 'M' || field == 'L') return month_width(options, length);
    }
    return {};
}

auto format_datetime(const Locale& locale, DateTimeInput input, const DateTimeOptions& options)
    -> Vec<Part> {
    auto cycle  = options.hour_cycle;
    auto digits = options.numbering_system;
    if (cycle.is_empty()) {
        auto preferences = locale.preferences("hc"_str);
        cycle            = preferences.is_empty() ? "h23"_str : preferences[usize()];
    }
    if (digits.is_empty()) {
        auto preferences = locale.preferences("nu"_str);
        digits           = preferences.is_empty() ? "latn"_str : preferences[usize()];
    }
    return format_data::Writer {
        format_data::date_locale(locale),  options, input, fields(options.calendar, input.days),
        format_data::NumberWriter(digits), cycle
    }
        .render();
}
} // namespace liintl
