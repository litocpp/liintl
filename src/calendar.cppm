export module liintl:calendar;
import :table;
import :calendar_data;
import rstd;

using namespace rstd::prelude;
using namespace rstd::literals;

export namespace liintl
{
enum class CalendarId : unsigned char
{
    Buddhist,
    Chinese,
    Coptic,
    Dangi,
    Ethioaa,
    Ethiopic,
    Gregorian,
    Hebrew,
    Indian,
    IslamicCivil,
    IslamicTbla,
    IslamicUmalqura,
    Iso,
    Japanese,
    Persian,
    Roc
};
inline constexpr ref<str> calendar_names[] = {
    "buddhist"_str, "chinese"_str,       "coptic"_str,       "dangi"_str,
    "ethioaa"_str,  "ethiopic"_str,      "gregory"_str,      "hebrew"_str,
    "indian"_str,   "islamic-civil"_str, "islamic-tbla"_str, "islamic-umalqura"_str,
    "iso8601"_str,  "japanese"_str,      "persian"_str,      "roc"_str,
};

constexpr auto calendar_name(CalendarId id) -> ref<str> {
    return table_at(calendar_names, unsigned(id));
}

inline auto calendar_id(ref<str> name) -> Option<CalendarId> {
    auto matches = [&](ref<str> canonical) {
        if (name.len() != canonical.len()) return false;
        for (usize i {}; i < name.len(); ++i) {
            auto c = name[i].to_primitive();
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (c != canonical[i].to_primitive()) return false;
        }
        return true;
    };
    if (matches("islamicc"_str)) return Some(CalendarId::IslamicCivil);
    if (matches("ethiopic-amete-alem"_str)) return Some(CalendarId::Ethioaa);
    for (unsigned i = 0; i < sizeof(calendar_names) / sizeof(calendar_names[0]); ++i)
        if (matches(table_at(calendar_names, i))) return Some(CalendarId(i));
    return None();
}

struct MonthCode {
    unsigned       number {};
    bool           leap {};
    constexpr auto operator==(const MonthCode&) const -> bool = default;
};

inline constexpr rstd::int64_t calendar_year_limit = 1000000;

struct DateFields {
    rstd::int64_t year;
    unsigned      month;
    unsigned      day;
    MonthCode     code;
    ref<str>      era;
    rstd::int64_t era_year;
    unsigned      day_of_year;
    unsigned      days_in_month;
    unsigned      days_in_year;
    unsigned      months_in_year;
    bool          leap_year;
};

constexpr auto has_eras(CalendarId id) -> bool {
    return id != CalendarId::Iso && id != CalendarId::Chinese && id != CalendarId::Dangi;
}
} // namespace liintl

namespace liintl
{
using I = rstd::int64_t;
using enum CalendarId;

struct Era {
    ref<str>       name;
    I              origin {};
    bool           reverse {};
    constexpr auto convert(I value) const -> I { return reverse ? 1 - value : value + origin; }
};

struct JapaneseEra {
    Era era;
    I   start;
};
constexpr JapaneseEra japanese_eras[] = {
    { { "reiwa"_str, 2018 }, 20190501 }, { { "heisei"_str, 1988 }, 19890108 },
    { { "showa"_str, 1925 }, 19261225 }, { { "taisho"_str, 1911 }, 19120730 },
    { { "meiji"_str, 1867 }, 18730101 },
};

constexpr auto era_at(CalendarId id, I year, unsigned month, unsigned day) -> Era {
    switch (id) {
    case Japanese:
        for (auto entry : japanese_eras)
            if (year * 10000 + month * 100 + day >= entry.start) return entry.era;
        [[fallthrough]];
    case Gregorian: return year > 0 ? Era { "ce"_str } : Era { "bce"_str, 0, true };
    case Buddhist: return { "be"_str };
    case Roc: return year > 0 ? Era { "roc"_str } : Era { "broc"_str, 0, true };
    case Ethiopic: return year > 0 ? Era { "am"_str } : Era { "aa"_str, -5500 };
    case Ethioaa: return { "aa"_str };
    case Coptic:
    case Hebrew: return { "am"_str };
    case Indian: return { "shaka"_str };
    case Persian: return { "ap"_str };
    case IslamicCivil:
    case IslamicTbla:
    case IslamicUmalqura: return year > 0 ? Era { "ah"_str } : Era { "bh"_str, 0, true };
    default: return { ""_str };
    }
}

constexpr auto floor_div(I n, I d) -> I {
    return n / d - (n % d < 0);
}
constexpr auto mod(I n, I d) -> I {
    return n - floor_div(n, d) * d;
}
constexpr auto january(I year) -> I {
    return rstd::time::days_from_calendar_date(i32(year), rstd::time::Month::January, u8(1))
        .unwrap()
        .to_primitive();
}

constexpr auto hebrew_month_index(I year) -> I {
    return floor_div(235 * year - 234, 19);
}

constexpr auto hebrew_start(I year) -> I {
    auto molad = [](I year) {
        auto m = hebrew_month_index(year);
        auto d = 29 * m + floor_div(12084 + 13753 * m, 25920);
        return d + (mod(3 * (d + 1), 7) < 3);
    };
    auto first = molad(year);
    auto delay = molad(year + 1) - first == 356 ? 2 : first - molad(year - 1) == 382 ? 1 : 0;
    return -2092590 + first + delay;
}

constexpr auto persian_start(I year) -> I {
    auto start = -492268 + (year - 1) * 365 + floor_div(8 * year + 21, 33);
    if (year > 1502 && year <= 2988)
        for (auto correction : calendar_data::persian_delays)
            if (correction + 1 == year) return start - 1;
    return start;
}

constexpr auto asian(CalendarId id) -> bool {
    return id == Chinese || id == Dangi;
}
constexpr auto coptic_cycle(CalendarId id) -> bool {
    return id == Coptic || id == Ethiopic || id == Ethioaa;
}

constexpr I day_ms     = 86400000;
constexpr I moon_ms    = 2551442876;
constexpr I term_ms    = 146097 * day_ms / 4800;
constexpr I first_moon = 10962 * day_ms + (18 * 60 + 14) * 60000;

// Outside 1900-2102 approximate solar terms and new moons with mean periods,
// anchored at the December 1999 solstice and January 2000 new moon.
constexpr auto approximate_year(CalendarId id, I year) -> calendar_data::LunarYear {
    auto shift = year < 1900 ? 27940000 : (id == Dangi ? 9 : 8) * 3600000;
    auto term  = 10947 * day_ms + (7 * 60 + 44) * 60000 + shift + (year - 2000) * 12 * term_ms;
    auto moon  = first_moon + shift;
    moon += floor_div((floor_div(term, day_ms) + 1) * day_ms - 1 - moon, moon_ms) * moon_ms;
    auto is_leap = [&] {
        return floor_div(moon + moon_ms, day_ms) <= floor_div(term, day_ms);
    };
    bool previous_leap = false;
    for (int i = -2; i < 0 || (! previous_leap && is_leap()); moon += moon_ms) {
        if (! previous_leap && is_leap())
            previous_leap = true;
        else {
            term += term_ms;
            ++i;
        }
    }
    calendar_data::LunarYear result { int(floor_div(moon, day_ms)), 0, 0 };
    for (unsigned m = 1; m <= 13; ++m, moon += moon_ms) {
        bool leap = ! previous_leap && ! result.leap_ordinal && is_leap();
        if (m == 13 && ! result.leap_ordinal && ! leap) break;
        if (leap)
            result.leap_ordinal = m;
        else
            term += term_ms;
        if (floor_div(moon + moon_ms, day_ms) - floor_div(moon, day_ms) == 30)
            result.long_months |= 1u << (m - 1);
    }
    return result;
}

constexpr auto asian_year(CalendarId id, I year) -> calendar_data::LunarYear {
    if (year < 1900 || year > 2102) return approximate_year(id, year);
    return table_at((id == Dangi ? calendar_data::korea : calendar_data::china), year - 1900);
}

constexpr auto gregorian_year_offset(CalendarId id) -> I {
    return id == Buddhist ? 543 : id == Roc ? -1911 : 0;
}

constexpr auto gregorian_months(CalendarId id) -> bool {
    return id == Iso || id == Gregorian || id == Japanese || id == Buddhist || id == Roc;
}

constexpr auto year_start(CalendarId id, I year) -> I {
    switch (id) {
    case Indian: return january(year + 78) + 80;
    case Ethioaa: year -= 5500; [[fallthrough]];
    case Ethiopic:
    case Coptic: return (id == Coptic ? -615558 : -716367) + (year - 1) * 365 + floor_div(year, 4);
    case IslamicUmalqura:
        if (year >= 1300 && year <= 1600)
            return table_at(calendar_data::umm_al_qura, year - 1300).first;
        [[fallthrough]];
    case IslamicCivil:
    case IslamicTbla:
        return -492148 - (id == IslamicTbla) + 354 * (year - 1) + floor_div(3 + 11 * year, 30);
    case Persian: return persian_start(year);
    case Hebrew: return hebrew_start(year);
    case Chinese:
    case Dangi: return asian_year(id, year).first;
    default: return january(year - gregorian_year_offset(id));
    }
}

constexpr auto year_of(CalendarId id, I days) -> I {
    I year;
    if (id == IslamicCivil || id == IslamicTbla || id == IslamicUmalqura)
        year = 1 + floor_div((days + 492148) * 30, 10631);
    else if (id == Hebrew)
        year = 1 + floor_div((days + 2092590) * 1000000, 365246822);
    else if (coptic_cycle(id))
        year = 1 + floor_div((days - year_start(id, 1)) * 4, 1461);
    else
        year = 1 + floor_div((days - year_start(id, 1)) * 400, 146097);
    if (days < year_start(id, year))
        --year;
    else if (days >= year_start(id, year + 1))
        ++year;
    return year;
}

struct Year {
    CalendarId id;
    I          number;
    I          start;
    unsigned   days;
    unsigned   inserted {};
    unsigned   long_months {};

    constexpr Year(CalendarId id, I year)
        : id(id),
          number(year),
          start(year_start(id, year)),
          days(unsigned(year_start(id, year + 1) - start)) {
        if (asian(id)) {
            auto data   = asian_year(id, year);
            inserted    = data.leap_ordinal;
            long_months = data.long_months;
        } else if (id == Hebrew && days > 360)
            inserted = 6;
        else if (id == IslamicUmalqura && year >= 1300 && year <= 1600)
            long_months = table_at(calendar_data::umm_al_qura, year - 1300).long_months;
    }

    constexpr auto months() const -> unsigned { return inserted || coptic_cycle(id) ? 13 : 12; }
    constexpr auto leap() const -> bool {
        return inserted || days == 366 || (id != Hebrew && ! asian(id) && days == 355);
    }
    constexpr auto code(unsigned month) const -> MonthCode {
        return { month - unsigned(inserted && month >= inserted), month == inserted };
    }
    constexpr auto length(unsigned month) const -> unsigned {
        if (long_months) return 29 + ((long_months >> (month - 1)) & 1);
        switch (id) {
        case Hebrew:
            if (month == 2) return days % 10 == 5 ? 30 : 29;
            if (month == 3) return days % 10 == 3 ? 29 : 30;
            return 29 + code(month).number % 2;
        case IslamicCivil:
        case IslamicTbla:
        case IslamicUmalqura: return 29 + (month % 2 || (month == 12 && leap()));
        case Coptic:
        case Ethiopic:
        case Ethioaa: return month == 13 ? days - 360 : 30;
        case Indian: return (month == 1 ? 30 + leap() : month <= 6 ? 31 : 30);
        case Persian: return month <= 6 ? 31 : month < 12 ? 30 : days - 336;
        default:
            return rstd::time::Month::from_number(u8(month))
                .unwrap()
                .days_in(i32(number - gregorian_year_offset(id)))
                .to_primitive();
        }
    }
    constexpr auto ordinal(MonthCode code, bool constrain) const -> Option<unsigned> {
        unsigned m = code.number;
        if (! m || m > (coptic_cycle(id) ? 13 : 12)) return None();
        if (code.leap) {
            if (m + 1 == inserted) return Some(unsigned(inserted));
            if (! constrain) return None();
            if (id == Hebrew && m == 5) return Some(6u);
            if (! asian(id)) return None();
        }
        return Some(m + unsigned(inserted && m >= inserted));
    }
    constexpr auto day(I month, I day, bool constrain) const -> Option<I> {
        if (month < 1 || day < 1) return None();
        if (month > months()) {
            if (! constrain) return None();
            month = months();
        }
        auto limit = length(unsigned(month));
        if (day > limit) {
            if (! constrain) return None();
            day = limit;
        }
        if (gregorian_months(id))
            return Some(rstd::time::days_from_calendar_date(
                            i32(number - gregorian_year_offset(id)),
                            rstd::time::Month::from_number(u8(month)).unwrap(),
                            u8(day))
                            .unwrap()
                            .to_primitive());
        I result = start + day - 1;
        for (unsigned m = 1; m < month; ++m) result += length(m);
        return Some(result);
    }
};

constexpr auto month_index(CalendarId id, I year) -> I {
    if (id == Hebrew) return hebrew_month_index(year);
    if (asian(id))
        return floor_div(year_start(id, year) * day_ms - first_moon + moon_ms / 2, moon_ms);
    return year * (coptic_cycle(id) ? 13 : 12);
}

constexpr auto month_year(CalendarId id, I index) -> I {
    if (id == Hebrew) return floor_div(index * 19 + 252, 235);
    if (asian(id)) {
        auto days = floor_div(index * moon_ms + first_moon, day_ms);
        auto year = year_of(id, days);
        return year + (index >= month_index(id, year + 1));
    }
    return floor_div(index, coptic_cycle(id) ? 13 : 12);
}

constexpr auto valid_year(I year) -> bool {
    return year >= -calendar_year_limit && year <= calendar_year_limit;
}
} // namespace liintl

export namespace liintl
{
inline auto year_from_era(CalendarId id, ref<str> name, I value) -> Option<I> {
    if (! has_eras(id) || ! valid_year(value)) return None();
    if (id == Japanese || id == Gregorian) {
        if (name == "ad"_str)
            name = "ce"_str;
        else if (name == "bc"_str)
            name = "bce"_str;
    }
    if (id == Japanese)
        for (auto entry : japanese_eras)
            if (entry.era.name == name) return Some(entry.era.convert(value));
    for (int n = 0; n <= 1; ++n) {
        auto era = era_at(id, n, 1, 1);
        if (name == era.name) return Some(era.convert(value));
    }
    return None();
}

inline auto fields(CalendarId id, I days) -> DateFields {
    if (gregorian_months(id)) {
        auto const date   = rstd::time::calendar_date_from_days(i64(days)).unwrap();
        auto const number = date.year.to_primitive() + gregorian_year_offset(id);
        auto const month  = date.month.number().to_primitive();
        auto const day    = date.day.to_primitive();
        auto const era    = era_at(id, number, month, day);
        auto const start  = january(date.year.to_primitive());
        auto const leap   = rstd::time::is_leap_year(date.year);
        return { number,
                 month,
                 day,
                 { month, false },
                 era.name,
                 era.reverse ? 1 - number : number - era.origin,
                 unsigned(days - start + 1),
                 date.month.days_in(date.year).to_primitive(),
                 365u + leap,
                 12,
                 leap };
    }
    Year     year(id, year_of(id, days));
    auto     ordinal = unsigned(days - year.start + 1);
    unsigned day     = ordinal;
    unsigned month   = 1;
    while (month < year.months() && day > year.length(month)) {
        day -= year.length(month);
        ++month;
    }
    auto era      = era_at(id, year.number, month, day);
    auto era_year = era.reverse ? 1 - year.number : year.number - era.origin;
    return { year.number, month,         day,        year.code(month),
             era.name,    era_year,      ordinal,    year.length(month),
             year.days,   year.months(), year.leap() };
}

inline auto month_from_code(CalendarId id, I year, MonthCode code, bool constrain)
    -> Option<unsigned> {
    if (! valid_year(year)) return None();
    return Year(id, year).ordinal(code, constrain);
}

inline auto date_from_fields(CalendarId id, I year, I month, I day, bool constrain) -> Option<I> {
    if (! valid_year(year)) return None();
    return Year(id, year).day(month, day, constrain);
}

inline auto add_months(CalendarId id, I days, I years, I months, bool constrain) -> Option<I> {
    auto from = fields(id, days);
    if (years < -calendar_year_limit - from.year || years > calendar_year_limit - from.year)
        return None();
    auto target  = from.year + years;
    auto ordinal = month_from_code(id, target, from.code, constrain);
    if (! ordinal || months < -26 * calendar_year_limit || months > 26 * calendar_year_limit)
        return None();
    auto index = month_index(id, target) + *ordinal - 1 + months;
    auto year  = month_year(id, index);
    if (! valid_year(year)) return None();
    return Year(id, year).day(index - month_index(id, year) + 1, from.day, constrain);
}

inline auto month_distance(CalendarId id, I start, I end) -> I {
    auto a = fields(id, start), b = fields(id, end);
    return month_index(id, b.year) - month_index(id, a.year) + b.month - a.month;
}

inline auto month_day_reference(CalendarId id, MonthCode code, I day, bool constrain) -> Option<I> {
    if (day < 1 || (day > 31 && ! constrain)) return None();
    auto lower = january(1900);
    auto pivot = january(1973);
    auto upper = january(2036);
    auto first = year_of(id, lower), last = year_of(id, upper - 1);
    auto midpoint = year_of(id, pivot - 1);
    if (day > 31) day = 31;
    if (asian(id)) {
        if (day > 30 && ! constrain) return None();
        if (day > 30) day = 30;
    }
    // Prefer the latest match through 1972, then the first through 2035.
    I    best_day = 0, best_date = 0;
    auto consider = [&](I year) {
        Year y(id, year);
        auto month = y.ordinal(code, false);
        if (! month) return;
        auto date = y.day(*month, day, constrain);
        if (! date || *date < lower || *date >= upper) return;
        auto actual = day < y.length(*month) ? day : y.length(*month);
        if (actual > best_day || (actual == best_day && best_date >= pivot && *date < best_date)) {
            best_date = *date;
            best_day  = actual;
        }
    };
    for (I y = midpoint; y >= first; --y) {
        consider(y);
        if (best_day == day && best_date < pivot) break;
    }
    for (I y = midpoint + 1; best_day != day && y <= last; ++y) consider(y);
    if (asian(id) && code.leap && best_day != day && constrain)
        return month_day_reference(id, { code.number, false }, day, true);
    if (! best_day) return None();
    return Some(best_date);
}
} // namespace liintl
